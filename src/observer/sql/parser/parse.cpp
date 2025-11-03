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
// Created by Meiyi
//

#include "sql/parser/parse.h"
#include "sql/expr/expression.h"
#include "common/log/log.h"

RC parse(char *query_str, ParsedSqlNode *parsed_node);

ParsedSqlNode::ParsedSqlNode() : flag(SCF_ERROR) {}

ParsedSqlNode::ParsedSqlNode(SqlCommandFlag cmd_flag) : flag(cmd_flag) {}

void ParsedSqlResult::add_sql_node(std::unique_ptr<ParsedSqlNode> parsed_node)
{
  sql_nodes_.emplace_back(std::move(parsed_node));
}

////////////////////////////////////////////////////////////////////////////////

int sql_parse(const char *query_str, ParsedSqlResult *parse_output);

RC parse(const char *query_str, ParsedSqlResult *parse_output)
{
  sql_parse(query_str, parse_output);
  return RC::SUCCESS;
}
