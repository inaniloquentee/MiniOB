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
// Created by Wangyunlai on 2022/12/29.
//

#include "sql/optimizer/rewriter.h"
#include "common/log/log.h"
#include "sql/operator/logical_operator.h"
#include "sql/optimizer/expression_rewriter.h"
#include "sql/optimizer/predicate_pushdown_rewriter.h"
#include "sql/optimizer/predicate_rewrite.h"

Rewriter::Rewriter()
{
  transformation_rules_.emplace_back(new ExpressionRewriter);
  transformation_rules_.emplace_back(new PredicateRewriteRule);
  transformation_rules_.emplace_back(new PredicatePushdownRewriter);
}

RC Rewriter::rewrite(std::unique_ptr<LogicalOperator> &operator_node, bool &change_made)
{
  RC result_status = RC::SUCCESS;

  change_made = false;
  for (std::unique_ptr<RewriteRule> &rule : transformation_rules_) {
    bool sub_change_made = false;

    result_status = rule->rewrite(operator_node, sub_change_made);
    if (result_status != RC::SUCCESS) {
      LOG_WARN("failed to rewrite logical operator. result_status=%s", strrc(result_status));
      return result_status;
    }

    if (sub_change_made && !change_made) {
      change_made = true;
    }
  }

  if (result_status != RC::SUCCESS) {
    return result_status;
  }

  std::vector<std::unique_ptr<LogicalOperator>> &child_opers = operator_node->children();
  for (auto &child_node : child_opers) {
    bool sub_change_made = false;
    result_status                   = this->rewrite(child_node, sub_change_made);
    if (result_status != RC::SUCCESS) {
      LOG_WARN("failed to rewrite child operator_node. result_status=%s", strrc(result_status));
      return result_status;
    }

    if (sub_change_made && !change_made) {
      change_made = true;
    }
  }
  return result_status;
}
