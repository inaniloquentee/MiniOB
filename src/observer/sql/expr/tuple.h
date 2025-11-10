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
// Created by Wangyunlai on 2021/5/14.
//

#pragma once

#include <memory>
#include <string>
#include <vector>

#include "common/log/log.h"
#include "sql/expr/expression.h"
#include "sql/expr/tuple_cell.h"
#include "sql/parser/parse.h"
#include "common/value.h"
#include "common/lang/bitmap.h"
#include "storage/record/record.h"
#include "storage/trx/mvcc_trx.h"
#include "storage/common/meta_util.h"

using Bitmap = common::Bitmap;
class Table;

/**
 * @defgroup Tuple
 * @brief Tuple 元组，表示一行数据，当前返回客户端时使用
 * @details
 * tuple是一种可以嵌套的数据结构。
 * 比如select t1.a+t2.b from t1, t2;
 * 需要使用下面的结构表示：
 * @code {.cpp}
 *  Project(t1.a+t2.b)
 *        |
 *      Joined
 *      /     \
 *   Row(t1) Row(t2)
 * @endcode
 * TODO 一个类拆分成一个文件，并放到单独的目录中
 */

/**
 * @brief 元组的结构，包含哪些字段(这里成为Cell)，每个字段的说明
 * @ingroup Tuple
 */
class TupleSchema
{
public:
  void append_cell(const TupleCellSpec &cell) { cells_.push_back(cell); }
  void append_cell(const char *table, const char *field) { append_cell(TupleCellSpec(table, field)); }
  void append_cell(const char *alias) { append_cell(TupleCellSpec(alias)); }
  int  cell_num() const { return static_cast<int>(cells_.size()); }

  const TupleCellSpec &cell_at(int idx) const { return cells_[idx]; }

private:
  std::vector<TupleCellSpec> cells_;
};

/**
 * @brief 元组的抽象描述
 * @ingroup Tuple
 */
class Tuple
{
public:
  Tuple()          = default;
  virtual ~Tuple() = default;

  /**
   * @brief 获取元组中的Cell的个数
   * @details 个数应该与tuple_schema一致
   */
  virtual int cell_num() const = 0;

  /**
   * @brief 获取指定位置的Cell
   *
   * @param index 位置
   * @param[out] cell  返回的Cell
   */
  virtual RC cell_at(int idx_val, Value &cell) const = 0;

  virtual RC spec_at(int idx_val, TupleCellSpec &spec) const = 0;

  /**
   * @brief 根据cell的描述，获取cell的值
   *
   * @param spec cell的描述
   * @param[out] cell 返回的cell
   */
  virtual RC find_cell(const TupleCellSpec &spec, Value &cell) const = 0;

  virtual std::string to_string() const
  {
    std::string str_val;
    const int   cell_num = this->cell_num();
    for (int i = 0; i < cell_num - 1; i++) {
      Value cell;
      cell_at(i, cell);
      str_val += cell.to_string();
      str_val += ", ";
    }

    if (cell_num > 0) {
      Value cell;
      cell_at(cell_num - 1, cell);
      str_val += cell.to_string();
    }
    return str_val;
  }

  virtual RC compare(const Tuple &other, int &result) const
  {
    RC result_code = RC::SUCCESS;

    const int this_cell_num  = this->cell_num();
    const int other_cell_num = other.cell_num();
    if (this_cell_num < other_cell_num) {
      result = -1;
      return result_code;
    }
    if (this_cell_num > other_cell_num) {
      result = 1;
      return result_code;
    }

    Value this_value;
    Value other_value;
    for (int i = 0; i < this_cell_num; i++) {
      result_code = this->cell_at(i, this_value);
      if (OB_FAIL(result_code)) {
        return result_code;
      }

      result_code = other.cell_at(i, other_value);
      if (OB_FAIL(result_code)) {
        return result_code;
      }

      if (this_value.is_null() && other_value.is_null()) {
        // 在 group by 中，null 属于同一类
        result = 0;
      } else {
        result = this_value.compare(other_value);
      }
      if (0 != result) {
        return result_code;
      }
    }

    result = 0;
    return result_code;
  }

  void set_rid(const RID &rid) { rid_ = rid; }
  void set_table_name(const std::string &table_name) { table_name_ = table_name; }
  RID  raw_rid() const { return rid_; }
  const std::string &raw_table_name() const { return table_name_; }

  std::string table_alias_;

protected:
  RID rid_;
  std::string table_name_;
};

/**
 * @brief 一行数据的元组
 * @ingroup Tuple
 * @details 直接就是获取表中的一条记录
 */
