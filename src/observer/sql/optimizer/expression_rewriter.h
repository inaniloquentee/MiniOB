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

#pragma once

#include "sql/optimizer/rewrite_rule.h"
#include "sql/operator/logical_operator.h"
#include "sql/expression_obj/expression.h"
#include "common/result_status.h"
#include <memory>



class ExpressionRewriter : public RewriteRule
{
public:
  ExpressionRewriter();
  virtual ~ExpressionRewriter() = default;

  RC rewrite(std::unique_ptr<LogicalOperator> &operator_node, bool &change_made) override;

private:
  RC rewrite_expression(std::unique_ptr<Expression> &expression_obj, bool &change_made);

private:
  std::vector<std::unique_ptr<ExpressionRewriteRule>> expr_transformation_rules_;
};
