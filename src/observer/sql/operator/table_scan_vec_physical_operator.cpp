/* Copyright (c) 2021 OceanBase and/or its affiliates. All rights reserved.
miniob is licensed under Mulan PSL v2.
You can use this software according to the terms and conditions of the Mulan PSL v2.
You may obtain a copy of Mulan PSL v2 at:
         http://license.coscl.org.cn/MulanPSL2
THIS SOFTWARE IS PROVIDED ON AN "AS IS" BASIS, WITHOUT WARRANTIES OF ANY KIND,
EITHER EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO NON-INFRINGEMENT,
MERCHANTABILITY OR FIT FOR A PARTICULAR PURPOSE.
See the Mulan PSL v2 for more details. */

#include "sql/operator/table_scan_vec_physical_operator.h"
#include "event/sql_debug.h"
#include "storage/table/table.h"

using namespace std;

RC TableScanVecPhysicalOperator::open(Trx *trx)
{
  RC status = table_->get_chunk_scanner(chunk_scanner_, trx, mode_);
  if (status != RC::SUCCESS) {
    LOG_WARN("failed to get chunk scanner", strrc(status));
    return status;
  }
  
  // Prepare column structures for scanning
  int field_count = table_->table_meta().field_num();
  for (int field_idx = 0; field_idx < field_count; ++field_idx) {
    const FieldMeta *field_meta = table_->table_meta().field(field_idx);
    all_columns_.add_column(make_unique<Column>(*field_meta), field_meta->field_id());
    filterd_columns_.add_column(make_unique<Column>(*field_meta), field_meta->field_id());
  }
  return status;
}

RC TableScanVecPhysicalOperator::next(Chunk &chunk)
{
  all_columns_.reset_data();
  filterd_columns_.reset_data();
  
  RC status = chunk_scanner_.next_chunk(all_columns_);
  if (OB_FAIL(status)) {
    return status;
  }
  
  select_.assign(all_columns_.rows(), 1);
  
  if (predicates_.empty()) {
    chunk.reference(all_columns_);
  } else {
    status = filter(all_columns_);
    if (status != RC::SUCCESS) {
      LOG_TRACE("filtered failed=%s", strrc(status));
      return status;
    }
    
    // Apply filter selection to output chunk
    for (int row_idx = 0; row_idx < all_columns_.rows(); row_idx++) {
      if (select_[row_idx] == 0) {
        continue;
      }
      for (int col_idx = 0; col_idx < all_columns_.column_num(); col_idx++) {
        int col_id = filterd_columns_.column_ids(col_idx);
        filterd_columns_.column(col_idx).append_one(
            (char *)all_columns_.column(col_id).get_value(row_idx).data());
      }
    }
    chunk.reference(filterd_columns_);
  }
  return status;
}

RC TableScanVecPhysicalOperator::close() { return chunk_scanner_.close_scan(); }

string TableScanVecPhysicalOperator::param() const { return table_->name(); }

void TableScanVecPhysicalOperator::set_predicates(vector<unique_ptr<Expression>> &&exprs)
{
  predicates_ = std::move(exprs);
}

RC TableScanVecPhysicalOperator::filter(Chunk &chunk)
{
  RC status = RC::SUCCESS;
  for (unique_ptr<Expression> &predicate : predicates_) {
    status = predicate->eval(chunk, select_);
    if (status != RC::SUCCESS) {
      return status;
    }
  }
  return status;
}