class RowTuple : public Tuple
{
public:
  RowTuple() = default;
  virtual ~RowTuple() = default;

  void set_record(Record *record)
  {
    this->record_ = record;
    bitmap        = std::make_unique<Bitmap>(record->data() + null_bitmap_start, speces_.size());
  }

  void set_schema(const Table *tbl_ptr, const std::vector<FieldMeta> *fields)
  {
    table_ = tbl_ptr;
    speces_.clear();
    speces_.reserve(fields->size());
    for (const FieldMeta &field : *fields) {
      speces_.push_back(std::make_unique<FieldExpr>(tbl_ptr, &field));
    }
    null_bitmap_start = 0;
    for (const auto &trxField : tbl_ptr->table_meta().trx_fields()) {
      null_bitmap_start += trxField.len();
    }
  }

  int cell_num() const override { return speces_.size(); }

  RC cell_at(int idx_val, Value &cell) const override
  {
    if (idx_val < 0 || idx_val >= static_cast<int>(speces_.size())) {
      LOG_WARN("invalid argument. index=%d", idx_val);
      return RC::INVALID_ARGUMENT;
    }

    const FieldExpr *field_expr = speces_[idx_val].get();
    const FieldMeta *field_meta = field_expr->field().meta();
    if (bitmap->get_bit(idx_val)) {
      cell.set_null();
      return RC::SUCCESS;
    }
    if (field_meta->type() == AttrType::TEXTS) {
      TextData text_data;
      memcpy(&text_data, this->record_->data() + field_meta->offset(), field_meta->len());
      table_->load_text(&text_data);
      cell.set_type(AttrType::TEXTS);
      cell.set_text(text_data.str, text_data.len, true);
    } else if (field_meta->type() == AttrType::VECTORS) {
      VectorData vector_data;
      memcpy(&vector_data, this->record().data() + field_meta->offset(), field_meta->len());
      table_->load_vector(&vector_data);
      cell.set_type(AttrType::VECTORS);
      cell.set_vector(vector_data, true);
    } else {
      cell.set_type(field_meta->type());
      cell.set_data(this->record_->data() + field_meta->offset(), field_meta->len());
    }

    cell.view_set_info(raw_rid().page_num, raw_rid().slot_num, raw_table_name());

    return RC::SUCCESS;
  }

  /// 用于更新 tuple 的数据，支持将字段更新成 null
  /// 传入 data，将在 data 表示的记录上更新
  RC set_cell_at(int idx_val, Value &cell, char *data = nullptr) const
  {
    if (idx_val < 0 || idx_val >= static_cast<int>(speces_.size())) {
      LOG_WARN("invalid argument. index=%d", idx_val);
      return RC::INVALID_ARGUMENT;
    }

    const FieldExpr *field_expr = speces_[idx_val].get();
    const FieldMeta *field_meta = field_expr->field().meta();

    // size_t length = std::max(cell.data_length(), field_meta->len());
    size_t length;
    if (field_meta->type() == AttrType::CHARS) {
      length = std::min(cell.data_length(), field_meta->len()); // \0，但是不会超过字段长度
    } else {
      length = field_meta->len();
    }

    if (data == nullptr) {
      if (field_meta->type() == AttrType::TEXTS && !cell.is_null()) {
        TextData text_data = {
            .len = static_cast<size_t>(cell.length()),
            .str = reinterpret_cast<const TextData *>(cell.data())->str,
        };
        table_->dump_text(&text_data);
        memcpy(this->record_->data() + field_meta->offset(), &text_data, length);
      } else if (field_meta->type() == AttrType::VECTORS && !cell.is_null()) {
        VectorData vector_data = {
            .dim    = static_cast<size_t>(cell.length() / sizeof(float)),
            .vector = reinterpret_cast<const VectorData *>(cell.data())->vector,
        };
        table_->dump_vector(&vector_data);
        memcpy(this->record_->data() + field_meta->offset(), &vector_data, length);
      } else {
        memcpy(this->record_->data() + field_meta->offset(), cell.data(), length);
      }
      if (cell.is_null()) {
        bitmap->set_bit(field_meta->field_id());  // 设置 null bitmap
      } else {
        bitmap->clear_bit(field_meta->field_id());
      }
    } else {
      if (field_meta->type() == AttrType::TEXTS && !cell.is_null()) {
        TextData text_data = {
            .len = static_cast<size_t>(cell.length()),
            .str = reinterpret_cast<const TextData *>(cell.data())->str,
        };
        table_->dump_text(&text_data);
        memcpy(data + field_meta->offset(), &text_data, length);
      } else if (field_meta->type() == AttrType::VECTORS && !cell.is_null()) {
        VectorData vector_data = {
            .dim    = static_cast<size_t>(cell.length() / sizeof(float)),
            .vector = reinterpret_cast<const VectorData *>(cell.data())->vector,
        };
        table_->dump_vector(&vector_data);
        memcpy(data + field_meta->offset(), &vector_data, length);
      } else {
        memcpy(data + field_meta->offset(), cell.data(), length);
      }
      Bitmap new_bitmap(data, null_bitmap_start);
      if (cell.is_null()) {
        new_bitmap.set_bit(field_meta->field_id());  // 设置 null bitmap
      } else {
        new_bitmap.clear_bit(field_meta->field_id());
      }
    }

    return RC::SUCCESS;
  }

