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
// Created by Wangyunlai on 2022/12/30.
//

#include "sql/optimizer/predicate_pushdown_rewriter.h"
#include "common/log/log.h"
#include "sql/expression_obj/expression.h"
#include "sql/operator/logical_operator.h"
#include "sql/operator/table_get_logical_operator.h"

RC PredicatePushdownRewriter::rewrite(std::unique_ptr<LogicalOperator> &operator_node, bool &change_made)
{
  RC result_status = RC::SUCCESS;
  if (operator_node->type() != LogicalOperatorType::PREDICATE) {
    return result_status;
  }

  if (operator_node->children().size() != 1) {
    return result_status;
  }

  std::unique_ptr<LogicalOperator> &child_node = operator_node->children().front();
  if (child_node->type() != LogicalOperatorType::TABLE_GET) {
    return result_status;
  }

  auto table_get_oper = static_cast<TableGetLogicalOperator *>(child_node.get());

  std::vector<std::unique_ptr<Expression>> &predicate_oper_exprs = operator_node->expressions();
  if (predicate_oper_exprs.size() != 1) {
    return result_status;
  }

  std::unique_ptr<Expression>             &predicate_expr = predicate_oper_exprs.front();
  std::vector<std::unique_ptr<Expression>> pushdown_exprs;
  result_status = get_exprs_can_pushdown(predicate_expr, pushdown_exprs);
  if (result_status != RC::SUCCESS) {
    LOG_WARN("failed to get exprs can pushdown. result_status=%s", strrc(result_status));
    return result_status;
  }
  
  bool is_or = false;
  if (predicate_expr != nullptr && predicate_expr->type() == ExprType::CONJUNCTION) {
    auto conjunction_expr = static_cast<ConjunctionExpr *>(predicate_expr.get());
    if (conjunction_expr->conjunction_type() == ConjunctionExpr::Type::OR) {
      if (conjunction_expr->has_rewrite_tried_) {
        change_made = false;
        return result_status;
      }
      is_or = true;
      // 对于 OR 来说
      if (!pushdown_exprs.empty() && !conjunction_expr->children().empty()) {
        LOG_DEBUG("saw OR conjunction, pushdown_exprs has %d exprs, conjunction_expr has %d exprs, no need to pushdown anymore",
                  pushdown_exprs.size(),
                  conjunction_expr->children().size());
        // 两个地方都有条件，一个是下推的，一个是剩下的，这种情况其实不要下推了。
        // 加回来
        std::vector<std::unique_ptr<Expression>> &child_exprs = conjunction_expr->children();
        for (auto &expression_obj : pushdown_exprs) {
          child_exprs.emplace_back(std::move(expression_obj));
        }
        pushdown_exprs.clear();
        change_made = true;
        conjunction_expr->has_rewrite_tried_ = true;
      }
    }
    LOG_DEBUG("conjunction_expr has %d exprs now", conjunction_expr->children().size());
  }

  if (!predicate_expr || is_empty_predicate(predicate_expr)) {
    // 所有的表达式都下推到了下层算子
    // 这个predicate operator其实就可以不要了。但是这里没办法删除，弄一个空的表达式吧
    LOG_TRACE("all expressions of predicate operator were pushdown to table get operator, then make a fake one");

    Value value((bool)true);
    predicate_expr = std::unique_ptr<Expression>(new ValueExpr(value));
  }

  if (!pushdown_exprs.empty()) {
    change_made = true;
    table_get_oper->set_predicates(std::move(pushdown_exprs));
    table_get_oper->is_or_conjunction = is_or;
  }
  return result_status;
}

bool PredicatePushdownRewriter::is_empty_predicate(std::unique_ptr<Expression> &expression_obj)
{
  bool bool_ret = false;
  if (!expression_obj) {
    return true;
  }

  if (expression_obj->type() == ExprType::CONJUNCTION) {
    ConjunctionExpr *conjunction_expr = static_cast<ConjunctionExpr *>(expression_obj.get());
    if (conjunction_expr->children().empty()) {
      bool_ret = true;
    }
  }

  return bool_ret;
}

/**
 * 查看表达式是否可以直接下放到table get算子的filter
 * @param expression_obj 是当前的表达式。如果可以下放给table get 算子，执行完成后expr就失效了
 * @param pushdown_exprs 当前所有要下放给table get 算子的filter。此函数执行多次，
 *                       pushdown_exprs 只会增加，不要做清理操作
 */
RC PredicatePushdownRewriter::get_exprs_can_pushdown(
    std::unique_ptr<Expression> &expression_obj, std::vector<std::unique_ptr<Expression>> &pushdown_exprs)
{
  RC result_status = RC::SUCCESS;
  if (expression_obj->type() == ExprType::CONJUNCTION) {
    ConjunctionExpr *conjunction_expr = static_cast<ConjunctionExpr *>(expression_obj.get());
    // 或 操作的比较，太复杂，现在不考虑
    // 如果是或，并且child_exprs中**存在**不是常量和Field的条件，那么其实下推没什么必要。因为不知道非常量和Field的条件是否为真，filter不能过滤任何数据。
    // 但是如果全是常量和Field，那么可以下推
    // if (conjunction_expr->conjunction_type() == ConjunctionExpr::Type::OR) {
    //   LOG_WARN("unsupported or operation");
    //   result_status = RC::UNIMPLEMENTED;
    //   return result_status;
    // }
    std::vector<std::unique_ptr<Expression>> &child_exprs = conjunction_expr->children();
    for (auto iter = child_exprs.begin(); iter != child_exprs.end();) {
      // 对每个子表达式(ComparisonExpr)，判断是否可以下放到table get 算子
      result_status = get_exprs_can_pushdown(*iter, pushdown_exprs);
      if (result_status != RC::SUCCESS) {
        LOG_WARN("failed to get pushdown expressions. result_status=%s", strrc(result_status));
        return result_status;
      }

      if (!*iter) {
        // 使用 erase 的返回值更新迭代器
        iter = child_exprs.erase(iter);
      } else {
        ++iter;
      }
    }
  } else if (expression_obj->type() == ExprType::COMPARISON) {
    // 如果是比较操作，并且比较的左边或右边是表某个列值，那么就下推下去
    auto   comparison_expr = static_cast<ComparisonExpr *>(expression_obj.get());

    std::unique_ptr<Expression> &left_expr  = comparison_expr->left();
    std::unique_ptr<Expression> &right_expr = comparison_expr->right();
    // 比较操作的左右两边只要有一个是取列字段值的并且另一边也是取字段值或常量，就pushdown
    if (left_expr->type() != ExprType::FIELD && right_expr->type() != ExprType::FIELD) {
      return result_status;
    }
    if ((left_expr->type() != ExprType::FIELD && left_expr->type() != ExprType::VALUE) ||
        (right_expr->type() != ExprType::FIELD && right_expr->type() != ExprType::VALUE)) {
      return result_status;
    }

    pushdown_exprs.emplace_back(std::move(expression_obj));
  }
  return result_status;
}
