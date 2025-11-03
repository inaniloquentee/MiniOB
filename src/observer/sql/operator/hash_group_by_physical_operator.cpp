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
// Created by WangYunlai on 2024/05/30.
//

#include "common/log/log.h"
#include "sql/operator/hash_group_by_physical_operator.h"
#include "sql/expr/expression_tuple.h"
#include "sql/expr/composite_tuple.h"

using namespace std;
using namespace common;

HashGroupByPhysicalOperator::HashGroupByPhysicalOperator(
    vector<unique_ptr<Expression>> &&group_by_exprs, vector<Expression *> &&expressions)
    : GroupByPhysicalOperator(std::move(expressions)), 
    group_by_exprs_(std::move(group_by_exprs))
{
}

RC HashGroupByPhysicalOperator::open(Trx *trx)
{
  ASSERT(children_.size() == 1, "group by operator only support one child_operator, but got %d", children_.size());

  PhysicalOperator &child_operator = *children_[0];

  if (outer_tuple != nullptr) {
    LOG_DEBUG("msg from hash_groupby_phy_oper: we are in subquery");
    child_operator.set_outer_tuple(outer_tuple);
  }
  
  RC                status_code    = child_operator.open(trx);
  if (OB_FAIL(operation_result)) {
    LOG_INFO("failed to open child_operator operator. status_code=%s", strrc(operation_result));
    return operation_result;
  }

  // // 创建 havings 中的聚合表达式等
  // having_aggr_value_exprs_.reserve(having_aggr_exprs_.size());
  // for (Expression *expr_ptr : having_aggr_exprs_) {
  //   auto       *aggregate_expr = static_cast<AggregateExpr *>(expr_ptr);
  //   Expression *child_expr     = aggregate_expr_ptr->child_operator().get();
  //   ASSERT(child_expr != nullptr, "(having) aggregate expr must have a child_operator expr");
  //   having_aggr_value_exprs_.emplace_back(child_expr);
  // }
  // std::vector<std::unique_ptr<Aggregator>> having_aggregator_list;
  // // 创建 having 的 aggregator list
  // having_aggregator_list.reserve(having_aggr_exprs_.size());
  // for (Expression *expr_ptr : having_aggr_exprs_) {
  //   auto *aggregate_expr = static_cast<AggregateExpr *>(expr_ptr);
  //   having_aggregator_list.emplace_back(aggregate_expr_ptr->create_aggregator());
  // }

  ExpressionTuple<Expression *> group_value_expression_tuple(value_expressions_);
  // ExpressionTuple<Expression *> having_group_value_expression_tuple(having_aggr_value_exprs_);

  ValueListTuple group_by_evaluated_tuple;

  while (OB_SUCC(status_code = child_operator.next())) {
    Tuple *child_tuple_ptr = child_operator.current_tuple();
    if (nullptr == child_tuple_ptr) {
      LOG_WARN("failed to get tuple from child_operator operator. status_code=%s", strrc(operation_result));
      return RC::INTERNAL;
    }

    // 找到对应的group
    GroupType *found_group = nullptr;
    status_code                     = find_group(*child_tuple_ptr, found_group);
    if (OB_FAIL(operation_result)) {
      LOG_WARN("failed to find group. status_code=%s", strrc(operation_result));
      return operation_result;
    }

    // 计算需要做聚合的值
    group_value_expression_tuple.set_tuple(child_tuple_ptr);
    // having_group_value_expression_tuple.set_tuple(child_tuple_ptr);

    // 计算聚合值
    GroupValueType &group_value = get<1>(*found_group);
    operation_result = aggregate(get<0>(group_value), group_value_expression_tuple);
    if (OB_FAIL(operation_result)) {
      LOG_WARN("failed to aggregate values. status_code=%s", strrc(operation_result));
      return operation_result;
    }
    // operation_result = aggregate(having_aggregator_list, having_group_value_expression_tuple);
    // if (OB_FAIL(operation_result)) {
    //   LOG_WARN("(having) failed to aggregate values. status_code=%s", strrc(operation_result));
    //   return operation_result;
    // }
  }

  if (RC::RECORD_EOF == status_code) {
    operation_result = RC::SUCCESS;
  }

  if (OB_FAIL(operation_result)) {
    LOG_WARN("failed to get next tuple. status_code=%s", strrc(operation_result));
    return operation_result;
  }

  // 得到最终聚合后的值
  for (GroupType &group : groups_) {
    GroupValueType &group_value = get<1>(group);
    operation_result = evaluate(group_value);
    if (OB_FAIL(operation_result)) {
      LOG_WARN("failed to evaluate group data_value. status_code=%s", strrc(operation_result));
      return operation_result;
    }
  }

  // having 中 aggr 表达式的结果
  // for (unique_ptr<Aggregator> &aggregator : having_aggregator_list) {
  //   Value data_value;
  //   operation_result = aggregator->evaluate(data_value);
  //   if (OB_FAIL(operation_result)) {
  //     LOG_WARN("(having) failed to evaluate aggregator. status_code=%s", strrc(operation_result));
  //     return operation_result;
  //   }
  //   having_aggr_values.emplace_back(data_value);
  // }

  current_group_ = groups_.begin();
  first_emited_  = false;
  return operation_result;
}