  RC spec_at(int idx_val, TupleCellSpec &spec) const override
  {
    const Field &field = speces_[idx_val]->field();
    spec               = TupleCellSpec(table_->name(), field.field_name());
    return RC::SUCCESS;
  }

  RC find_cell(const TupleCellSpec &spec, Value &cell) const override
  {
    const char *table_name = spec.table_name();
    const char *field_name = spec.field_name();
    
    if (0 != strcmp(table_name, table_->name())) {
      return RC::NOTFOUND;
    }

    // todo: alias 也要相同
    auto spec_table_alias = spec.table_alias();
    auto table_alias = table_alias_;
    if (!spec_table_alias.empty() && !table_alias.empty() && table_alias != spec_table_alias) {
      return RC::NOTFOUND;
    }

    for (size_t idx = 0; idx < speces_.size(); ++idx) {
      const FieldExpr *field_expr = speces_[idx].get();
      const Field     &field      = field_expr->field();
      if (0 == strcmp(field_name, field.field_name())) {
        return cell_at(idx, cell);
      }
    }
    return RC::NOTFOUND;
  }

#if 0
  RC cell_spec_at(int idx_val, const TupleCellSpec *&spec) const override
  {
    if (idx_val < 0 || idx_val >= static_cast<int>(speces_.size())) {
      LOG_WARN("invalid argument. index=%d", idx_val);
      return RC::INVALID_ARGUMENT;
    }
    spec = speces_[idx_val];
    return RC::SUCCESS;
  }
#endif

  Record &record() { return *record_; }

  const Record &record() const { return *record_; }

public:
  // view 多表
  // 在多表的情况下，rowtuple 中的 cell 可能来自不同表的 tuple，他们都有自己的 rid 和 table_name
  // 这里需要记录这种信息，用于多表下的 view 的字段update
  // 在 tablescan 中，这三个字段会被更新。
  std::vector<RID> rid_list_;
  std::vector<std::string> table_name_list_;
  // std::vector<size_t> cells_raw_info_idx_;

private:
  Record                                 *record_ = nullptr;
  const Table                            *table_  = nullptr;
  std::vector<std::unique_ptr<FieldExpr>> speces_;
  std::unique_ptr<Bitmap>                 bitmap            = nullptr;
  int32_t                                 null_bitmap_start = 0;
};

/**
 * @brief 从一行数据中，选择部分字段组成的元组，也就是投影操作
 * @ingroup Tuple
 * @details 一般在select语句中使用。
 * 投影也可以是很复杂的操作，比如某些字段需要做类型转换、重命名、表达式运算、函数计算等。
 */
class ProjectTuple : public Tuple
{
public:
  ProjectTuple()          = default;
  virtual ~ProjectTuple() = default;

  void set_expressions(std::vector<std::unique_ptr<Expression>> &&expressions)
  {
    expressions_ = std::move(expressions);
  }

  auto get_expressions() const -> const std::vector<std::unique_ptr<Expression>> & { return expressions_; }

  void set_tuple(Tuple *tuple_ptr) { this->tuple_ = tuple_ptr; }

  int cell_num() const override { return static_cast<int>(expressions_.size()); }

  RC cell_at(int idx_val, Value &cell) const override
  {
    if (idx_val < 0 || idx_val >= cell_num()) {
      return RC::INTERNAL;
    }
    if (tuple_ == nullptr) {
      return RC::INTERNAL;
    }

    Expression *expr_ptr = expressions_[idx_val].get();
    return expr_ptr->get_value(*tuple_, cell);
  }

  RC spec_at(int idx_val, TupleCellSpec &spec) const override
  {
    spec = TupleCellSpec(expressions_[idx_val]->name());
    return RC::SUCCESS;
  }

