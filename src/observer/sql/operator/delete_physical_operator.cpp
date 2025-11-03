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
// Created by WangYunlai on 2022/6/27.
//

#include "sql/operator/delete_physical_operator.h"
#include "storage/table/table.h"
#include "storage/trx/trx.h"
#include "common/log/log.h"

RC DeletePhysicalOperator::open(Trx *trx)
{
  if (children_.empty()) {
    return RC::SUCCESS;
  }

  std::unique_ptr<PhysicalOperator> &child_operator = children_[0];

  RC result = child_operator->open(trx);
  if (result != RC::SUCCESS) {
    LOG_WARN("failed to open child_operator operator: %s", strrc(result));
    return result;
  }

  transaction_ = trx;

  // Collect records for deletion
  while (OB_SUCC(result = child_operator->next())) {
    Tuple *current_tuple_ptr = child_operator->current_tuple();
    if (nullptr == current_tuple_ptr) {
      LOG_WARN("failed to get current record: %s", strrc(result));
      return RC::INTERNAL;
    }

    RowTuple *row_tuple_ptr = static_cast<RowTuple *>(current_tuple_ptr);
    Record   &record_data   = row_tuple_ptr->record();
    record_buffer_.emplace_back(std::move(record_data));
  }

  child_operator->close();

  // Execute deletion for collected records
  // Transaction guarantees record validity in concurrent scenarios
  for (Record &record_data : record_buffer_) {
    result = transaction_->delete_record(target_table_, record_data);
    if (result != RC::SUCCESS) {
      LOG_WARN("failed to delete record: %s", strrc(result));
      return result;
    }
  }

  return RC::SUCCESS;
}

RC DeletePhysicalOperator::next()
{
  return RC::RECORD_EOF;
}

RC DeletePhysicalOperator::close()
{
  return RC::SUCCESS;
}
