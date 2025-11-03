/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#pragma once

#include "sql/operator/physical_operator.h"

// Vectorized physical operator for expr evaluation
class ExprVecPhysicalOperator : public PhysicalOperator
{
public:
  ExprVecPhysicalOperator(std::vector<Expression *> &&expr_list);

  virtual ~ExprVecPhysicalOperator() = default;

  PhysicalOperatorType type() const override { 
    return PhysicalOperatorType::EXPR_VEC; 
  }

  RC open(Trx *trx) override;
  RC next(Chunk &chunk) override;
  RC close() override;

private:
  std::vector<Expression *> expr_collection_;
  Chunk                     input_data_;
  Chunk                     output_data_;
};