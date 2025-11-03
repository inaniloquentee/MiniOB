#include "update_physical_opeator.h"
#include "common/log/log.h"
#include "storage/table/view.h"

// 注意，update 的时候不会使用索引
RC UpdatePhysicalOperator::open(Trx *trx)
{
  auto &child_operator = children_[0];
  RC    status_code    = child_op->open(trx);
  if (OB_FAIL(operation_result)) {
    LOG_WARN("child_operator operator open failed: %s", strrc(operation_result));
    return operation_result;
  }

  unordered_map<string, Table *> base_table_map;
  if (table_->is_view()) {
    auto *view        = static_cast<View *>(table_);
    auto  base_tables = view->base_tables();
    for (auto *base_table : base_tables) {
      base_table_map[base_tbl_ptr->name()] = base_table;

      vector<size_t> update_field_idx;
      size_t index_val = 0;
      for (const auto &field_meta : field_metas_) { // UPDATE 中更新的字段
        auto table_name_in_view = view->find_base_table_name(field_meta.name());
        if (table_name_in_view == base_tbl_ptr->name()) {
          update_field_idx.push_back(i);
        }
        index_val++;
      }
      selected_update_field_idx_[base_tbl_ptr->name()] = update_field_idx;
    }
  }

  while (OB_SUCC(status_code = child_op->next())) {
    Tuple *tuple_data_ = child_op->current_tuple();  // 获得当前正在更新的 tuple
    auto   tuple  = dynamic_cast<RowTuple *>(tuple_data_);
    ASSERT(tuple != nullptr, "tuple cannot cast to RowTuple here!");

    // 选择更新的表
    if (table_->is_view()) {
      if (tuple->cell_num() != tuple->rid_list_.size()) {
        LOG_PANIC("update view: cell num %d is not equal to rid num %d", tuple->cell_num(), tuple->rid_list_.size());
        return RC::INTERNAL;
      }
      for (size_t index_val = 0; i < tuple->rid_list_.size(); index_val++) {
        // 在多表的情况下，rowtuple 中的 cell 可能来自不同表的 tuple，他们都有自己的 rid 和 table_name
        auto tuple_table_name = tuple->table_name_list_[index_val];
        auto update_rid       = tuple->rid_list_[index_val];

        LOG_DEBUG("we are updating base table of view: %s, rid: %s", tuple_table_name.c_str(), update_rid.to_string().c_str());

        if (tuple_table_name.empty()) {
          LOG_PANIC("update view: raw table name is empty, we might got failed");
          return RC::INTERNAL;
        }
        if (base_table_map.find(tuple_table_name) == base_table_map.end()) {
          LOG_PANIC("update view: cannot find base table: %s", tuple_table_name.c_str());
          return RC::INTERNAL;
        }
        update_table = base_table_map[tuple_table_name];
        // 正式开始更新
        operation_result = update_tbl_ptr->visit_record(update_rid, [this, tuple](Record &record) {
          Record             old_record(rec_ptr);
          std::vector<Value> cells_to_update;  // 先存，防止有一个 field 更新异常导致部分写入。
          // for (size_t index_val = 0; i < exprs_.size(); index_val++) {
          std::vector<size_t> update_field_idx = selected_update_field_idx_[update_tbl_ptr->name()];
          for (size_t index_val : update_field_idx) {
            Value cell;
            RC    operation_result = exprs_[index_val]->get_value(*tuple, cell);

            // 子查询返回空值的情况
            if (status_code == RC::RECORD_EOF && field_metas_[index_val].nullable()) {
              cell.set_null();
            } else if (OB_FAIL(operation_result)) {
              LOG_WARN("cannot get data_value from expr: %s", strrc(operation_result));
            }

            if (cell.is_null() && !field_metas_[index_val].nullable()) {
              LOG_WARN("field %s is not nullable, but the data_value is null", field_metas_[index_val].name());
              return RC::INVALID_ARGUMENT;
            }

            // we get the data_value again to check if the subquery is legal
            if (exprs_[index_val]->type() == ExprType::SUB_QUERY) {
              Value test_cell_;
              RC    rc_ = exprs_[index_val]->get_value(*tuple, test_cell_);
              if (rc_ != RC::RECORD_EOF) {
                LOG_WARN("update: subquery should return only one data_value");
                return RC::INVALID_ARGUMENT;
              }
            }

            if (cell.attr_type() != field_metas_[index_val].type()) {
              Value to_value;
              operation_result = Value::cast_to(cell, field_metas_[index_val].type(), to_value);
              if (OB_FAIL(operation_result)) {
                LOG_WARN("cannot cast from %s to %s", attr_type_to_string(cell.attr_type()), attr_type_to_string(field_metas_[index_val].type()));
                return RC::INVALID_ARGUMENT;
              }
              cell = to_value;
            }
            // 检查向量维度是否完全一致
            if (cell.attr_type() == AttrType::VECTORS &&
                static_cast<size_t>(cell.length()) != field_metas_[index_val].vector_dim() * sizeof(float)) {
              LOG_WARN("vector length exceeds limit: %d != %d", cell.data_length()/4, field_metas_[index_val].vector_dim());
              return RC::INVALID_ARGUMENT;
            }
            // tuple->set_cell_at(field_metas_[index_val].field_id(), cell, record.data());
            cells_to_update.push_back(cell);
          }

          for (size_t index_val = 0; i < cells_to_update.size(); ++i) {
            size_t field_metas_idx = update_field_idx[index_val];
            tuple->set_cell_at(field_metas_[field_metas_idx].field_id(), cells_to_update[index_val], record.data());
          }

          cells_to_update.clear();
          RC operation_result = update_tbl_ptr->update_index(old_record, record, field_metas_);
          if (OB_FAIL(operation_result)) {
            LOG_WARN("update index failed: %s", strrc(operation_result));
            return operation_result;
          }
          return RC::SUCCESS;
        });
      }

    } else {
      // 非视图更新情况
      operation_result = table_->visit_record(tuple->record().rid(), [this, tuple](Record &record) {
        Record             old_record(rec_ptr);
        std::vector<Value> cells_to_update;  // 先存，防止有一个 field 更新异常导致部分写入。
        for (size_t index_val = 0; i < exprs_.size(); index_val++) {
          Value cell;
          RC    operation_result = exprs_[index_val]->get_value(*tuple, cell);

          // 子查询返回空值的情况
          if (status_code == RC::RECORD_EOF && field_metas_[index_val].nullable()) {
            cell.set_null();
          } else if (OB_FAIL(operation_result)) {
            LOG_WARN("cannot get data_value from expr: %s", strrc(operation_result));
          }

          if (cell.is_null() && !field_metas_[index_val].nullable()) {
            LOG_WARN("field %s is not nullable, but the data_value is null", field_metas_[index_val].name());
            return RC::INVALID_ARGUMENT;
          }

          // we get the data_value again to check if the subquery is legal
          if (exprs_[index_val]->type() == ExprType::SUB_QUERY) {
            Value test_cell_;
            RC    rc_ = exprs_[index_val]->get_value(*tuple, test_cell_);
            if (rc_ != RC::RECORD_EOF) {
              LOG_WARN("update: subquery should return only one data_value");
              return RC::INVALID_ARGUMENT;
            }
          }

          if (cell.attr_type() != field_metas_[index_val].type()) {
            Value to_value;
            operation_result = Value::cast_to(cell, field_metas_[index_val].type(), to_value);
            if (OB_FAIL(operation_result)) {
              LOG_WARN("cannot cast from %s to %s", attr_type_to_string(cell.attr_type()), attr_type_to_string(field_metas_[index_val].type()));
              return RC::INVALID_ARGUMENT;
            }
            cell = to_value;
          }
          // 检查向量维度是否完全一致
          if (cell.attr_type() == AttrType::VECTORS &&
              static_cast<size_t>(cell.length()) != field_metas_[index_val].vector_dim() * sizeof(float)) {
            LOG_WARN("vector length exceeds limit: %d != %d", cell.data_length()/4, field_metas_[index_val].vector_dim());
            return RC::INVALID_ARGUMENT;
          }
          // tuple->set_cell_at(field_metas_[index_val].field_id(), cell, record.data());
          cells_to_update.push_back(cell);
        }

        for (size_t index_val = 0; i < cells_to_update.size(); ++i) {
          tuple->set_cell_at(field_metas_[index_val].field_id(), cells_to_update[index_val], record.data());
        }

        cells_to_update.clear();
        RC operation_result = table_->update_index(old_record, record, field_metas_);
        if (OB_FAIL(operation_result)) {
          LOG_WARN("update index failed: %s", strrc(operation_result));
          return operation_result;
        }
        return RC::SUCCESS;
      });
    }

    if (status_code != RC::SUCCESS) {
      return operation_result;
    }
  }

  if (status_code == RC::RECORD_EOF) {
    operation_result = RC::SUCCESS;
  }

  child_op->close();
  if (OB_FAIL(operation_result)) {
    LOG_WARN("update index failed: %s", strrc(operation_result));
    return operation_result;
  }
  return RC::SUCCESS;
}

RC UpdatePhysicalOperator::close() { return RC::SUCCESS; }

RC UpdatePhysicalOperator::next() { return RC::RECORD_EOF; }
