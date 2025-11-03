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
// Created by WangYunlai on 2022/11/18.
//

#include "sql/operator/physical_operator.h"

std::string physical_operator_type_name(PhysicalOperatorType type)
{
  // Map operator type to string representation
  static const std::string type_names[] = {
    "TABLE_SCAN", "TABLE_SCAN_VEC", "INDEX_SCAN", "NESTED_LOOP_JOIN",
    "EXPLAIN", "PREDICATE", "PREDICATE_VEC", "PROJECT", "PROJECT_VEC",
    "CALC", "STRING_LIST", "DELETE", "INSERT", "SCALAR_GROUP_BY",
    "HASH_GROUP_BY", "GROUP_BY_VEC", "AGGREGATE_VEC", "EXPR_VEC",
    "UPDATE", "ORDER_BY", "VECTOR_INDEX_SCAN"
  };
  
  int index_val = static_cast<int>(type);
  if (index_val >= 0 && index_val < static_cast<int>(sizeof(type_names) / sizeof(type_names[0]))) {
    return type_names[index_val];
  }
  return "UNKNOWN";
}

std::string PhysicalOperator::name() const 
{ 
  return physical_operator_type_name(type()); 
}

std::string PhysicalOperator::param() const 
{ 
  return ""; 
}
