#include "hcsvdf/DiagnosisEngine.h"
#include <cmath>
#include <functional>

namespace hcsvdf
{
    DiagnosisResult DiagnosisEngine::Diagnose(const VibrationFrame &frame) const
    {
        DiagnosisResult out;
        out.ts_ms = frame.ts_ms;

        if (frame.samples.empty())
        {
            out.abnormal = false;
            out.fault_type = "ok";
            out.rms = 0.0;
            return out;
        }

        double sum_sq = 0.0;
        for (double v : frame.samples)
        {
            sum_sq += (v * v);
        }
        out.rms = std::sqrt(sum_sq / (double)frame.samples.size());

        out.abnormal = (out.rms >= m_rms_threshold);
        out.fault_type = out.abnormal ? ClassifyFault(frame.device_id, frame.ts_ms) : "ok";
        return out;
    }

    std::string DiagnosisEngine::ClassifyFault(const std::string &device_id, std::int64_t ts_ms) const
    {
        // 伪分类：保证“同一设备在同一时刻”分类稳定且可解释（基于 hash）
        std::size_t h = std::hash<std::string>()(device_id) ^ (std::size_t)ts_ms;
        switch (h % 3)
        {
        case 0:
            return "outer_ring";
        case 1:
            return "inner_ring";
        default:
            return "rolling_element";
        }
    }
}

