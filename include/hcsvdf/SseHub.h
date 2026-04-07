/*
    HC-SVDF（最小可运行版）——SSE 推送（Server-Sent Events）

    为什么用 SSE：
    - HTTP/1.1 长连接 + 文本格式，调试非常直观（curl 直接看输出）
    - Qt 客户端可用 QNetworkAccessManager + QNetworkReply::readyRead 实时读取
    - 对“最小可运行版”而言，复杂度远低于 WebSocket

    协议格式（简化）：
    - 首次响应 header: Content-Type: text/event-stream
    - 每条事件：
        event: <event_name>\n
        data: <json>\n
        \n
*/

#pragma once

#include "Socket.h"
#include <map>
#include <mutex>
#include <string>
#include <vector>

namespace hcsvdf
{
    class SseHub
    {
    public:
        // 添加订阅者（按 device_id 订阅）
        void Add(const std::string &device_id, CSocketBase *client);

        // 移除订阅者（fd 关闭/异常时调用）
        void Remove(int fd);

        // 广播事件（指定设备）
        void Publish(const std::string &device_id, const std::string &event_name, const std::string &json_payload);

    private:
        mutable std::mutex m_mu;
        // device_id -> (fd -> client)
        std::map<std::string, std::map<int, CSocketBase *>> m_subs;

        static std::string MakeEvent(const std::string &event_name, const std::string &json_payload);
    };
}

