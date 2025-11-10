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
// Created by Wangyunlai on 2023/7/12.
//

#include "sql/executor/load_data_executor.h"
#include "common/lang/string.h"
#include "event/session_event.h"
#include "event/sql_event.h"
#include "sql/executor/sql_result.h"
#include "sql/stmt/load_data_stmt.h"

using namespace common;

RC LoadDataExecutor::execute(SQLStageEvent *event_ptr)
{
  RC            rc         = RC::SUCCESS;
  SqlResult    *sql_result = event_ptr->session_event()->sql_result();
  LoadDataStmt *stmt       = static_cast<LoadDataStmt *>(event_ptr->stmt());
  Table        *table      = stmt->table();
  const char   *data_file  = stmt->filename();
  load_data(table, data_file, sql_result);
  return rc;
}

/**
 * 从文件中导入数据时使用。尝试向表中插入解析后的一行数据。
 * @param table  要导入的表
 * @param file_values 从文件中读取到的一行数据，使用分隔符拆分后的几个字段值
 * @param record_values Table::insert_record使用的参数，为了防止频繁的申请内存
 * @param errmsg 如果出现错误，通过这个参数返回错误信息
 * @return 成功返回RC::SUCCESS
 */
RC insert_record_from_file(
    Table *target_tbl, std::vector<std::string> &file_values, std::vector<Value> &record_values, std::stringstream &errmsg)
{

  const int field_num     = record_values.size();
  const int sys_field_num = target_tbl->table_meta().sys_field_num();

  if (file_values.size() < record_values.size()) {
    return RC::SCHEMA_FIELD_MISSING;
  }

  RC result_code = RC::SUCCESS;

  std::stringstream deserialize_stream;
  for (int i = 0; i < field_num && RC::SUCCESS == result_code; i++) {
    const FieldMeta *col = target_tbl->table_meta().field(i + sys_field_num);

    std::string &file_value = file_values[i];
    if (col->type() != AttrType::CHARS) {
      common::strip(file_value);
    }
    result_code = DataType::type_instance(col->type())->set_value_from_str(record_values[i], file_value);
  }

  if (RC::SUCCESS == result_code) {
    Record record;
    result_code = target_tbl->make_record(field_num, record_values.data(), record);
    if (result_code != RC::SUCCESS) {
      errmsg << "insert failed.";
    } else if (RC::SUCCESS != (result_code = target_tbl->insert_record(record))) {
      errmsg << "insert failed.";
    }
  }
  return result_code;
}

void LoadDataExecutor::load_data(Table *target_tbl, const char *data_file, SqlResult *result_ptr)
{
  std::stringstream result_string;

  std::fstream fs;
  fs.open(data_file, std::ios_base::in | std::ios_base::binary);
  if (!fs.is_open()) {
    result_string << "Failed to open file: " << data_file << ". system error=" << strerror(errno) << std::endl;
    result_ptr->set_return_code(RC::FILE_NOT_EXIST);
    result_ptr->set_state_string(result_string.str());
    return;
  }

  struct timespec begin_time;
  clock_gettime(CLOCK_MONOTONIC, &begin_time);
  const int sys_field_num = target_tbl->table_meta().sys_field_num();
  const int field_num     = target_tbl->table_meta().field_num() - sys_field_num;

  std::vector<Value>       record_values(field_num);
  std::string              line;
  std::vector<std::string> file_values;
  const std::string        delim("|");
  int                      line_num        = 0;
  int                      insertion_count = 0;
  RC                       rc              = RC::SUCCESS;
  while (!fs.eof() && RC::SUCCESS == rc) {
    std::getline(fs, line);
    line_num++;
    if (common::is_blank(line.c_str())) {
      continue;
    }

    file_values.clear();
    common::split_string(line, delim, file_values);
    std::stringstream errmsg;
    rc = insert_record_from_file(target_tbl, file_values, record_values, errmsg);
    if (rc != RC::SUCCESS) {
      result_string << "Line:" << line_num << " insert record failed:" << errmsg.str() << ". error:" << strrc(rc)
                    << std::endl;
    } else {
      insertion_count++;
    }
  }
  fs.close();

  struct timespec end_time;
  clock_gettime(CLOCK_MONOTONIC, &end_time);
  long cost_nano = (end_time.tv_sec - begin_time.tv_sec) * 1000000000L + (end_time.tv_nsec - begin_time.tv_nsec);
  if (RC::SUCCESS == rc) {
    result_string << strrc(rc) << ". total " << line_num << " line(s) handled and " << insertion_count
                  << " record(s) loaded, total cost " << cost_nano / 1000000000.0 << " second(s)" << std::endl;
  }
  result_ptr->set_return_code(RC::SUCCESS);
  result_ptr->set_state_string(result_string.str());
}
