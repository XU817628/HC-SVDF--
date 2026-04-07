/*
    HC-SVDF（最小可运行版）——数据库表（MySQL ORM）

    目标：
    - 复用原项目的 ORM 思想（表/字段宏定义），但最小版只保留 MySQL 实现；
    - 把“报警记录”落库，供客户端查询展示。
*/

#pragma once

#include "MysqlClient.h"

// 报警记录表（MySQL）
// 表名直接用类名：hcsvdf_alarm_record
DECLARE_TABLE_CLASS(hcsvdf_alarm_record, _mysql_table_)
DECLARE_MYSQL_FIELD(TYPE_INT, id, NOT_NULL | PRIMARY_KEY | AUTOINCREMENT, "INTEGER", "", "", "")
DECLARE_MYSQL_FIELD(TYPE_VARCHAR, device_id, NOT_NULL, "VARCHAR", "(64)", "", "")
// 说明：原 ORM 只提供 TYPE_INT，没有 BIGINT；最小版用“秒级时间戳”落库，展示层再做格式化。
DECLARE_MYSQL_FIELD(TYPE_INT, ts_s, NOT_NULL, "INTEGER", "", "0", "") // 秒级时间戳
DECLARE_MYSQL_FIELD(TYPE_VARCHAR, level, NOT_NULL, "VARCHAR", "(16)", "WARN", "")
DECLARE_MYSQL_FIELD(TYPE_VARCHAR, fault_type, NOT_NULL, "VARCHAR", "(32)", "ok", "")
DECLARE_MYSQL_FIELD(TYPE_REAL, rms, NOT_NULL, "REAL", "", "0.0", "")
DECLARE_MYSQL_FIELD(TYPE_TEXT, snapshot_path, DEFAULT, "TEXT", "", "", "")
DECLARE_TABLE_CLASS_EDN()