  RC find_cell(const TupleCellSpec &spec, Value &cell) const override { return tuple_->find_cell(spec, cell); }

#if 0
  RC cell_spec_at(int idx_val, const TupleCellSpec *&spec) const override
  {
    if (idx_val < 0 || idx_val >= static_cast<int>(speces_.size())) {
      return RC::NOTFOUND;
    }
    spec = speces_[idx_val];
    return RC::SUCCESS;
  }
#endif
private:
  std::vector<std::unique_ptr<Expression>> expressions_;
  Tuple                                   *tuple_ = nullptr;
};

/**
 * @brief 一些常量值组成的Tuple
 * @ingroup Tuple
 * TODO 使用单独文件
 */
class ValueListTuple : public Tuple
{
public:
  ValueListTuple()          = default;
  virtual ~ValueListTuple() = default;

  void set_names(const std::vector<TupleCellSpec> &specs) { specs_ = specs; }
  void set_cells(const std::vector<Value> &cells) { cells_ = cells; }

  virtual int cell_num() const override { return static_cast<int>(cells_.size()); }

  std::vector<Value> cells() const { return cells_; }

  virtual RC cell_at(int idx_val, Value &cell) const override
  {
    if (idx_val < 0 || idx_val >= cell_num()) {
      return RC::NOTFOUND;
    }

    cell = cells_[idx_val];
    return RC::SUCCESS;
  }

  RC spec_at(int idx_val, TupleCellSpec &spec) const override
  {
    if (idx_val < 0 || idx_val >= cell_num()) {
      return RC::NOTFOUND;
    }

    spec = specs_[idx_val];
    return RC::SUCCESS;
  }

  virtual RC find_cell(const TupleCellSpec &spec, Value &cell) const override
  {
    ASSERT(cells_.size() == specs_.size(), "cells_.size()=%d, specs_.size()=%d", cells_.size(), specs_.size());

    const int sz = static_cast<int>(specs_.size());
    for (int idx = 0; idx < sz; idx++) {
      if (specs_[idx].equals(spec)) {
        cell = cells_[idx];
        return RC::SUCCESS;
      }
    }
    return RC::NOTFOUND;
  }

  // 将一个 Tuple 转换为 ValueListTuple
  static RC make(const Tuple &tuple, ValueListTuple &value_list)
  {
    const int cell_num = tuple.cell_num();
    for (int idx = 0; idx < cell_num; idx++) {
      Value cell;
      RC    rc = tuple.cell_at(idx, cell);
      if (OB_FAIL(rc)) {
        return rc;
      }

      TupleCellSpec spec;
      rc = tuple.spec_at(idx, spec);
      if (OB_FAIL(rc)) {
        return rc;
      }

      value_list.cells_.push_back(cell);
      value_list.specs_.push_back(spec);
    }
    return RC::SUCCESS;
  }

private:
  std::vector<Value>         cells_;
  std::vector<TupleCellSpec> specs_;
};

/**
 * @brief 将两个tuple合并为一个tuple
 * @ingroup Tuple
 * @details 在join算子中使用
 * TODO replace with composite tuple
 */
class JoinedTuple : public Tuple
{
public:
  JoinedTuple()          = default;
  virtual ~JoinedTuple() = default;

  void set_left(Tuple *left) { left_ = left; }
  void set_right(Tuple *right) { right_ = right; }

  int cell_num() const override { return left_->cell_num() + right_->cell_num(); }

  RC cell_at(int idx_val, Value &val) const override
  {
    const int left_cell_num = left_->cell_num();
    if (idx_val >= 0 && idx_val < left_cell_num) {
      return left_->cell_at(idx_val, val);
    }

    if (idx_val >= left_cell_num && idx_val < left_cell_num + right_->cell_num()) {
      return right_->cell_at(idx_val - left_cell_num, val);
    }

    return RC::NOTFOUND;
  }

  RC spec_at(int idx_val, TupleCellSpec &spec) const override
  {
    const int left_cell_num = left_->cell_num();
    if (idx_val >= 0 && idx_val < left_cell_num) {
      return left_->spec_at(idx_val, spec);
    }

    if (idx_val >= left_cell_num && idx_val < left_cell_num + right_->cell_num()) {
      return right_->spec_at(idx_val - left_cell_num, spec);
    }

    return RC::NOTFOUND;
  }

  RC find_cell(const TupleCellSpec &spec, Value &val) const override
  {
    RC result_code = left_->find_cell(spec, val);
    if (result_code == RC::SUCCESS || result_code != RC::NOTFOUND) {
      return result_code;
    }

    return right_->find_cell(spec, val);
  }

private:
  Tuple *left_  = nullptr;
  Tuple *right_ = nullptr;
};
