/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "sql/executor/set_variable_executor.h"

RC SetVariableExecutor::execute(SQLStageEvent *event_ptr)
{
    RC result_code = RC::SUCCESS;

    Session         *session = event_ptr->session_event()->session();
    SetVariableStmt *stmt    = (SetVariableStmt *)event_ptr->stmt();

    const char  *var_name  = stmt->var_name();
    const Value &var_value = stmt->var_value();
    if (strcasecmp(var_name, "sql_debug") == 0) {
      bool bool_value = false;
      result_code              = var_value_to_boolean(var_value, bool_value);
      if (result_code == RC::SUCCESS) {
        session->set_sql_debug(bool_value);
        LOG_TRACE("set sql_debug to %d", bool_value);
      }
    } else if (strcasecmp(var_name, "execution_mode") == 0) {
      ExecutionMode  execution_mode = ExecutionMode::UNKNOWN_MODE;
      result_code = get_execution_mode(var_value, execution_mode);
      if (result_code == RC::SUCCESS && execution_mode != ExecutionMode::UNKNOWN_MODE) {
        session->set_execution_mode(execution_mode);
      } else {
        result_code = RC::INVALID_ARGUMENT;
      }
    } else if (strcasecmp(var_name, "NAMES") == 0) {
      // nop
    } else {
      result_code = RC::VARIABLE_NOT_EXISTS;
    }

    return result_code;
}

RC SetVariableExecutor::var_value_to_boolean(const Value &var_value, bool &bool_value) const
{
    RC result_code = RC::SUCCESS;

    if (var_value.attr_type() == AttrType::BOOLEANS) {
      bool_value = var_value.get_boolean();
    } else if (var_value.attr_type() == AttrType::INTS) {
      bool_value = var_value.get_int() != 0;
    } else if (var_value.attr_type() == AttrType::FLOATS) {
      bool_value = var_value.get_float() != 0.0;
    } else if (var_value.attr_type() == AttrType::CHARS) {

      std::string true_strings[] = {"true", "on", "yes", "t", "1"};

      std::string false_strings[] = {"false", "off", "no", "f", "0"};

      for (size_t i = 0; i < sizeof(true_strings) / sizeof(true_strings[0]); i++) {
        if (strcasecmp(var_value.get_string().c_str(), true_strings[i].c_str()) == 0) {
          bool_value = true;
          return result_code;
        }
      }

      for (size_t i = 0; i < sizeof(false_strings) / sizeof(false_strings[0]); i++) {
        if (strcasecmp(var_value.get_string().c_str(), false_strings[i].c_str()) == 0) {
          bool_value = false;
          return result_code;
        }
      }
      result_code = RC::VARIABLE_NOT_VALID;
    }

    return result_code;
}

RC SetVariableExecutor::get_execution_mode(const Value &var_value, ExecutionMode &execution_mode) const
{
    RC result_code = RC::SUCCESS;
  
    if (var_value.attr_type() == AttrType::CHARS) {
      if (strcasecmp(var_value.get_string().c_str(), "TUPLE_ITERATOR") == 0) {
        execution_mode = ExecutionMode::TUPLE_ITERATOR;
      } else if (strcasecmp(var_value.get_string().c_str(), "CHUNK_ITERATOR") == 0) {
        execution_mode = ExecutionMode::CHUNK_ITERATOR;
      } else {
        execution_mode = ExecutionMode::UNKNOWN_MODE;
        result_code = RC::VARIABLE_NOT_VALID;
      }
    } else  {
      execution_mode = ExecutionMode::UNKNOWN_MODE;
      result_code = RC::VARIABLE_NOT_VALID;
    }

    return result_code;
}