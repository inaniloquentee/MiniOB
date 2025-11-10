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
// Created by Wangyunlai on 2022/12/13.
//

#include "sql/optimizer/expression_rewriter.h"
#include "common/log/log.h"
#include "sql/optimizer/comparison_simplification_rule.h"
#include "sql/optimizer/conjunction_simplification_rule.h"

using namespace std;

ExpressionRewriter::ExpressionRewriter()
{
  expr_transformation_rules_.emplace_back(new ComparisonSimplificationRule);
  expr_transformation_rules_.emplace_back(new ConjunctionSimplificationRule);
}

RC ExpressionRewriter::rewrite(unique_ptr<LogicalOperator> &operator_node, bool &change_made)
{
  RC result_status = RC::SUCCESS;

  bool sub_change_made = false;

  vector<unique_ptr<Expression>> &expressions = operator_node->expressions();
  for (unique_ptr<Expression> &expression_obj : expressions) {
    result_status = rewrite_expression(expression_obj, sub_change_made);
    if (result_status != RC::SUCCESS) {
      break;
    }

    if (sub_change_made && !change_made) {
      change_made = true;
    }
  }

  if (result_status != RC::SUCCESS) {
    return result_status;
  }

  vector<unique_ptr<LogicalOperator>> &child_opers = operator_node->children();
  for (unique_ptr<LogicalOperator> &child_node : child_opers) {
    bool sub_change_made = false;
    result_status                   = rewrite(child_node, sub_change_made);
    if (sub_change_made && !change_made) {
      change_made = true;
    }
    if (result_status != RC::SUCCESS) {
      break;
    }
  }
  return result_status;
}

RC ExpressionRewriter::rewrite_expression(unique_ptr<Expression> &expression_obj, bool &change_made)
{
  RC result_status = RC::SUCCESS;

  change_made = false;
  for (unique_ptr<ExpressionRewriteRule> &rule : expr_transformation_rules_) {
    bool sub_change_made = false;

    result_status                   = rule->rewrite(expression_obj, sub_change_made);
    if (sub_change_made && !change_made) {
      change_made = true;
    }
    if (result_status != RC::SUCCESS) {
      break;
    }
  }

  if (change_made || result_status != RC::SUCCESS) {
    return result_status;
  }

  switch (expression_obj->type()) {
    case ExprType::FIELD:
    case ExprType::VALUE: {
      // do nothing
    } break;

    case ExprType::CAST: {
      unique_ptr<Expression> &child_expr = (static_cast<CastExpr *>(expression_obj.get()))->child();

      result_status                                      = rewrite_expression(child_expr, change_made);
    } break;

    case ExprType::COMPARISON: {
      auto                         comparison_expr = static_cast<ComparisonExpr *>(expression_obj.get());

      unique_ptr<Expression> &left_expr       = comparison_expr->left();
      unique_ptr<Expression> &right_expr      = comparison_expr->right();

      bool left_change_made = false;

      result_status                    = rewrite_expression(left_expr, left_change_made);
      if (result_status != RC::SUCCESS) {
        return result_status;
      }

      bool right_change_made = false;

      result_status                     = rewrite_expression(right_expr, right_change_made);
      if (result_status != RC::SUCCESS) {
        return result_status;
      }

      if (left_change_made || right_change_made) {
        change_made = true;
      }
    } break;

    case ExprType::CONJUNCTION: {
      auto                                      conjunction_expr = static_cast<ConjunctionExpr *>(expression_obj.get());

      vector<unique_ptr<Expression>> &children         = conjunction_expr->children();
      for (unique_ptr<Expression> &child_expr : children) {
        bool sub_change_made = false;

        result_status                   = rewrite_expression(child_expr, sub_change_made);
        if (result_status != RC::SUCCESS) {

          LOG_WARN("failed to rewriter conjunction sub expression. result_status=%s", strrc(result_status));
          return result_status;
        }

        if (sub_change_made && !change_made) {
          change_made = true;
        }
      }
    } break;

    default: {
      // do nothing
    } break;
  }
  return result_status;
}
