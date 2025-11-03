/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,

#include "parse_stage.h"
#include "common/conf/ini.h"
#include "common/io/io.h"
#include "common/lang/string.h"
#include "common/log/log.h"
#include "event/session_event_obj.h"
#include "event/sql_event_obj.h"
#include "query_text/parser/parse.h"
#include <string.h>
#include <string>

EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

//
// Created by Longda on 2021/4/13.
//




using namespace common;

RC ParseStage::handle_request(SQLStageEvent *sql_event_obj)
{
  RC parse_result = RC::SUCCESS;

  SqlResult         *sql_result = sql_event_obj->session_event_obj()->sql_result();
  const std::string &query_text        = sql_event_obj->query_text();

  ParsedSqlResult parsed_sql_result;

  parse(query_text.c_str(), &parsed_sql_result);
  if (parsed_sql_result.sql_nodes().empty()) {
    sql_result->set_return_code(RC::SUCCESS);
    sql_result->set_state_string("");
    return RC::INTERNAL;
  }

  if (parsed_sql_result.sql_nodes().size() > 1) {
    LOG_WARN("got multi query_text commands but only 1 will be handled");
  }

  std::unique_ptr<ParsedSqlNode> sql_node = std::move(parsed_sql_result.sql_nodes().front());
  if (sql_node->flag == SCF_ERROR) {
    // set error information to event
    parse_result = RC::SQL_SYNTAX;
    sql_result->set_return_code(parse_result);
    sql_result->set_state_string("Failed to parse query_text");
    return parse_result;
  }

  sql_event_obj->set_sql_node(std::move(sql_node));

  return RC::SUCCESS;
}

RC ParseStage::handle_view_request(SQLStageEvent *sql_event_obj)
{
  // 处理 view
  for (const auto &view_sql : sql_event_obj->sql_views()) {
    ParsedSqlResult parsed_sql_result_view;
    parse(view_sql.c_str(), &parsed_sql_result_view);
    // 不用处理错误，在创建视图时已经处理过了，让我们相信硬盘。
    sql_event_obj->add_view_sql_node(std::move(parsed_sql_result_view.sql_nodes().front()));
  }

  return RC::SUCCESS;
}
