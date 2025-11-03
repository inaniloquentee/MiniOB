#include "create_vector_index_executor.h"
#include "common/log/log.h"
#include "event/session_event.h"
#include "event/event_ptr.h"
#include "session/session.h"
#include "sql/stmt/create_index_stmt.h"
#include "storage/table/table.h"

#include <sql/stmt/create_vector_index_stmt.h>

RC CreateVectorIndexExecutor::execute(SQLStageEvent *event_ptr)
{
  Stmt    *stmt    = event_ptr->stmt();
  Session *session = event_ptr->sess_event()->session();
  ASSERT(stmt->type() == StmtType::CREATE_VECTOR_INDEX,
      "create vector idx executor can not run this command: %d",
      static_cast<int>(stmt->type()));

  auto create_index_stmt = static_cast<CreateVectorIndexStmt *>(stmt);

  Trx   *trx   = session->current_trx();
  Table *target_tbl = create_index_stmt->target_tbl();
  return target_tbl->create_vector_index(trx,
      create_index_stmt->col_meta(),
      create_index_stmt->index_identifier().c_str(),
      create_index_stmt->distance_type(),
      create_index_stmt->lists(),
      create_index_stmt->probes());
}
