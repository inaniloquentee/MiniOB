/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "sql/operator/expr_vec_physical_operator.h"
#include "sql/expr/expression_tuple.h"
#include "sql/expr/composite_tuple.h"
#include "common/log/log.h"

using namespace std;
using namespace common;

ExprVecPhysicalOperator::ExprVecPhysicalOperator(std::vector<Expression *> &&expr_list)
{
  expr_collection_ = std::move(expr_list);
}

RC ExprVecPhysicalOperator::open(Trx *trx)
{
  ASSERT(children_.size() == 1, "group by operator only support one child_operator, but got %d", children_.size());

  PhysicalOperator &child_op = *children_[0];
  RC                status   = child_op.open(trx);
  if (OB_FAIL(status)) {
    LOG_INFO("failed to open child_operator operator. status_code=%s", strrc(status));
    return status;
  }
  return status;
}

RC ExprVecPhysicalOperator::next(Chunk &chunk)
{
  RC status = RC::SUCCESS;
  ASSERT(children_.size() == 1, "group by operator only support one child_operator, but got %d", children_.size());

  PhysicalOperator &child_op = *children_[0];
  chunk.reset();
  output_data_.reset();
  if (OB_SUCC(status = child_op.next(input_data_))) {
    for (size_t position = 0; position < expr_collection_.size(); position++) {
      auto col_ptr = std::make_unique<Column>();
      expr_collection_[position]->get_column(input_data_, *col_ptr);
      output_data_.add_column(std::move(col_ptr), position);
    }
    chunk.reference(output_data_);
  }
  return status;
}

RC ExprVecPhysicalOperator::close()
{
  children_[0]->close();
  LOG_INFO("close group by operator");
  return RC::SUCCESS;
}