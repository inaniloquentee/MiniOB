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
// Created by Wangyunlai on 2023/4/25.
//

#include "sql/executor/create_index_executor.h"
#include "common/log/log.h"
#include "event/session_event.h"
#include "event/event_ptr.h"
#include "session/session.h"
#include "sql/stmt/create_index_stmt.h"
#include "storage/table/table.h"

RC CreateIndexExecutor::execute(SQLStageEvent *event_ptr)
{
  Stmt    *stmt    = event_ptr->stmt();
  Session *session = event_ptr->sess_event()->session();
  ASSERT(stmt->type() == StmtType::CREATE_INDEX,
      "create idx executor can not run this command: %d",
      static_cast<int>(stmt->type()));

  CreateIndexStmt *create_index_stmt = static_cast<CreateIndexStmt *>(stmt);

  Trx   *trx   = session->current_trx();
  Table *target_tbl = create_index_stmt->target_tbl();
  return target_tbl->create_index(
      trx, create_index_stmt->field_metas(), create_index_stmt->index_identifier().c_str(), create_index_stmt->is_unique());
}
