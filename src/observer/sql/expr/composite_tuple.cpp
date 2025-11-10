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

#include "sql/expr/composite_tuple.h"
#include "common/log/log.h"

using namespace std;

int CompositeTuple::cell_num() const
{
  int num = 0;
  for (const auto &tuple : tuples_) {
    num += tuple->cell_num();
  }
  return num;
}

RC CompositeTuple::cell_at(int idx_val, Value &cell) const
{
  int remaining_idx = idx_val;
  for (const auto &tuple : tuples_) {
    if (remaining_idx < tuple->cell_num()) {
      return tuple->cell_at(remaining_idx, cell);
    } else {
      remaining_idx -= tuple->cell_num();
    }
  }
  return RC::NOTFOUND;
}

RC CompositeTuple::spec_at(int idx_val, TupleCellSpec &spec) const
{
  int remaining_idx = idx_val;
  for (const auto &tuple : tuples_) {
    if (remaining_idx < tuple->cell_num()) {
      return tuple->spec_at(remaining_idx, spec);
    } else {
      remaining_idx -= tuple->cell_num();
    }
  }
  return RC::NOTFOUND;
}

RC CompositeTuple::find_cell(const TupleCellSpec &spec, Value &cell) const
{
  RC result_code = RC::NOTFOUND;
  for (const auto &tuple : tuples_) {
    result_code = tuple->find_cell(spec, cell);
    if (OB_SUCC(result_code)) {
      break;
    }
  }
  return result_code;
}

void CompositeTuple::add_tuple(unique_ptr<Tuple> tuple) { tuples_.push_back(std::move(tuple)); }

Tuple &CompositeTuple::tuple_at(size_t idx_val) 
{ 
  ASSERT(idx_val < tuples_.size(), "index=%zu, tuples_size=%zu", idx_val, tuples_.size());
  return *tuples_[idx_val]; 
}