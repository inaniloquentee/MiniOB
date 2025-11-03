/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "sql/operator/aggregate_vec_physical_operator.h"
#include <algorithm>
#include "sql/expr/aggregate_state.h"
#include "sql/expr/expression_tuple.h"
#include "sql/expr/composite_tuple.h"
#include "common/log/log.h"

using namespace std;
using namespace common;

AggregateVecPhysicalOperator::AggregateVecPhysicalOperator(vector<Expression *> &&expressions)
{
  aggregation_exprs_ = std::move(expressions);
  val_exprs_.reserve(aggregation_exprs_.size());

  ranges::for_each(aggregation_exprs_, [this](Expression *current_expr) {
    auto *      agg_expression = static_cast<AggregateExpr *>(current_expr);
    Expression *sub_expr       = agg_expression->child_operator().get();
    ASSERT(sub_expr != nullptr, "aggregation expr must have a child_operator expr");
    val_exprs_.emplace_back(sub_expr);
  });

  for (size_t position = 0; position < aggregation_exprs_.size(); position++) {
    auto &current_expr = aggregation_exprs_[position];
    ASSERT(current_expr->type() == ExprType::AGGREGATION, "expected an aggregation expr");
    auto *agg_expression = static_cast<AggregateExpr *>(current_expr);

    if (agg_expression->aggregate_type() == AggregateType::SUM) {
      if (agg_expression->value_type() == AttrType::INTS) {
        void *state_mem                     = malloc(sizeof(SumState<int>));
        ((SumState<int> *)state_mem)->data_value = 0;
        aggregate_vals_.insert(state_mem);
        result_chunk_.add_column(make_unique<Column>(AttrType::INTS, sizeof(int)), position);
      } else if (agg_expression->value_type() == AttrType::FLOATS) {
        void *state_mem                       = malloc(sizeof(SumState<float>));
        ((SumState<float> *)state_mem)->data_value = 0;
        aggregate_vals_.insert(state_mem);
        result_chunk_.add_column(make_unique<Column>(AttrType::FLOATS, sizeof(float)), position);
      }
    } else {
      ASSERT(false, "not supported aggregation type");
    }
  }
}

RC AggregateVecPhysicalOperator::open(Trx *trx)
{
  ASSERT(children_.size() == 1, "group by operator only support one child_operator, but got %d", children_.size());

  PhysicalOperator &child_op  = *children_[0];
  RC                status    = child_op.open(trx);
  if (OB_FAIL(status)) {
    LOG_INFO("failed to open child_operator operator. status_code=%s", strrc(status));
    return status;
  }

  while (OB_SUCC(status = child_op.next(input_chunk_))) {
    for (size_t iter_idx = 0; iter_idx < aggregation_exprs_.size(); iter_idx++) {
      Column col_buffer;
      val_exprs_[iter_idx]->get_column(input_chunk_, col_buffer);
      ASSERT(aggregation_exprs_[iter_idx]->type() == ExprType::AGGREGATION, "expect aggregate expr");
      auto *agg_expr = static_cast<AggregateExpr *>(aggregation_exprs_[iter_idx]);
      if (agg_expr->aggregate_type() == AggregateType::SUM) {
        if (agg_expr->value_type() == AttrType::INTS) {
          refresh_aggregate_state<SumState<int>, int>(aggregate_vals_.at(iter_idx), col_buffer);
        } else if (agg_expr->value_type() == AttrType::FLOATS) {
          refresh_aggregate_state<SumState<float>, float>(aggregate_vals_.at(iter_idx), col_buffer);
        } else {
          ASSERT(false, "not supported data_value type");
        }
      } else {
        ASSERT(false, "not supported aggregation type");
      }
    }
  }

  if (status == RC::RECORD_EOF) {
    status = RC::SUCCESS;
  }

  return status;
}
template <class STATE_TYPE, typename VAL_TYPE>
void AggregateVecPhysicalOperator::refresh_aggregate_state(void *state_mem, const Column &col_data)
{
  STATE_TYPE *typed_state = reinterpret_cast<STATE_TYPE *>(state_mem);
  VAL_TYPE *  raw_data    = (VAL_TYPE *)col_data.data();
  typed_state->update(raw_data, col_data.count());
}

RC AggregateVecPhysicalOperator::next(Chunk &chunk)
{
  // your code here
  exit(-1);
}

RC AggregateVecPhysicalOperator::close()
{
  children_[0]->close();
  LOG_INFO("close group by operator");
  return RC::SUCCESS;
}