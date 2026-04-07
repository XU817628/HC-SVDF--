#include "hcsvdf/AlarmStore.h"
#include "Logger.h"

#include <cstdio>
#include <sys/stat.h>
#include <sys/types.h>

namespace hcsvdf
{
    int AlarmStore::InitSchema()
    {
        if (!m_db)
            return -1;

        hcsvdf_alarm_record table;
        Buffer sql = table.Create();
        int ret = m_db->Exec(sql);
        if (ret != 0)
        {
            TRACEE("create table failed ret=%d sql=%s", ret, (char *)sql);
            return -2;
        }
        return 0;
    }

    int AlarmStore::SaveAlarm(const AlarmRecord &record, const VibrationFrame &frame)
    {
        if (!m_db)
            return -1;

        // 1) 落盘快照
        std::string snapshot = MakeSnapshotPath(record.device_id, record.ts_ms);
        int ret = EnsureDir(snapshot);
        if (ret != 0)
        {
            TRACEE("ensure dir failed ret=%d path=%s", ret, snapshot.c_str());
            return -2;
        }
        ret = WriteSnapshotCsv(snapshot, frame);
        if (ret != 0)
        {
            TRACEE("write snapshot failed ret=%d path=%s", ret, snapshot.c_str());
            return -3;
        }

        // 2) 落库（ORM Insert）
        hcsvdf_alarm_record row;
        *row.Fields["device_id"]->Value.String = record.device_id.c_str();
        *row.Fields["ts_s"]->Value.Int = (int)(record.ts_ms / 1000);
        *row.Fields["level"]->Value.String = record.level.c_str();
        *row.Fields["fault_type"]->Value.String = record.fault_type.c_str();
        *row.Fields["rms"]->Value.Real = record.rms;
        *row.Fields["snapshot_path"]->Value.String = snapshot.c_str();

        Buffer sql = row.Insert(row);
        ret = m_db->Exec(sql);
        if (ret != 0)
        {
            TRACEE("insert alarm failed ret=%d sql=%s", ret, (char *)sql);
            return -4;
        }

        return 0;
    }

    int AlarmStore::QueryLatest(int limit, std::vector<AlarmRecord> &out)
    {
        out.clear();
        if (!m_db)
            return -1;

        if (limit <= 0)
            limit = 50;
        if (limit > 500)
            limit = 500;

        hcsvdf_alarm_record table;
        // 直接拼 limit：为了演示简单，limit 做了上限约束，避免注入风险
        Buffer sql = table.Query("1=1 ORDER BY id DESC LIMIT " + Buffer(std::to_string(limit).c_str()));

        Result result;
        int ret = m_db->Exec(sql, result, table);
        if (ret != 0)
        {
            TRACEE("query alarm failed ret=%d sql=%s", ret, (char *)sql);
            return -2;
        }

        for (auto &row : result)
        {
            AlarmRecord r;
            r.id = *row->Fields["id"]->Value.Int;
            r.device_id = (const char *)(*row->Fields["device_id"]->Value.String);
            r.ts_ms = (std::int64_t)(*row->Fields["ts_s"]->Value.Int) * 1000;
            r.level = (const char *)(*row->Fields["level"]->Value.String);
            r.fault_type = (const char *)(*row->Fields["fault_type"]->Value.String);
            r.rms = *row->Fields["rms"]->Value.Real;
            r.snapshot_path = (const char *)(*row->Fields["snapshot_path"]->Value.String);
            out.push_back(r);
        }

        return 0;
    }

    std::string AlarmStore::MakeSnapshotPath(const std::string &device_id, std::int64_t ts_ms) const
    {
        // ./data/alarm_snapshots/<device_id>/<ts_ms>.csv
        return m_snapshot_root + "/" + device_id + "/" + std::to_string(ts_ms) + ".csv";
    }

    int AlarmStore::EnsureDir(const std::string &path) const
    {
        // 只做两级：root/device_id（最小版）
        // path = root/device_id/ts.csv
        std::size_t p = path.rfind('/');
        if (p == std::string::npos)
            return -1;
        std::string dir = path.substr(0, p);

        // 再取 root/device_id 的 parent = root/device_id?（这里假设 root 存在）
        // 简化：逐级 mkdir，若已存在则忽略
        std::string cur;
        for (std::size_t i = 0; i < dir.size(); i++)
        {
            cur.push_back(dir[i]);
            if (dir[i] == '/')
            {
                if (!cur.empty())
                    mkdir(cur.c_str(), 0755);
            }
        }
        mkdir(dir.c_str(), 0755);
        return 0;
    }

    int AlarmStore::WriteSnapshotCsv(const std::string &path, const VibrationFrame &frame) const
    {
        FILE *fp = std::fopen(path.c_str(), "wb");
        if (!fp)
            return -1;

        std::fprintf(fp, "index,value\n");
        for (std::size_t i = 0; i < frame.samples.size(); i++)
        {
            std::fprintf(fp, "%zu,%.10f\n", i, frame.samples[i]);
        }
        std::fclose(fp);
        return 0;
    }
}

