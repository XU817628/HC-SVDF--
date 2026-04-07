/*
    HC-SVDF（最小可运行版）——报警存储模块

    功能：
    1) 报警快照落盘：把“案发现场”的振动数据以 CSV 保存，便于面试演示“可追溯”
    2) 报警记录落库：写入 MySQL 表 hcsvdf_alarm_record，供客户端查询展示

    说明：
    - 最小版的“快照文件”仅保存时间戳 + 样本值；
    - 目录结构：./data/alarm_snapshots/<device_id>/<ts_ms>.csv
*/

#pragma once

#include "hcsvdf/Models.h"
#include "hcsvdf/DbTables.h"
#include "MysqlClient.h"
#include <string>
#include <vector>

namespace hcsvdf
{
    class AlarmStore
    {
    public:
        AlarmStore() {}
        ~AlarmStore() {}

        // 传入已连接的 MySQL client（生命周期由业务进程管理）
        void BindDb(CDatabaseClient *db) { m_db = db; }

        // 初始化：建表（若不存在）
        int InitSchema();

        // 记录一次报警（落盘 + 落库）
        int SaveAlarm(const AlarmRecord &record, const VibrationFrame &frame);

        // 查询最近 N 条报警（用于客户端列表）
        int QueryLatest(int limit, std::vector<AlarmRecord> &out);

        // 配置：快照根目录
        void SetSnapshotRoot(const std::string &root) { m_snapshot_root = root; }
        const std::string &SnapshotRoot() const { return m_snapshot_root; }

    private:
        CDatabaseClient *m_db = nullptr;
        std::string m_snapshot_root = "./data/alarm_snapshots";

        std::string MakeSnapshotPath(const std::string &device_id, std::int64_t ts_ms) const;
        int EnsureDir(const std::string &path) const;
        int WriteSnapshotCsv(const std::string &path, const VibrationFrame &frame) const;
    };
}

