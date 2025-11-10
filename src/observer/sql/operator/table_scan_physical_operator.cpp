/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

//
// Created by WangYunlai on 2021/6/9.
//

#include "sql/operator/table_scan_physical_operator.h"
#include "event/sql_debug.h"
#include "storage/table/table.h"
#include "storage/table/view.h"

using namespace std;

RC TableScanPhysicalOperator::open(Trx *trx)
{
  // Initialize scanner based on table type
  RC status = table_->is_view() ? 
    static_cast<View *>(table_)->get_record_scanner(record_scanner_view_, trx, mode_) :
    table_->get_record_scanner(record_scanner_, trx, mode_);
  
  if (status == RC::SUCCESS) {
    tuple_data_.set_schema(table_, table_->table_meta().field_metas());
  }
  trx_ = trx;
  return status;
}

RC TableScanPhysicalOperator::next()
{
  RC status = RC::SUCCESS;
  bool passed_filter = false;

  if (table_->is_view()) {
    // Process view tuples
    while (OB_SUCC(status = record_scanner_view_.next_tuple())) {
      auto source_tuple = record_scanner_view_.current_tuple();
      LOG_TRACE("table scan operator_ptr got a tuple.");
      
      ValueListTuple temp_value_list;
      ValueListTuple::make(*source_tuple, temp_value_list);
      
      tuple_data_.rid_list_.clear();
      tuple_data_.table_name_list_.clear();
      
      for (int cell_idx = 0; cell_idx < temp_value_list.cell_num(); cell_idx++) {
        Value cell;
        RC rc = temp_value_list.cell_at(cell_idx, cell);
        if (rc != RC::SUCCESS) {
          return rc;
        }
        LOG_DEBUG("value_list_tuple cell slot %d page %d tablename %s", 
                  cell.slot_num(), cell.page_num(), cell.table_name().c_str());
        tuple_data_.rid_list_.emplace_back(cell.page_num(), cell.slot_num());
        tuple_data_.table_name_list_.emplace_back(cell.table_name());
      }
      
      tuple_data_.set_rid(RID(source_tuple->raw_rid()));
      tuple_data_.set_table_name(source_tuple->raw_table_name());
      const auto cells = temp_value_list.cells();
      table_->make_record(temp_value_list.cell_num(), cells.data(), current_record_);
      tuple_data_.set_record(&current_record_);

      LOG_DEBUG("view record raw rid %s, raw table %s", 
                tuple_data_.raw_rid().to_string().c_str(), tuple_data_.raw_table_name().c_str());
      
      status = filter(tuple_data_, passed_filter);
      if (status != RC::SUCCESS) {
        LOG_TRACE("record filtered failed=%s", strrc(status));
        return status;
      }

      if (passed_filter) {
        sql_debug("get a tuple(view): %s", temp_value_list.to_string().c_str());
        break;
      } else {
        sql_debug("a tuple is filtered(view): %s", temp_value_list.to_string().c_str());
      }
    }
  } else {
    // Process regular table records
    while (OB_SUCC(status = record_scanner_.next(current_record_))) {
      LOG_DEBUG("got a record. rid=%s", current_record_.rid().to_string().c_str());
      
      tuple_data_.set_record(&current_record_);
      tuple_data_.set_rid(RID(current_record_.rid()));
      tuple_data_.set_table_name(table_->name());
      tuple_data_.table_alias_ = table_alias_;

      status = filter(tuple_data_, passed_filter);
      if (status != RC::SUCCESS) {
        LOG_TRACE("record filtered failed=%s", strrc(status));
        return status;
      }

      if (passed_filter) {
        sql_debug("get a tuple: %s", tuple_data_.to_string().c_str());
        break;
      } else {
        sql_debug("a tuple is filtered: %s", tuple_data_.to_string().c_str());
      }
    }
  }

  return status;
}

RC TableScanPhysicalOperator::close() 
{ 
  return record_scanner_.close_scan(); 
}

Tuple *TableScanPhysicalOperator::current_tuple()
{
  tuple_data_.set_record(&current_record_);
  return &tuple_data_;
}

string TableScanPhysicalOperator::param() const 
{ 
  return table_->name(); 
}

void TableScanPhysicalOperator::set_predicates(vector<unique_ptr<Expression>> &&exprs)
{
  predicates_ = std::move(exprs);
}

RC TableScanPhysicalOperator::filter(Tuple &tuple, bool &result)
{
  RC    status = RC::SUCCESS;
  Value val;

  bool encountered_true = false;
  LOG_DEBUG("table_get has %d predicates", predicates_.size());
  
  for (unique_ptr<Expression> &expr : predicates_) {
    status = expr->get_value(tuple, val);
    if (status != RC::SUCCESS) {
      return status;
    }

    bool predicate_result = val.get_boolean();
    
    if (predicate_result) {
      // For OR: any true means overall true
      if (is_or_conjunction) {
        result = true;
        return status;
      }
      encountered_true = true;
    } else {
      // For AND: any false means overall false
      if (!is_or_conjunction) {
        result = false;
        return status;
      }
    }
  }
  
  // AND case: all predicates were true
  // OR case: no predicate was true
  result = is_or_conjunction ? encountered_true : true;
  return status;
}
