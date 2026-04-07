/*
    HC-SVDF 面向产线的智能诊断管控平台（最小可运行版）——服务端业务进程实现

    进程/线程模型（沿用“易播服务器”骨架）：
    - 主进程：负责监听/accept；把“已连接客户端 fd”通过 SCM_RIGHTS 分发给业务子进程
    - 业务子进程：负责协议解析、诊断、报警、数据库、推送等
    - 业务子进程内部：epoll + 线程池（多 worker）处理 IO 事件（Reactor）

    协议（最小版）：
    - HTTP + JSON：
        POST /api/device/heartbeat
        POST /api/device/vibration
        GET  /api/devices
        GET  /api/alarms?limit=100
        GET  /api/stream?device_id=dev001   （SSE 长连接）
*/

#pragma once

#include "Business.h"
#include "Epoll.h"
#include "HttpParser.h"
#include "threadpool.h"

#include "hcsvdf/AlarmStore.h"
#include "hcsvdf/DeviceRegistry.h"
#include "hcsvdf/DiagnosisEngine.h"
#include "hcsvdf/SseHub.h"

#include "MysqlClient.h"
#include "json.h"

#include <map>
#include <cstdint>
#include <string>

using json = nlohmann::json;

class CHcSvdfBusiness : public CBusiness
{
public:
    explicit CHcSvdfBusiness(unsigned worker_count);
    virtual ~CHcSvdfBusiness();

    int BusinessProcess(CProcess *proc) override;

private:
    int Connected(CSocketBase *pClient);
    int Received(CSocketBase *pClient, const Buffer &data);
    int ThreadFunc();

    // HTTP 路由处理（返回：是否保持连接）
    bool HandleHttp(CSocketBase *pClient, const CHttpParser &parser);

    // HTTP 应答组装
    Buffer MakeJsonResponse(int http_code, const json &body, const char *content_type = "application/json; charset=utf-8");
    Buffer MakeTextResponse(int http_code, const std::string &text, const char *content_type = "text/plain; charset=utf-8");
    Buffer MakeSseHeaders();

    // 工具：毫秒时间戳
    static std::int64_t NowMs();

private:
    CEpoll m_epoll;
    ThreadPool m_pool;
    unsigned m_worker_count = 0;

    // 连接管理
    std::map<int, CSocketBase *> m_clients; // fd -> client
    std::map<int, Buffer> m_recv_buffers;   // fd -> 累积接收缓冲（解决粘包/半包）

    // 业务组件
    hcsvdf::DeviceRegistry m_registry;
    hcsvdf::DiagnosisEngine m_diag;
    hcsvdf::AlarmStore m_alarm_store;
    hcsvdf::SseHub m_sse;

    // DB
    CDatabaseClient *m_db = nullptr;

    // 配置（最小版：写死默认值，后续可读 config/server.json）
    std::int64_t m_device_timeout_ms = 3000; // 超过该时间未收到心跳/数据 -> Offline
};
