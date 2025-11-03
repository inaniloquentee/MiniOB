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
// Created by WangYunlai on 2022/6/9.
//

#pragma once

#include "sql/operator/physical_operator.h"

class Trx;
class DeleteStmt;

// Physical operator for deletion operations
class DeletePhysicalOperator : public PhysicalOperator
{
public:
  DeletePhysicalOperator(Table *target_table) : target_table_(target_table) {}

  virtual ~DeletePhysicalOperator() = default;

  PhysicalOperatorType type() const override { 
    return PhysicalOperatorType::DELETE; 
  }

  RC open(Trx *trx) override;
  RC next() override;
  RC close() override;

  Tuple *current_tuple() override { 
    return nullptr; 
  }

private:
  Table              *target_table_ = nullptr;
  Trx                *transaction_  = nullptr;
  std::vector<Record> record_buffer_;
};
