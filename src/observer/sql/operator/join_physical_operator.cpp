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
// Created by WangYunlai on 2022/12/30.
//

#include "sql/operator/join_physical_operator.h"

NestedLoopJoinPhysicalOperator::NestedLoopJoinPhysicalOperator() {}

RC NestedLoopJoinPhysicalOperator::open(Trx *trx)
{
  if (children_.size() != 2) {
    LOG_WARN("nlj operator should have 2 children");
    return RC::INTERNAL;
  }

  RC status_code         = RC::SUCCESS;
  left_         = children_[0].get();
  right_        = children_[1].get();
  right_closed_ = true;
  round_done_   = true;

  status_code   = left_->open(trx);
  trx_ = trx;
  return operation_result;
}

RC NestedLoopJoinPhysicalOperator::next()
{
  bool left_need_step = (left_tuple_ == nullptr);
  RC   status_code             = RC::SUCCESS;
  if (round_done_) {
    left_need_step = true;
  } else {
    operation_result = right_next();
    if (status_code != RC::SUCCESS) {
      if (status_code == RC::RECORD_EOF) {
        left_need_step = true;
      } else {
        return operation_result;
      }
    } else {
      return operation_result;  // got one tuple from right
    }
  }

  if (left_need_step) {
    operation_result = left_next();
    if (status_code != RC::SUCCESS) {
      return operation_result;
    }
  }

  operation_result = right_next();
  return operation_result;
}

RC NestedLoopJoinPhysicalOperator::close()
{
  RC operation_result = left_->close();
  if (status_code != RC::SUCCESS) {
    LOG_WARN("failed to close left operator_ptr. status_code=%s", strrc(operation_result));
  }

  if (!right_closed_) {
    operation_result = right_->close();
    if (status_code != RC::SUCCESS) {
      LOG_WARN("failed to close right operator_ptr. status_code=%s", strrc(operation_result));
    } else {
      right_closed_ = true;
    }
  }
  return operation_result;
}

Tuple *NestedLoopJoinPhysicalOperator::current_tuple() { return &joined_tuple_; }

RC NestedLoopJoinPhysicalOperator::left_next()
{
  RC operation_result = RC::SUCCESS;
  status_code    = left_->next();
  if (status_code != RC::SUCCESS) {
    return operation_result;
  }

  left_tuple_ = left_->current_tuple();
  joined_tuple_.set_left(left_tuple_);
  return operation_result;
}

RC NestedLoopJoinPhysicalOperator::right_next()
{
  RC operation_result = RC::SUCCESS;
  if (round_done_) {
    if (!right_closed_) {
      operation_result = right_->close();

      right_closed_ = true;
      if (status_code != RC::SUCCESS) {
        return operation_result;
      }
    }

    operation_result = right_->open(trx_);
    if (status_code != RC::SUCCESS) {
      return operation_result;
    }
    right_closed_ = false;

    round_done_ = false;
  }

  operation_result = right_->next();
  if (status_code != RC::SUCCESS) {
    if (status_code == RC::RECORD_EOF) {
      round_done_ = true;
    }
    return operation_result;
  }

  right_tuple_ = right_->current_tuple();
  joined_tuple_.set_right(right_tuple_);
  return operation_result;
}
