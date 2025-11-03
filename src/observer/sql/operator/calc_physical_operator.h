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

#pragma once

#include "sql/operator/physical_operator.h"
#include "sql/expr/expression_tuple.h"

class CalcPhysicalOperator : public PhysicalOperator
{
public:
  CalcPhysicalOperator(std::vector<std::unique_ptr<Expression>> &&expr_list)
      : expr_collection_(std::move(expr_list)), tuple_data_(expr_collection_)
  {}

  virtual ~CalcPhysicalOperator() = default;

  PhysicalOperatorType type() const override { 
    return PhysicalOperatorType::CALC; 
  }

  std::string name() const override { 
    return "CALC"; 
  }
  
  std::string param() const override { 
    return ""; 
  }

  RC open(Trx *trx) override { 
    return RC::SUCCESS; 
  }
  
  RC next() override
  {
    RC status = RC::SUCCESS;
    if (has_output_) {
      status = RC::RECORD_EOF;
      return status;
    }
    has_output_ = true;

    int total_cells = tuple_data_.cell_num();
    for (int cell_idx = 0; cell_idx < total_cells; cell_idx++) {
      Value val;
      status = tuple_data_.cell_at(cell_idx, val);
      if (OB_FAIL(status)) {
        return status;
      }
    }
    return RC::SUCCESS;
  }
  
  RC close() override { 
    return RC::SUCCESS; 
  }

  int cell_num() const { 
    return tuple_data_.cell_num(); 
  }

  Tuple *current_tuple() override { 
    return &tuple_data_; 
  }

  const std::vector<std::unique_ptr<Expression>> &expressions() const { 
    return expr_collection_; 
  }

  RC tuple_schema(TupleSchema &schema) const override
  {
    for (const std::unique_ptr<Expression> &expr : expr_collection_) {
      schema.append_cell(expr->name());
    }
    return RC::SUCCESS;
  }

private:
  std::vector<std::unique_ptr<Expression>>     expr_collection_;
  ExpressionTuple<std::unique_ptr<Expression>> tuple_data_;
  bool                                         has_output_ = false;
};

};
