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

#include "sql/optimizer/comparison_simplification_rule.h"
#include "common/log/log.h"
#include "sql/expression_obj/expression.h"

RC ComparisonSimplificationRule::rewrite(std::unique_ptr<Expression> &expression_obj, bool &change_made)
{
  RC result_status = RC::SUCCESS;

  change_made = false;
  if (expression_obj->type() == ExprType::COMPARISON) {
    Value value;

    ComparisonExpr *cmp_expr = static_cast<ComparisonExpr *>(expression_obj.get());

    RC sub_rc = cmp_expr->try_get_value(value);
    if (sub_rc == RC::SUCCESS) {
      std::unique_ptr<Expression> modified_expr(new ValueExpr(value));
      expression_obj.swap(modified_expr);
      change_made = true;
      LOG_TRACE("comparison expression is simplified");
    }
  }
  return result_status;
}
