/*
    HC-SVDF（最小可运行版）——设备台账（内存态）

    作用：
    - 维护“设备在线状态 + 最近心跳/诊断结果”
    - 为客户端提供 /api/devices 查询

    线程安全：
    - 服务端业务采用“epoll + 线程池”，不同连接可能被不同 worker 线程处理；
    - 因此台账采用 mutex 保护。
*/

#pragma once

#include "hcsvdf/Models.h"
#include <map>
#include <mutex>
#include <vector>

namespace hcsvdf
{
    class DeviceRegistry
    {
    public:
        DeviceRegistry() {}

        // 更新设备“最后活跃时间 + 远端地址”，并标记为在线
        void Touch(const std::string &device_id, const std::string &ip, int port, std::int64_t now_ms);

        // 更新设备最后诊断结果（不会改变 last_seen，可由 Touch 决定）
        void UpdateDiagnosis(const std::string &device_id, const DiagnosisResult &diag);

        // 获取设备快照列表（会根据 timeout_ms 计算 Online/Offline）
        std::vector<DeviceInfo> Snapshot(std::int64_t now_ms, std::int64_t timeout_ms) const;

        // 取单个设备（不存在则返回 false）
        bool Get(const std::string &device_id, DeviceInfo &out, std::int64_t now_ms, std::int64_t timeout_ms) const;

    private:
        mutable std::mutex m_mu;
        std::map<std::string, DeviceInfo> m_devices; // key=device_id
    };
}

