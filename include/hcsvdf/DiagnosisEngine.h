/*
    HC-SVDF（最小可运行版）——智能诊断模块（演示实现）

    真实项目中，这里通常是：
    - 调用科研侧的 C++ 推理接口（内嵌模型/动态库/微服务皆可）
    - 输入：解密后的物理振动流（1D 信号）
    - 输出：是否异常 + 故障类型 + 置信度 + 关键指标

    但在“最小可运行版本”里，我们只做一个足够可讲解的判定：
    - 计算 RMS（均方根）作为振动强度指标
    - RMS 超过阈值 -> 报警
    - 故障类型做一个可重复的“伪分类”（按 device_id + ts 做 hash），便于演示 UI 的分类效果
*/

#pragma once

#include "hcsvdf/Models.h"
#include <string>

namespace hcsvdf
{
    class DiagnosisEngine
    {
    public:
        DiagnosisEngine() {}

        // 阈值配置（演示用）
        void SetRmsThreshold(double t) { m_rms_threshold = t; }
        double RmsThreshold() const { return m_rms_threshold; }

        DiagnosisResult Diagnose(const VibrationFrame &frame) const;

    private:
        double m_rms_threshold = 1.2; // 默认阈值：可通过配置文件覆盖

        std::string ClassifyFault(const std::string &device_id, std::int64_t ts_ms) const;
    };
}

