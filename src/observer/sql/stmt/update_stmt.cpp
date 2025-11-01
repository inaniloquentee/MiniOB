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
// Created by Wangyunlai on 2022/5/22.
//

#include "sql/stmt/update_stmt.h"


#include "sql/parser/expression_binder.h"
#include "storage/db/db.h"
#include "storage/table/table.h"
#include "storage/table/table_meta.h"
#include "sql/stmt/select_stmt.h"

UpdateStmt::UpdateStmt(
    Table *tbl, std::vector<FieldMeta> field_attrs, std::vector<std::unique_ptr<Expression>> expr_list, FilterStmt *filter_s)
    : table_(tbl), field_metas_(std::move(field_attrs)), exprs_(std::move(expr_list)), filter_stmt_(filter_s)
{}

RC UpdateStmt::create(Db *database, UpdateSqlNode &update_node, Stmt *&output_stmt)
{
  // 检查表名是否存在
  Table *target_tbl = database->find_table(update_node.relation_name.c_str());
  if (target_tbl == nullptr) {
    LOG_WARN("table %s doesn't exit", update_node.relation_name.c_str());
    return RC::SCHEMA_TABLE_NOT_EXIST;
  }

  // 带聚合等的 View 不可插入
  if (target_tbl->is_view()) {
    auto *view = static_cast<View *>(target_tbl);
    if (!view->is_updatable()) {
      LOG_WARN("the target table(view) of the INSERT is not updatable");
      return RC::INVALID_ARGUMENT;
    }
  }

  TableMeta     tbl_meta = target_tbl->table_meta();
  BinderContext bind_ctx;
  bind_ctx.add_table(target_tbl);
  ExpressionBinder               expr_binder(bind_ctx);
  vector<unique_ptr<Expression>> bound_expr_list;
  std::vector<FieldMeta>         field_meta_list;
  for (const auto &[col_name, expr_ptr] : update_node.update_infos) {

    // 检查要更新的字段是否存在
    auto field_info = tbl_meta.field(col_name.c_str());
    if (field_info == nullptr) {
      LOG_WARN("field %s not found in table %s", col_name.c_str(), target_tbl->name());
      return RC::SCHEMA_FIELD_NOT_EXIST;
    }

    // 子查询（update-select）。创建 stmt。
    if (expr_ptr->type() == ExprType::SUB_QUERY) {
      SubqueryExpr *sub_expr = static_cast<SubqueryExpr *>(expr_ptr);
      Stmt         *sub_stmt = nullptr;
      RC            ret_code = SelectStmt::create(database, sub_expr->sub_query_sn()->selection, sub_stmt);
      if (ret_code != RC::SUCCESS) {
        LOG_WARN("update: cannot construct subquery stmt");
        return ret_code;
      }
      // 检查子查询的合法性：子查询的查询的属性只能有一个
      RC check_rc = check_sub_select_legal(database, sub_expr->sub_query_sn());
      if (check_rc != RC::SUCCESS) {
        return check_rc;
      }
      sub_expr->set_stmt(unique_ptr<SelectStmt>(static_cast<SelectStmt *>(sub_stmt)));
    }

    field_meta_list.push_back(*field_info);
    std::unique_ptr<Expression> expr_unique(expr_ptr);
    RC                          bind_rc = expr_binder.bind_expression(expr_unique, bound_expr_list);
    if (OB_FAIL(bind_rc)) {
      LOG_INFO("bind expression failed. rc=%s", strrc(bind_rc));
      return bind_rc;
    }
  }
  std::unordered_map<std::string, Table *> tbl_map       = {{update_node.relation_name, target_tbl}};
  FilterStmt                              *where_filter  = nullptr;
  RC result = FilterStmt::create(database, target_tbl, &tbl_map, update_node.conditions, where_filter);
  if (result != RC::SUCCESS) {
    LOG_ERROR("cannot construct filter stmt");
    return result;
  }
  output_stmt = new UpdateStmt(target_tbl, std::move(field_meta_list), std::move(bound_expr_list), where_filter);
  return RC::SUCCESS;
}
