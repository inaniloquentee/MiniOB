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

// Operator implementation for vectorized aggregation operations
class AggregateVecPhysicalOperator : public PhysicalOperator
{
public:
  AggregateVecPhysicalOperator(std::vector<Expression *> &&expressions);
  virtual ~AggregateVecPhysicalOperator() = default;

  PhysicalOperatorType type() const override { 
    return PhysicalOperatorType::AGGREGATE_VEC; 
  }

  RC open(Trx *trx) override;
  RC next(Chunk &chunk) override;
  RC close() override;

private:
  template <class STATE_TYPE, typename VAL_TYPE>
  void refresh_aggregate_state(void *state_mem, const Column &col_data);

  template <class STATE_TYPE, typename VAL_TYPE>
  void write_to_column(void *state_mem, Column &col_data)
  {
    STATE_TYPE *typed_state = reinterpret_cast<STATE_TYPE *>(state_mem);
    col_data.append_one((char *)&typed_state->data_value);
  }

private:
  // Container for managing aggregate state values
  class AggregateValues
  {
  public:
    AggregateValues() = default;
    ~AggregateValues()
    {
      for (auto &val_ptr : storage_) {
        free(val_ptr);
        val_ptr = nullptr;
      }
    }

    void insert(void *aggr_val) { 
      storage_.push_back(aggr_val); 
    }

    void *at(size_t index_val)
    {
      ASSERT(index_val <= storage_.size(), "index out of range");
      return storage_[index_val];
    }

    size_t sz() { 
      return storage_.size(); 
    }

  private:
    std::vector<void *> storage_;
  };

  std::vector<Expression *> aggregation_exprs_;
  std::vector<Expression *> val_exprs_;
  Chunk                     input_chunk_;
  Chunk                     result_chunk_;
  AggregateValues           aggregate_vals_;
};