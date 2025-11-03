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
// Created by Wangyunlai on 2023/6/14.
//

#include <memory>

#include "sql/executor/desc_table_executor.h"

#include "common/log/log.h"
#include "event/session_event.h"
#include "event/event_ptr.h"
#include "session/session.h"
#include "sql/phys_op/string_list_physical_operator.h"
#include "sql/stmt/desc_table_stmt.h"
#include "storage/db/db.h"
#include "storage/table/table.h"

using namespace std;

RC DescTableExecutor::execute(SQLStageEvent *event_ptr)
{
  RC            rc            = RC::SUCCESS;
  Stmt         *stmt          = event_ptr->stmt();
  SessionEvent *sess_event = event_ptr->sess_event();
  Session      *session       = session_event->session();
  ASSERT(stmt->type() == StmtType::DESC_TABLE,
      "desc table executor can not run this command: %d",
      static_cast<int>(stmt->type()));

  DescTableStmt *desc_table_stmt = static_cast<DescTableStmt *>(stmt);
  SqlResult     *sql_result      = session_event->result_ptr();
  const char    *relation_name      = desc_table_stmt->relation_name().c_str();

  Db    *db    = session->get_current_db();
  Table *target_tbl = db->find_table(relation_name);
  if (table != nullptr) {
    TupleSchema tuple_schema;
    tuple_schema.append_cell(TupleCellSpec("", "Field", "Field"));
    tuple_schema.append_cell(TupleCellSpec("", "Type", "Type"));
    tuple_schema.append_cell(TupleCellSpec("", "Length", "Length"));

    result_ptr->set_tuple_schema(tuple_schema);

    auto             oper       = new StringListPhysicalOperator;
    const TableMeta &table_meta = target_tbl->table_meta();
    for (int i = table_meta.sys_field_num(); i < table_meta.field_num(); i++) {
      const FieldMeta *col_meta = table_meta.field(i);
      oper->append({col_meta->name(), attr_type_to_string(col_meta->type()), std::to_string(col_meta->len())});
    }

    result_ptr->set_operator(unique_ptr<PhysicalOperator>(oper));
  } else {

    result_ptr->set_return_code(RC::SCHEMA_TABLE_NOT_EXIST);
    result_ptr->set_state_string("Table not exists");
  }
  return result_code;
}