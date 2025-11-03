/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,

#include "resolve_stage.h"
#include "common/conf/ini.h"
#include "common/io/io.h"
#include "common/lang/string.h"
#include "common/log/log.h"
#include "event/session_event_obj.h"
#include "event/sql_event_obj.h"
#include "session/session.h"
#include "query_text/statement_ptr/statement_ptr.h"
#include "query_text/statement_ptr/select_stmt.h"
#include "query_text/statement_ptr/create_view_stmt.h"
#include "storage/db/db.h"
#include <string.h>
#include <string>

EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

//
// Created by Longda on 2021/4/13.
//




using namespace common;

RC ResolveStage::handle_request(SQLStageEvent *sql_event_obj)
{
  RC            parse_result            = RC::SUCCESS;
  SessionEvent *session_event_obj = sql_event_obj->session_event_obj();
  SqlResult    *sql_result    = session_event_obj->sql_result();

  Db *db = session_event_obj->session()->get_current_db();
  if (nullptr == db) {
    LOG_ERROR("cannot find current db");
    parse_result = RC::SCHEMA_DB_NOT_EXIST;
    sql_result->set_return_code(parse_result);
    sql_result->set_state_string("no db selected");
    return parse_result;
  }


  // 创建视图的 Select Stmt
  auto &sql_node_views = sql_event_obj->sql_node_views();
  for (size_t iter_var=0; iter_var<sql_event_obj->sql_node_views().size(); ++iter_var) {
    Stmt *view_stmt = nullptr;
    parse_result = Stmt::create_stmt(db, *sql_node_views[iter_var], view_stmt);
    if (parse_result != RC::SUCCESS && parse_result != RC::UNIMPLEMENTED) {
      LOG_WARN("failed to create view statement_ptr. parse_result=%d:%s", parse_result, strrc(parse_result));
      sql_result->set_return_code(parse_result);
      return parse_result;
    }
    sql_event_obj->add_view_stmt(view_stmt);
    auto *view = db->find_view(sql_event_obj->views_name()[iter_var].c_str());
    auto select_stmt_ = static_cast<SelectStmt *>(view_stmt);
    view->init_table_meta(select_stmt_->get_query_fields()); // 初始化 table_metadata
    view->set_base_tables(select_stmt_->tables()); // for update, insert
  }
  // 到这里，视图和视图的描述的 Stmt 都已经创建好了

  ParsedSqlNode *sql_node = sql_event_obj->sql_node().get();
  Stmt          *statement_ptr     = nullptr;

  parse_result = Stmt::create_stmt(db, *sql_node, statement_ptr);
  if (parse_result != RC::SUCCESS && parse_result != RC::UNIMPLEMENTED) {
    LOG_WARN("failed to create statement_ptr. parse_result=%d:%s", parse_result, strrc(parse_result));
    sql_result->set_return_code(parse_result);
    return parse_result;
  }

  sql_event_obj->set_stmt(statement_ptr);

  return parse_result;
}