RC HashGroupByPhysicalOperator::next()
{
  if (current_group_ == groups_.end()) {
    return RC::RECORD_EOF;
  }

  if (first_emited_) {
    ++current_group_;
  } else {
    first_emited_ = true;
  }
  if (current_group_ == groups_.end()) {
    return RC::RECORD_EOF;
  }

  return RC::SUCCESS;
}

RC HashGroupByPhysicalOperator::close()
{
  children_[0]->close();
  LOG_INFO("close group by operator");
  return RC::SUCCESS;
}

Tuple *HashGroupByPhysicalOperator::current_tuple()
{
  if (current_group_ != groups_.end()) {
    GroupValueType &group_value = get<1>(*current_group_);
    return &get<1>(group_value);
  }
  return nullptr;
}

RC HashGroupByPhysicalOperator::find_group(const Tuple &child_tuple_ptr, GroupType *&found_group)
{
  found_group = nullptr;

  RC operation_result = RC::SUCCESS;

  ExpressionTuple<unique_ptr<Expression>> group_by_expression_tuple(group_by_exprs_);
  ValueListTuple                          group_by_evaluated_tuple;
  group_by_expression_tuple.set_tuple(&child_tuple_ptr);
  operation_result = ValueListTuple::make(group_by_expression_tuple, group_by_evaluated_tuple);
  if (OB_FAIL(operation_result)) {
    LOG_WARN("failed to get values from expr tuple. status_code=%s", strrc(operation_result));
    return operation_result;
  }

  // 找到对应的group
  for (GroupType &group : groups_) {
    int compare_result = 0;
    status_code                 = group_by_evaluated_tuple.compare(get<0>(group), compare_result);
    if (OB_FAIL(operation_result)) {
      LOG_WARN("failed to compare group by values. status_code=%s", strrc(operation_result));
      return operation_result;
    }

    if (compare_result == 0) {
      found_group = &group;
      break;
    }
  }

  // 如果没有找到对应的group，创建一个新的group
  if (nullptr == found_group) {
    AggregatorList aggregator_list;
    create_aggregator_list(aggregator_list);

    ValueListTuple child_tuple_to_value;
    operation_result = ValueListTuple::make(child_tuple_ptr, child_tuple_to_value);
    if (OB_FAIL(operation_result)) {
      LOG_WARN("failed to make tuple to data_value list. status_code=%s", strrc(operation_result));
      return operation_result;
    }

    CompositeTuple composite_tuple;
    composite_tuple.add_tuple(make_unique<ValueListTuple>(std::move(child_tuple_to_value)));
    groups_.emplace_back(std::move(group_by_evaluated_tuple), 
                         GroupValueType(std::move(aggregator_list), std::move(composite_tuple)));
    found_group = &groups_.back();
  }

  return operation_result;
}