#include "hcsvdf/DeviceRegistry.h"

namespace hcsvdf
{
    void DeviceRegistry::Touch(const std::string &device_id, const std::string &ip, int port, std::int64_t now_ms)
    {
        std::lock_guard<std::mutex> lk(m_mu);
        DeviceInfo &info = m_devices[device_id];
        info.device_id = device_id;
        info.remote_ip = ip;
        info.remote_port = port;
        info.last_seen_ms = now_ms;
        info.state = DeviceState::Online;
    }

    void DeviceRegistry::UpdateDiagnosis(const std::string &device_id, const DiagnosisResult &diag)
    {
        std::lock_guard<std::mutex> lk(m_mu);
        auto it = m_devices.find(device_id);
        if (it == m_devices.end())
        {
            // 诊断结果必须绑定到设备；若设备未出现过，先创建一条最小信息
            DeviceInfo &info = m_devices[device_id];
            info.device_id = device_id;
            info.last_diag = diag;
            return;
        }
        it->second.last_diag = diag;
    }

    std::vector<DeviceInfo> DeviceRegistry::Snapshot(std::int64_t now_ms, std::int64_t timeout_ms) const
    {
        std::vector<DeviceInfo> out;
        std::lock_guard<std::mutex> lk(m_mu);
        out.reserve(m_devices.size());
        for (const auto &kv : m_devices)
        {
            DeviceInfo copy = kv.second;
            copy.state = ((now_ms - copy.last_seen_ms) <= timeout_ms) ? DeviceState::Online : DeviceState::Offline;
            out.push_back(copy);
        }
        return out;
    }

    bool DeviceRegistry::Get(const std::string &device_id, DeviceInfo &out, std::int64_t now_ms, std::int64_t timeout_ms) const
    {
        std::lock_guard<std::mutex> lk(m_mu);
        auto it = m_devices.find(device_id);
        if (it == m_devices.end())
            return false;
        out = it->second;
        out.state = ((now_ms - out.last_seen_ms) <= timeout_ms) ? DeviceState::Online : DeviceState::Offline;
        return true;
    }
}

