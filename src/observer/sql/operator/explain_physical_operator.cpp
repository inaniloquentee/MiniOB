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
// Created by WangYunlai on 2022/12/27.
//

#include "sql/operator/explain_physical_operator.h"
#include <sstream>
#include "common/log/log.h"

using namespace std;

RC ExplainPhysicalOperator::open(Trx *)
{
  ASSERT(children_.size() == 1, "explain must has 1 child_operator");
  return RC::SUCCESS;
}

RC ExplainPhysicalOperator::close() { 
  return RC::SUCCESS; 
}

void ExplainPhysicalOperator::construct_execution_plan()
{
  stringstream output;
  output << "OPERATOR(NAME)\n";

  int               depth = 0;
  std::vector<bool> termination_flags;
  termination_flags.push_back(true);
  const auto child_count = static_cast<int>(children_.size());
  for (int pos = 0; pos < child_count - 1; pos++) {
    build_plan_string(output, children_[pos].get(), depth, false /*is_last*/, termination_flags);
  }
  if (child_count > 0) {
    build_plan_string(output, children_[child_count - 1].get(), depth, true /*is_last*/, termination_flags);
  }

  plan_description_ = output.str();
}

RC ExplainPhysicalOperator::next()
{
  if (!plan_description_.empty()) {
    return RC::RECORD_EOF;
  }
  construct_execution_plan();

  vector<Value> value_list;
  Value         plan_value(plan_description_.c_str());
  value_list.emplace_back(plan_value);
  result_tuple_.set_cells(value_list);
  return RC::SUCCESS;
}

RC ExplainPhysicalOperator::next(Chunk &chunk)
{
  if (!plan_description_.empty()) {
    return RC::RECORD_EOF;
  }
  construct_execution_plan();

  Value plan_value(plan_description_.c_str());
  auto col = make_unique<Column>();
  col->init(plan_value);
  chunk.add_column(std::move(col), 0);
  return RC::SUCCESS;
}

Tuple *ExplainPhysicalOperator::current_tuple() { 
  return &result_tuple_; 
}

// Recursively builds string representation of operator tree
// @param output_stream - stream to write output
// @param op - operator to print
// @param depth_level - current depth in tree
// @param is_last - whether this is the last sibling
// @param level_ends - tracks which levels have ended for formatting
void ExplainPhysicalOperator::build_plan_string(
    std::ostream &output_stream, PhysicalOperator *op, int depth_level, bool is_last, std::vector<bool> &level_ends)
{
  for (int position = 0; position < depth_level - 1; position++) {
    if (level_ends[position]) {
      output_stream << "  ";
    } else {
      output_stream << "│ ";
    }
  }
  if (depth_level > 0) {
    if (is_last) {
      output_stream << "└─";
      level_ends[depth_level - 1] = true;
    } else {
      output_stream << "├─";
    }
  }

  output_stream << op->name();
  std::string param_str = op->param();
  if (!param_str.empty()) {
    output_stream << "(" << param_str << ")";
  }
  output_stream << '\n';

  if (static_cast<int>(level_ends.size()) < depth_level + 2) {
    level_ends.resize(depth_level + 2);
  }
  level_ends[depth_level + 1] = false;

  vector<std::unique_ptr<PhysicalOperator>> &child_ops = op->children();
  const auto                                 count     = static_cast<int>(child_ops.size());
  for (auto index_val = 0; index_val < count - 1; index_val++) {
    build_plan_string(output_stream, child_ops[index_val].get(), depth_level + 1, false /*is_last*/, level_ends);
  }
  if (count > 0) {
    build_plan_string(output_stream, child_ops[count - 1].get(), depth_level + 1, true /*is_last*/, level_ends);
  }
}
