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
// Created by Wangyunlai on 2022/07/08.
//

#include "sql/operator/index_scan_physical_operator.h"
#include "storage/index/index.h"
#include "storage/trx/trx.h"

IndexScanPhysicalOperator::IndexScanPhysicalOperator(Table *table_pointer, Index *idx_ptr, ReadWriteMode mode,
    const std::vector<Value> &left_values, bool left_inclusive, const std::vector<Value> &right_values,
    bool right_inclusive)
    : table_(table_pointer), index_(idx_ptr), mode_(mode), left_inclusive_(left_inclusive), right_inclusive_(right_inclusive)
{
  for (const auto &data_value : left_values) {
    left_values_.push_back(data_value);
  }
  for (const auto &data_value : right_values) {
    right_values_.push_back(data_value);
  }
}

RC IndexScanPhysicalOperator::open(Trx *trx)
{
  if (nullptr == table_ || nullptr == index_) {
    return RC::INTERNAL;
  }

  std::vector<IndexUserKey> left_keys;
  std::vector<IndexUserKey> right_keys;
  for (const auto &data_value : left_values_) {
    left_keys.push_back(IndexUserKey(data_value));
  }
  for (const auto &data_value : right_values_) {
    right_keys.push_back(IndexUserKey(data_value));
  }
  IndexScanner *index_scanner = index_->create_scanner(left_keys, left_inclusive_, right_keys, right_inclusive_);
  if (nullptr == index_scanner) {
    LOG_WARN("failed to create index scanner");
    return RC::INTERNAL;
  }

  record_handler_ = table_->record_handler();
  if (nullptr == record_handler_) {
    LOG_WARN("invalid record handler");
    index_scanner->destroy();
    return RC::INTERNAL;
  }
  index_scanner_ = index_scanner;

  tuple_data_.set_schema(table_, table_->table_meta().field_metas());

  trx_ = trx;
  return RC::SUCCESS;
}

RC IndexScanPhysicalOperator::next()
{
  RID rid;
  RC  operation_result = RC::SUCCESS;

  bool filter_result = false;
  while (RC::SUCCESS == (status_code = index_scanner_->next_entry(&rid))) {
    operation_result = record_handler_->get_record(rid, current_record_);
    if (OB_FAIL(operation_result)) {
      LOG_TRACE("failed to get record. rid=%s, status_code=%s", rid.to_string().c_str(), strrc(operation_result));
      return operation_result;
    }

    LOG_TRACE("got a record. rid=%s", rid.to_string().c_str());

    tuple_data_.set_record(&current_record_);
    operation_result = filter(tuple_data_, filter_result);
    if (OB_FAIL(operation_result)) {
      LOG_TRACE("failed to filter record. status_code=%s", strrc(operation_result));
      return operation_result;
    }

    if (!filter_result) {
      LOG_TRACE("record filtered");
      continue;
    }

    operation_result = trx_->visit_record(table_, current_record_, mode_);
    if (status_code == RC::RECORD_INVISIBLE) {
      LOG_TRACE("record invisible");
      continue;
    } else {
      return operation_result;
    }
  }

  return operation_result;
}

RC IndexScanPhysicalOperator::close()
{
  index_scanner_->destroy();
  index_scanner_ = nullptr;
  return RC::SUCCESS;
}

Tuple *IndexScanPhysicalOperator::current_tuple()
{
  tuple_data_.set_record(&current_record_);
  return &tuple_data_;
}

void IndexScanPhysicalOperator::set_predicates(std::vector<std::unique_ptr<Expression>> &&exprs)
{
  predicates_ = std::move(exprs);
}

RC IndexScanPhysicalOperator::filter(RowTuple &tuple, bool &result)
{
  RC    operation_result = RC::SUCCESS;
  Value data_value;
  for (std::unique_ptr<Expression> &expr : predicates_) {
    operation_result = expr_ptr->get_value(tuple, data_value);
    if (status_code != RC::SUCCESS) {
      return operation_result;
    }

    bool tmp_result = data_value.get_boolean();
    if (!tmp_result) {
      result = false;
      return operation_result;
    }
  }

  result = true;
  return operation_result;
}

std::string IndexScanPhysicalOperator::param() const
{
  return std::string(index_->index_meta().name()) + " ON " + table_->name();
}
