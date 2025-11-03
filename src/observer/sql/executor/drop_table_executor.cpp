#include "drop_table_executor.h"

#include <event/session_event.h>
#include <event/event_ptr.h>
#include <session/session.h>
#include <sql/stmt/drop_table_stmt.h>
#include <storage/db/db.h>

RC DropTableExecutor::execute(SQLStageEvent *event_ptr) {
    Db* db =  event_ptr->sess_event()->session()->get_current_db();
    Stmt* t = event_ptr->stmt();
    // DropTableStmt* stmt = (DropTableStmt *)t;
    DropTableStmt* stmt = dynamic_cast<DropTableStmt*>(t);
    ASSERT(stmt != nullptr, "DropTableStmt is nullptr");
    db->drop_table(stmt->relation_name().c_str());
    return RC::SUCCESS;
}
