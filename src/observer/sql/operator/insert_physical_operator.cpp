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

#include "sql/operator/insert_physical_operator.h"
#include "sql/stmt/insert_stmt.h"
#include "storage/table/table.h"
#include "storage/table/view.h"
#include "storage/trx/trx.h"

using namespace std;

InsertPhysicalOperator::InsertPhysicalOperator(Table *table_pointer, vector<Value> &&values)
    : table_(table_pointer), values_(std::move(values))
{}

RC InsertPhysicalOperator::open(Trx *trx)
{
  RC status = RC::SUCCESS;
  Record rec;

  if (table_->is_view()) {
    // Reorganize values for view insertion
    auto *view = static_cast<View *>(table_);
    auto base_tables = view->base_tables();
    unordered_map<string, std::vector<Value>> values_by_table;
    unordered_map<string, Table *> table_map;
    
    for (auto *base_tbl : base_tables) {
      std::vector<Value> tbl_values;
      
      for (auto &base_field : *base_tbl->table_meta().field_metas()) {
        bool field_matched = false;
        Value field_value;
        size_t value_idx = 0;
        
        for (auto &view_field : *view->table_meta().field_metas()) {
          string actual_field_name = view->attrs_name().empty() ? 
            view_field.name() : 
            view->find_base_table_field_name(view_field.name());

          // Check if field is in user-specified attribute list
          if (!attrs_name_.empty()) {
            if (find(attrs_name_.begin(), attrs_name_.end(), view_field.name()) == attrs_name_.end()) {
              continue;
            }
          }

          if (strcmp(base_field.name(), actual_field_name.c_str()) == 0) {
            field_matched = true;
            field_value = values_[value_idx];
            break;
          }
          ++value_idx;
        }
        
        if (!field_matched) {
          if (!base_field.nullable()) {
            LOG_WARN("view insert error: field %s is not nullable", base_field.name()); 
            return RC::INVALID_ARGUMENT;
          }
          field_value.set_null();
        }
        tbl_values.push_back(field_value);
      }
      
      table_map[base_tbl->name()] = base_tbl;
      values_by_table[base_tbl->name()] = tbl_values;
    }
    
    // Perform insertions
    for (auto *base_tbl : base_tables) {
      auto &tbl_values = values_by_table[base_tbl->name()];
      Record tbl_rec;
      
      status = base_tbl->make_record(static_cast<int>(tbl_values.size()), tbl_values.data(), tbl_rec);
      if (status != RC::SUCCESS) {
        LOG_WARN("failed to make record. status_code=%s", strrc(status));
        return status;
      }
      
      status = trx->insert_record(base_tbl, tbl_rec);
      if (status != RC::SUCCESS) {
        LOG_WARN("failed to insert record by transaction. status_code=%s", strrc(status));
        return status;
      }
    }

  } else {
    status = table_->make_record(static_cast<int>(values_.size()), values_.data(), rec);
    if (status != RC::SUCCESS) {
      LOG_WARN("failed to make record. status_code=%s", strrc(status));
      return status;
    }

    status = trx->insert_record(table_, rec);
    if (status != RC::SUCCESS) {
      LOG_WARN("failed to insert record by transaction. status_code=%s", strrc(status));
    }
  }

  return status;
}

RC InsertPhysicalOperator::next() { return RC::RECORD_EOF; }

RC InsertPhysicalOperator::close() { return RC::SUCCESS; }
