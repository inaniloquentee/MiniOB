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

#include "sql/operator/predicate_physical_operator.h"
#include "common/log/log.h"
#include "sql/stmt/filter_stmt.h"
#include "storage/field/field.h"
#include "storage/record/record.h"

PredicatePhysicalOperator::PredicatePhysicalOperator(std::unique_ptr<Expression> expr) : expression_(std::move(expr))
{
  ASSERT(expression_->value_type() == AttrType::BOOLEANS, "predicate's expr should be BOOLEAN type");
}

RC PredicatePhysicalOperator::open(Trx *trx)
{
  if (children_.size() != 1) {
    LOG_WARN("predicate operator must has one child_operator");
    return RC::INTERNAL;
  }

  trx_ = trx;

  return children_[0]->open(trx);
}

RC PredicatePhysicalOperator::next()
{
  RC                status_code   = RC::SUCCESS;
  PhysicalOperator *physical_operator = children_.front().get();

  while (RC::SUCCESS == (status_code = physical_operator->next())) {
    Tuple *tuple_ptr = physical_operator->current_tuple();
    if (nullptr == tuple_ptr) {
      status_code = RC::INTERNAL;
      LOG_WARN("failed to get tuple_ptr from operator");
      break;
    }

    // 如果 outer_tuple 不为空，说明在子查询，我们用 JoinedTuple 来存储
    if (outer_tuple != nullptr) {
      LOG_DEBUG("msg from predicate_phy_oper: we are in subquery");
      JoinedTuple *joined_tuple = new JoinedTuple();
      joined_tuple->set_left(outer_tuple);
      joined_tuple->set_right(tuple_ptr);
      tuple_ptr = joined_tuple;
    }
    
    Value data_value;
    status_code = expression_->get_value(*tuple_ptr, data_value, trx_);
    if (status_code != RC::SUCCESS) {
      return status_code;
    }

    if (data_value.get_boolean()) {
      return status_code;
    }
  }
  return status_code;
}

RC PredicatePhysicalOperator::close()
{
  children_[0]->close();
  return RC::SUCCESS;
}

Tuple *PredicatePhysicalOperator::current_tuple() { return children_[0]->current_tuple(); }

RC PredicatePhysicalOperator::tuple_schema(TupleSchema &schema) const
{
  return children_[0]->tuple_schema(schema);
}
