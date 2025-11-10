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
// Created by Wangyunlai on 2024/5/31.
//

#pragma once

#include <vector>

#include "sql/expr/tuple.h"
#include "common/value.h"
#include "common/rc.h"

template <typename ExprPointerType>
class ExpressionTuple : public Tuple
{
public:
  ExpressionTuple(const std::vector<ExprPointerType> &expressions) : expressions_(expressions) {}
  virtual ~ExpressionTuple() = default;

  void set_tuple(const Tuple *tuple_ptr) { child_tuple_ = tuple_ptr; }

  [[nodiscard]] const Tuple *child_tuple() const { return child_tuple_; }

  int cell_num() const override { return static_cast<int>(expressions_.size()); }

  RC cell_at(int idx_val, Value &cell) const override
  {
    if (idx_val < 0 || idx_val >= cell_num()) {
      return RC::INVALID_ARGUMENT;
    }

    const ExprPointerType &expression = expressions_[idx_val];
    return get_value(expression, cell);
  }

  RC spec_at(int idx_val, TupleCellSpec &spec) const override
  {
    if (idx_val < 0 || idx_val >= cell_num()) {
      return RC::INVALID_ARGUMENT;
    }

    const ExprPointerType &expression = expressions_[idx_val];
    spec                              = TupleCellSpec(expression->name());
    return RC::SUCCESS;
  }

  RC find_cell(const TupleCellSpec &spec, Value &cell) const override
  {
    RC result_code = RC::SUCCESS;
    if (child_tuple_ != nullptr) {
      result_code = child_tuple_->find_cell(spec, cell);
      if (OB_SUCC(result_code)) {
        return result_code;
      }
    }

    result_code = RC::NOTFOUND;
    for (const ExprPointerType &expression : expressions_) {
      if (0 == strcmp(spec.alias(), expression->name())) {
        result_code = get_value(expression, cell);
        break;
      }
    }

    return result_code;
  }

private:
  RC get_value(const ExprPointerType &expression, Value &val) const
  {
    RC result_code = RC::SUCCESS;
    if (child_tuple_ != nullptr) {
      result_code = expression->get_value(*child_tuple_, val);
    } else {
      result_code = expression->try_get_value(val);
    }
    return result_code;
  }

private:
  const std::vector<ExprPointerType> &expressions_;
  const Tuple                        *child_tuple_ = nullptr;
};