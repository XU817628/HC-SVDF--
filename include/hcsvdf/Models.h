/*
    HC-SVDF（最小可运行版）——数据模型定义

    这组结构体是“边缘端 -> 服务端 -> 客户端”三者对接时的公共语义：
    - 设备：device_id、在线状态、最后心跳/诊断信息
    - 诊断：是否异常、故障类型、关键指标（示例：RMS）
    - 报警：需要落库/展示的记录（列表 + 可追溯快照路径）

    说明：
    - 最小可运行版只做“能跑通链路”的必要字段，字段命名保持直观，便于调试与面试讲解。
*/

#pragma once

#include <string>
#include <vector>
#include <cstdint>

namespace hcsvdf
{
    // 设备在线状态
    enum class DeviceState
    {
        Offline = 0,
        Online = 1
    };

    // 诊断结果（最小版：用 RMS + 阈值判定）
    struct DiagnosisResult
    {
        bool abnormal = false;           // true=异常(报警)，false=正常
        std::string fault_type = "ok";   // ok / outer_ring / inner_ring / rolling_element（演示用）
        double rms = 0.0;                // 示例指标
        std::int64_t ts_ms = 0;          // 诊断时间戳（毫秒）
    };

    // 设备信息（服务端内存态“台账”）
    struct DeviceInfo
    {
        std::string device_id;
        std::string remote_ip;
        int remote_port = 0;

        std::int64_t last_seen_ms = 0;   // 最后一次收到心跳/数据的时间
        DeviceState state = DeviceState::Offline;

        DiagnosisResult last_diag;
    };

    // 报警记录（落库 + 客户端展示）
    struct AlarmRecord
    {
        std::int64_t id = 0;             // 数据库自增 id（插入后回填可选）
        std::string device_id;
        std::int64_t ts_ms = 0;
        std::string level = "WARN";      // WARN/ALARM（演示用）
        std::string fault_type;
        double rms = 0.0;
        std::string snapshot_path;       // 报警快照落盘路径（CSV）
    };

    // 边缘端上传的振动数据（演示用：一维信号）
    struct VibrationFrame
    {
        std::string device_id;
        std::int64_t ts_ms = 0;
        std::vector<double> samples;
    };
}

