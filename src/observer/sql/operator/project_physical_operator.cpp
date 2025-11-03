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
// Created by WangYunlai on 2022/07/01.
//

#include "sql/operator/project_physical_operator.h"
#include "common/log/log.h"
#include "storage/record/record.h"
#include "storage/table/table.h"

using namespace std;

ProjectPhysicalOperator::ProjectPhysicalOperator(vector<unique_ptr<Expression>> &&expressions, int limit)
    : expr_list_(std::move(expressions)), tuple_data_(expr_list_), limit_(limit)
{
}

RC ProjectPhysicalOperator::open(Trx *trx)
{
  if (children_.empty()) {
    return RC::SUCCESS;
  }

  PhysicalOperator *child_op = children_[0].get();

  if (outer_tuple != nullptr) {
    LOG_DEBUG("msg from project_phy_oper: we are in subquery");
    child_op->set_outer_tuple(outer_tuple);
  }

  RC                status_code    = child_op->open(trx);
  if (status_code != RC::SUCCESS) {
    LOG_WARN("failed to open child_operator operator: %s", strrc(operation_result));
    return operation_result;
  }

  return RC::SUCCESS;
}

RC ProjectPhysicalOperator::next()
{
  if (children_.empty() || (limit_ >= 0 && count_ >= limit_)) {
    return RC::RECORD_EOF;
  }
  count_++;
  return children_[0]->next();
}

RC ProjectPhysicalOperator::close()
{
  if (!children_.empty()) {
    children_[0]->close();
  }
  return RC::SUCCESS;
}
Tuple *ProjectPhysicalOperator::current_tuple()
{
  tuple_data_.set_tuple(children_[0]->current_tuple());
  return &tuple_data_;
}

RC ProjectPhysicalOperator::tuple_schema(TupleSchema &schema) const
{
  for (const unique_ptr<Expression> &expr : expr_list_) {
    schema.append_cell(expr->name());
  }
  return RC::SUCCESS;
}