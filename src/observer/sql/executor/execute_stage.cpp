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

#include <sstream>
#include <string>

#include "sql/executor/execute_stage.h"

#include "common/log/log.h"
#include "event/session_event.h"
#include "event/sql_event.h"
#include "sql/executor/command_executor.h"
#include "sql/operator/calc_physical_operator.h"
#include "sql/stmt/select_stmt.h"
#include "sql/stmt/stmt.h"
#include "storage/default/default_handler.h"

using namespace std;
using namespace common;

RC ExecuteStage::handle_request(SQLStageEvent *event_ptr)
{
  RC result_code = RC::SUCCESS;

  const unique_ptr<PhysicalOperator> &phys_op = event_ptr->physical_operator();
  if (phys_op != nullptr) {
    return handle_request_with_physical_operator(event_ptr);
  }

  SessionEvent *sess_event = event_ptr->session_event();

  Stmt *statement_ptr = event_ptr->stmt();
  if (statement_ptr != nullptr) {
    CommandExecutor cmd_executor;
    result_code = cmd_executor.execute(event_ptr);
    sess_event->sql_result()->set_return_code(result_code);
  } else {
    return RC::INTERNAL;
  }
  return result_code;
}

RC ExecuteStage::handle_request_with_physical_operator(SQLStageEvent *event_ptr)
{
  RC result_code = RC::SUCCESS;

  unique_ptr<PhysicalOperator> &phys_op = event_ptr->physical_operator();
  ASSERT(phys_op != nullptr, "physical phys_op should not be null");

  SqlResult *result_ptr = event_ptr->session_event()->sql_result();
  result_ptr->set_operator(std::move(phys_op));
  return result_code;
}
