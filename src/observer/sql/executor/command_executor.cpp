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

#include "sql/executor/command_executor.h"

#include "drop_table_executor.h"
#include "common/log/log.h"
#include "event/event_ptr.h"
#include "sql/executor/create_index_executor.h"
#include "sql/executor/create_table_executor.h"
#include "sql/executor/create_view_executor.h"
#include "sql/executor/desc_table_executor.h"
#include "sql/executor/help_executor.h"
#include "sql/executor/load_data_executor.h"
#include "sql/executor/set_variable_executor.h"
#include "sql/executor/show_tables_executor.h"
#include "sql/executor/trx_begin_executor.h"
#include "sql/executor/trx_end_executor.h"
#include "sql/executor/create_vector_index_executor.h"
#include "sql/stmt/stmt.h"

/**
 * 执行阶段, 执行sql语句
 */
RC CommandExecutor::execute(SQLStageEvent *event_ptr)
{
  Stmt *statement_ptr = event_ptr->stmt();

  RC result_code = RC::SUCCESS;
  switch (statement_ptr->type()) {
    case StmtType::CREATE_INDEX: {
      CreateIndexExecutor exec_handler;
      result_code = exec_handler.execute(event_ptr);
    } break;

    case StmtType::CREATE_TABLE: {
      CreateTableExecutor exec_handler;
      result_code = exec_handler.execute(event_ptr);
    } break;

    case StmtType::DESC_TABLE: {
      DescTableExecutor exec_handler;
      result_code = exec_handler.execute(event_ptr);
    } break;

    case StmtType::HELP: {
      HelpExecutor exec_handler;
      result_code = exec_handler.execute(event_ptr);
    } break;

    case StmtType::SHOW_TABLES: {
      ShowTablesExecutor exec_handler;
      result_code = exec_handler.execute(event_ptr);
    } break;

    case StmtType::BEGIN: {
      TrxBeginExecutor exec_handler;
      result_code = exec_handler.execute(event_ptr);
    } break;

    case StmtType::COMMIT:
    case StmtType::ROLLBACK: {
      TrxEndExecutor exec_handler;
      result_code = exec_handler.execute(event_ptr);
    } break;

    case StmtType::SET_VARIABLE: {
      SetVariableExecutor exec_handler;
      result_code = exec_handler.execute(event_ptr);
    } break;

    case StmtType::LOAD_DATA: {
      LoadDataExecutor exec_handler;
      result_code = exec_handler.execute(event_ptr);
    } break;

    case StmtType::EXIT: {
      result_code = RC::SUCCESS;
    } break;

    case StmtType::DROP_TABLE: {
      DropTableExecutor exec_handler;
      exec_handler.execute(event_ptr);
    } break;

    case StmtType::CREATE_VIEW: {
      CreateViewExecutor exec_handler;
      result_code = exec_handler.execute(event_ptr);
    } break;

    case StmtType::CREATE_VECTOR_INDEX: {
      CreateVectorIndexExecutor exec_handler;
      exec_handler.execute(event_ptr);
    } break;

    default: {
      LOG_ERROR("unknown command: %d", static_cast<int>(statement_ptr->type()));
      result_code = RC::UNIMPLEMENTED;
    } break;
  }

  if (OB_SUCC(result_code) && stmt_type_ddl(statement_ptr->type())) {
    // 每次做完DDL之后，做一次sync，保证元数据与日志保持一致
    result_code = event_ptr->sess_event()->session()->get_current_db()->sync();
    LOG_INFO("sync db after ddl. rc=%d", result_code);
  }

  return result_code;
}
