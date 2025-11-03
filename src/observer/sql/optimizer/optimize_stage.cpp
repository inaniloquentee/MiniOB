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
// Created by Longda on 2021/4/13.
//

#include "optimize_stage.h"
#include "sql/statement_obj/statement_obj.h"
#include "sql/statement_obj/create_view_stmt.h"
#include "sql/statement_obj/create_table_stmt.h"
#include "sql/operator/logical_operator.h"
#include "event/sql_event.h"
#include "event/session_event.h"
#include "common/log/log.h"
#include "common/lang/string.h"
#include "common/io/io.h"
#include "common/conf/ini.h"
#include "storage/db/db.h"
#include <string>
#include <string.h>




using namespace std;
using namespace common;

RC OptimizeStage::handle_request(SQLStageEvent *sql_event)
{
  unique_ptr<LogicalOperator> logical_operator;

  RC result_status = create_logical_plan(sql_event, logical_operator);
  if (result_status != RC::SUCCESS) {
    if (result_status != RC::UNIMPLEMENTED) {
      LOG_WARN("failed to create logical execution_plan. result_status=%s", strrc(result_status));
    }
    return result_status;
  }

  ASSERT(logical_operator, "logical operator is null");

  result_status = optimize(logical_operator);
  if (result_status != RC::SUCCESS) {
    LOG_WARN("failed to optimize plan. result_status=%s", strrc(result_status));
    return result_status;
  }

  unique_ptr<PhysicalOperator> physical_operator;
  result_status = generate_physical_plan(logical_operator, physical_operator, sql_event->session_event()->session());
  if (result_status != RC::SUCCESS) {
    LOG_WARN("failed to generate physical plan. result_status=%s", strrc(result_status));
    return result_status;
  }

  sql_event->set_operator(std::move(physical_operator));

  // create table set physical operator_node
  Stmt *statement_obj = sql_event->statement_obj();
  if (statement_obj->type() == StmtType::CREATE_TABLE) {
    auto *create_table_stmt = static_cast<CreateTableStmt *>(statement_obj);
    if (create_table_stmt->select_stmt() != nullptr) {
      create_table_stmt->set_physical_operator(std::move(sql_event->physical_operator()));
    }
  } else if (statement_obj->type() == StmtType::CREATE_VIEW) {
    // create view set physical operator_node
    auto *create_view_stmt = static_cast<CreateViewStmt *>(statement_obj);
    if (create_view_stmt->select_stmt() != nullptr) {
      create_view_stmt->set_physical_operator(std::move(sql_event->physical_operator()));
    }
  }

  handle_view_request(sql_event);

  return result_status;
}


RC OptimizeStage::handle_view_request(SQLStageEvent *sql_event)
{
  // 创建 view 的描述的逻辑计划。
  RC result_status = RC::SUCCESS;
  
  for (size_t loop_var = 0; loop_var < sql_event->stmt_views().size(); ++loop_var) {
    unique_ptr<LogicalOperator> logical_operator;
    result_status = create_logical_plan_view(sql_event, logical_operator, loop_var);
    if (result_status != RC::SUCCESS) {
      if (result_status != RC::UNIMPLEMENTED) {
        LOG_WARN("failed to create logical plan. result_status=%s", strrc(result_status));
      }
      return result_status;
    }

    ASSERT(logical_operator, "logical operator is null");

    result_status = optimize(logical_operator);
    if (result_status != RC::SUCCESS) {
      LOG_WARN("failed to optimize plan. result_status=%s", strrc(result_status));
      return result_status;
    }

    unique_ptr<PhysicalOperator> physical_operator;

    result_status = generate_physical_plan(logical_operator, physical_operator, sql_event->session_event()->session());
    if (result_status != RC::SUCCESS) {
      LOG_WARN("failed to generate physical plan. result_status=%s", strrc(result_status));
      return result_status;
    }
    auto *view = sql_event->session_event()->session()->get_current_db()->find_view(sql_event->views_name()[loop_var].c_str());
    view->set_operator(std::move(physical_operator)); // 🤓
  }

  return result_status;
}

RC OptimizeStage::optimize(unique_ptr<LogicalOperator> &operator_node)
{
  RC result_status = RC::SUCCESS;
  result_status    = rewrite(operator_node);
  if (result_status != RC::SUCCESS) {
    LOG_ERROR("failed to rewrite logical plan. result_status=%s", strrc(result_status));
    return result_status;
  }
  return result_status;
}

RC OptimizeStage::generate_physical_plan(
    unique_ptr<LogicalOperator> &logical_operator, unique_ptr<PhysicalOperator> &physical_operator, Session *session)
{
  RC result_status = RC::SUCCESS;
  if (session->get_execution_mode() == ExecutionMode::CHUNK_ITERATOR && LogicalOperator::can_generate_vectorized_operator(logical_operator->type())) {
    LOG_INFO("use chunk iterator");
    session->set_used_chunk_mode(true);
    result_status    = physical_execution_plan_gen_.create_vec(*logical_operator, physical_operator);
  } else {
    LOG_INFO("use tuple iterator");
    session->set_used_chunk_mode(false);
    result_status = physical_execution_plan_gen_.create(*logical_operator, physical_operator);
  }
  if (result_status != RC::SUCCESS) {
    LOG_WARN("failed to create physical operator. result_status=%s", strrc(result_status));
  }
  return result_status;
}

RC OptimizeStage::rewrite(unique_ptr<LogicalOperator> &logical_operator)
{
  RC result_status = RC::SUCCESS;

  bool change_made = false;
  do {
    change_made = false;
    result_status          = plan_rewriter_.rewrite(logical_operator, change_made);
    if (result_status != RC::SUCCESS) {
      LOG_WARN("failed to do expression rewrite on logical plan. result_status=%s", strrc(result_status));
      return result_status;
    }
  } while (change_made);

  return result_status;
}

RC OptimizeStage::create_logical_plan(SQLStageEvent *sql_event, unique_ptr<LogicalOperator> &logical_operator)
{
  Stmt *statement_obj = sql_event->statement_obj();
  if (nullptr == statement_obj) {
    return RC::UNIMPLEMENTED;
  }

  return logical_execution_plan_gen_.create(statement_obj, logical_operator);
}

RC OptimizeStage::create_logical_plan_view(SQLStageEvent *sql_event, unique_ptr<LogicalOperator> &logical_operator, size_t stmt_idx)
{
  Stmt *statement_obj = sql_event->stmt_views()[stmt_idx];
  if (nullptr == statement_obj) {
    return RC::UNIMPLEMENTED;
  }

  return logical_execution_plan_gen_.create(statement_obj, logical_operator);
}