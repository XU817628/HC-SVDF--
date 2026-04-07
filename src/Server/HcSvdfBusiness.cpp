#include "HcSvdfBusiness.h"

#include <arpa/inet.h>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <future>

CHcSvdfBusiness::CHcSvdfBusiness(unsigned worker_count) : CBusiness()
{
    m_worker_count = worker_count;
}

CHcSvdfBusiness::~CHcSvdfBusiness()
{
    // 释放 DB
    if (m_db)
    {
        CDatabaseClient *db = m_db;
        m_db = nullptr;
        db->Close();
        delete db;
    }

    // 释放所有连接
    m_epoll.Close();
    m_pool.Close();
    for (auto &kv : m_clients)
    {
        delete kv.second;
    }
    m_clients.clear();
    m_recv_buffers.clear();
}

int CHcSvdfBusiness::BusinessProcess(CProcess *proc)
{
    using namespace std::placeholders;
    int ret = 0;

    TRACEI("HC-SVDF business process start");

    // 0) 读取配置（最小版：有配置就读，缺失则走默认值）
    struct ServerConfig
    {
        std::string db_host = "127.0.0.1";
        std::string db_user = "root";
        std::string db_password = "root";
        std::string db_port = "3306";
        std::string db_name = "hcsvdf_demo";

        double rms_threshold = 1.2;
        std::int64_t device_timeout_ms = 3000;
        std::string snapshot_root = "./data/alarm_snapshots";
    };

    auto loadConfig = []() -> ServerConfig {
        ServerConfig cfg;
        std::ifstream in("./config/server.json");
        if (!in.is_open())
            return cfg;

        try
        {
            json j;
            in >> j;
            cfg.db_host = j.value("db_host", cfg.db_host);
            cfg.db_user = j.value("db_user", cfg.db_user);
            cfg.db_password = j.value("db_password", cfg.db_password);
            cfg.db_port = j.value("db_port", cfg.db_port);
            cfg.db_name = j.value("db_name", cfg.db_name);

            cfg.rms_threshold = j.value("rms_threshold", cfg.rms_threshold);
            cfg.device_timeout_ms = j.value("device_timeout_ms", cfg.device_timeout_ms);
            cfg.snapshot_root = j.value("snapshot_root", cfg.snapshot_root);
        }
        catch (...)
        {
            // 配置解析失败：忽略，继续使用默认值
        }
        return cfg;
    };

    ServerConfig cfg = loadConfig();
    m_device_timeout_ms = cfg.device_timeout_ms;

    // 1) 连接数据库
    m_db = new CMysqlClient();
    if (!m_db)
    {
        TRACEE("no more memory for db client");
        return -1;
    }
    KeyValue args;
    args["host"] = cfg.db_host.c_str();
    args["user"] = cfg.db_user.c_str();
    args["password"] = cfg.db_password.c_str();
    args["port"] = cfg.db_port.c_str();
    args["db"] = cfg.db_name.c_str();
    ret = m_db->Connect(args);
    ERR_RETURN(ret, -2);

    // 2) 初始化报警存储
    m_alarm_store.BindDb(m_db);
    m_alarm_store.SetSnapshotRoot(cfg.snapshot_root);
    ret = m_alarm_store.InitSchema();
    ERR_RETURN(ret, -3);

    // 3) 配置诊断阈值（演示用：后续可读配置）
    m_diag.SetRmsThreshold(cfg.rms_threshold);

    // 4) 设置回调函数
    ret = setConnectCallback(&CHcSvdfBusiness::Connected, this, _1);
    ERR_RETURN(ret, -4);
    ret = setRecvCallback(&CHcSvdfBusiness::Received, this, _1, _2);
    ERR_RETURN(ret, -5);

    // 5) 创建 epoll + 启动 worker
    ret = m_epoll.Create((int)m_worker_count);
    ERR_RETURN(ret, -6);

    m_pool.start(m_worker_count);
    for (unsigned i = 0; i < m_worker_count; i++)
    {
        std::future<int> res = m_pool.submitTask([this]()
                                                 { return ThreadFunc(); });
        (void)res;
    }

    // 6) 循环接收主进程分发的“已连接 socket fd”
    int sock = 0;
    sockaddr_in addrin;
    while (m_epoll != -1)
    {
        ret = proc->RecvSocket(sock, &addrin);
        if (ret < 0)
            break;
        if (sock < 0)
            break;

        CSocketBase *pClient = new CSocket(sock);
        if (!pClient)
            continue;

        // 让 CSocketBase 记录远端地址（便于设备台账展示）
        ret = pClient->Init(CSockParam(&addrin, SOCK_ISIP));
        if (ret != 0)
        {
            delete pClient;
            continue;
        }

        m_clients[sock] = pClient;
        m_recv_buffers[sock] = Buffer();

        ret = m_epoll.Add(sock, EPollData((void *)pClient));
        if (m_connectedCallback)
            (*m_connectedCallback)(pClient);
        WARN_CONTINUE(ret);
    }

    TRACEI("HC-SVDF business process exit");
    return 0;
}

int CHcSvdfBusiness::Connected(CSocketBase *pClient)
{
    sockaddr_in *paddr = *pClient;
    TRACEI("client connected addr %s port:%d", inet_ntoa(paddr->sin_addr), (short)paddr->sin_port);
    return 0;
}

int CHcSvdfBusiness::Received(CSocketBase *pClient, const Buffer &data)
{
    const int fd = (int)(*pClient);
    Buffer &acc = m_recv_buffers[fd];
    acc += data;

    // 可能存在“一个 TCP 包里带多个 HTTP 请求”，这里用循环消费
    while (acc.size() > 0)
    {
        CHttpParser parser;
        size_t used = parser.Parser(acc);

        if (used == 0)
        {
            // 0x7F：我们的包装层用它表示“HTTP 消息未完整”，等待后续数据
            if (parser.Errno() == 0x7F)
                break;

            // 其他错误：直接返回 400 并关闭连接
            Buffer resp = MakeTextResponse(400, "Bad Request");
            pClient->Send(resp);
            return -1;
        }

        // 从累积缓冲中移除已消费的部分
        Buffer remaining;
        if (used < acc.size())
        {
            remaining = Buffer((const char *)acc + used, acc.size() - used);
        }
        acc = remaining;

        bool keep = HandleHttp(pClient, parser);
        if (!keep)
        {
            // 普通 HTTP：一次请求一次响应，关闭连接（最小版简单处理）
            return 0;
        }
        // SSE：保持连接，继续等待（通常客户端不会继续发送数据）
        break;
    }

    return 0;
}

bool CHcSvdfBusiness::HandleHttp(CSocketBase *pClient, const CHttpParser &parser)
{
    // UrlParser 需要完整 URL，这里补一个 host
    UrlParser url("http://127.0.0.1" + parser.Url());
    if (url.Parser() != 0)
    {
        Buffer resp = MakeTextResponse(400, "Bad URL");
        pClient->Send(resp);
        return false;
    }

    const Buffer uri = url.Uri(); // 不含查询参数，如 "api/devices"
    const int fd = (int)(*pClient);
    const std::int64_t now_ms = NowMs();

    // ------------------------
    // SSE：GET /api/stream?device_id=xxx
    // ------------------------
    if (parser.Method() == HTTP_GET && uri == "api/stream")
    {
        Buffer dev = url["device_id"];
        if (dev.size() == 0)
        {
            Buffer resp = MakeTextResponse(400, "missing device_id");
            pClient->Send(resp);
            return false;
        }

        // 发送 SSE headers（并保持连接）
        Buffer hdr = MakeSseHeaders();
        pClient->Send(hdr);

        // 注册订阅
        m_sse.Add((const char *)dev, pClient);

        // 发送一个 hello 事件，便于客户端确认连接成功
        json hello;
        hello["device_id"] = (const char *)dev;
        hello["ts_ms"] = now_ms;
        m_sse.Publish((const char *)dev, "hello", hello.dump());

        TRACEI("sse subscribed fd=%d device_id=%s", fd, (const char *)dev);
        return true; // keep connection
    }

    // ------------------------
    // 设备心跳：POST /api/device/heartbeat
    // body: {"device_id":"dev001"}
    // ------------------------
    if (parser.Method() == HTTP_POST && uri == "api/device/heartbeat")
    {
        json body;
        try
        {
            body = json::parse((const char *)parser.Body());
        }
        catch (...)
        {
            Buffer resp = MakeTextResponse(400, "invalid json");
            pClient->Send(resp);
            return false;
        }

        std::string device_id = body.value("device_id", "");
        if (device_id.empty())
        {
            Buffer resp = MakeTextResponse(400, "missing device_id");
            pClient->Send(resp);
            return false;
        }

        // 取远端地址
        sockaddr_in *paddr = *pClient;
        std::string ip = inet_ntoa(paddr->sin_addr);
        int port = ntohs(paddr->sin_port);

        m_registry.Touch(device_id, ip, port, now_ms);

        json resp_body;
        resp_body["code"] = 0;
        resp_body["message"] = "ok";
        resp_body["device_id"] = device_id;
        resp_body["ts_ms"] = now_ms;
        pClient->Send(MakeJsonResponse(200, resp_body));
        return false;
    }

    // ------------------------
    // 设备振动数据：POST /api/device/vibration
    // body: {"device_id":"dev001","ts_ms":123,"samples":[...]}
    // ------------------------
    if (parser.Method() == HTTP_POST && uri == "api/device/vibration")
    {
        json body;
        try
        {
            body = json::parse((const char *)parser.Body());
        }
        catch (...)
        {
            pClient->Send(MakeTextResponse(400, "invalid json"));
            return false;
        }

        hcsvdf::VibrationFrame frame;
        frame.device_id = body.value("device_id", "");
        frame.ts_ms = body.value("ts_ms", now_ms);
        if (frame.device_id.empty())
        {
            pClient->Send(MakeTextResponse(400, "missing device_id"));
            return false;
        }

        try
        {
            for (auto &v : body["samples"])
            {
                frame.samples.push_back(v.get<double>());
            }
        }
        catch (...)
        {
            pClient->Send(MakeTextResponse(400, "invalid samples"));
            return false;
        }

        // 更新台账（有数据也认为在线）
        sockaddr_in *paddr = *pClient;
        std::string ip = inet_ntoa(paddr->sin_addr);
        int port = ntohs(paddr->sin_port);
        m_registry.Touch(frame.device_id, ip, port, now_ms);

        // 诊断
        hcsvdf::DiagnosisResult diag = m_diag.Diagnose(frame);
        m_registry.UpdateDiagnosis(frame.device_id, diag);

        // 推送 SSE：实时振动点（为了带宽简单，只推 rms）
        json vib_evt;
        vib_evt["device_id"] = frame.device_id;
        vib_evt["ts_ms"] = frame.ts_ms;
        vib_evt["rms"] = diag.rms;
        m_sse.Publish(frame.device_id, "vibration", vib_evt.dump());

        // 异常 -> 生成报警
        if (diag.abnormal)
        {
            hcsvdf::AlarmRecord alarm;
            alarm.device_id = frame.device_id;
            alarm.ts_ms = diag.ts_ms;
            alarm.level = "ALARM";
            alarm.fault_type = diag.fault_type;
            alarm.rms = diag.rms;

            int sret = m_alarm_store.SaveAlarm(alarm, frame);
            if (sret != 0)
            {
                TRACEW("save alarm failed ret=%d device_id=%s", sret, frame.device_id.c_str());
            }

            json alarm_evt;
            alarm_evt["device_id"] = alarm.device_id;
            alarm_evt["ts_ms"] = alarm.ts_ms;
            alarm_evt["level"] = alarm.level;
            alarm_evt["fault_type"] = alarm.fault_type;
            alarm_evt["rms"] = alarm.rms;
            m_sse.Publish(alarm.device_id, "alarm", alarm_evt.dump());
        }

        json resp_body;
        resp_body["code"] = 0;
        resp_body["message"] = "ok";
        resp_body["device_id"] = frame.device_id;
        resp_body["diag"] = {
            {"abnormal", diag.abnormal},
            {"fault_type", diag.fault_type},
            {"rms", diag.rms},
            {"ts_ms", diag.ts_ms},
        };
        pClient->Send(MakeJsonResponse(200, resp_body));
        return false;
    }

    // ------------------------
    // 客户端查询：GET /api/devices
    // ------------------------
    if (parser.Method() == HTTP_GET && uri == "api/devices")
    {
        auto list = m_registry.Snapshot(now_ms, m_device_timeout_ms);
        json arr = json::array();
        for (auto &d : list)
        {
            json one;
            one["device_id"] = d.device_id;
            one["ip"] = d.remote_ip;
            one["port"] = d.remote_port;
            one["last_seen_ms"] = d.last_seen_ms;
            one["state"] = (d.state == hcsvdf::DeviceState::Online) ? "online" : "offline";
            one["diag"] = {
                {"abnormal", d.last_diag.abnormal},
                {"fault_type", d.last_diag.fault_type},
                {"rms", d.last_diag.rms},
                {"ts_ms", d.last_diag.ts_ms},
            };
            arr.push_back(one);
        }

        json resp_body;
        resp_body["code"] = 0;
        resp_body["devices"] = arr;
        pClient->Send(MakeJsonResponse(200, resp_body));
        return false;
    }

    // ------------------------
    // 客户端查询：GET /api/alarms?limit=100
    // ------------------------
    if (parser.Method() == HTTP_GET && uri == "api/alarms")
    {
        int limit = 100;
        Buffer q = url["limit"];
        if (q.size() > 0)
        {
            limit = std::atoi((const char *)q);
        }

        std::vector<hcsvdf::AlarmRecord> alarms;
        int qret = m_alarm_store.QueryLatest(limit, alarms);
        if (qret != 0)
        {
            json resp_body;
            resp_body["code"] = -1;
            resp_body["message"] = "db query failed";
            pClient->Send(MakeJsonResponse(500, resp_body));
            return false;
        }

        json arr = json::array();
        for (auto &a : alarms)
        {
            json one;
            one["id"] = a.id;
            one["device_id"] = a.device_id;
            one["ts_ms"] = a.ts_ms;
            one["level"] = a.level;
            one["fault_type"] = a.fault_type;
            one["rms"] = a.rms;
            one["snapshot_path"] = a.snapshot_path;
            arr.push_back(one);
        }

        json resp_body;
        resp_body["code"] = 0;
        resp_body["alarms"] = arr;
        pClient->Send(MakeJsonResponse(200, resp_body));
        return false;
    }

    // 其他路径：404
    pClient->Send(MakeTextResponse(404, "Not Found"));
    return false;
}

Buffer CHcSvdfBusiness::MakeJsonResponse(int http_code, const json &body, const char *content_type)
{
    std::string payload = body.dump();
    char lenbuf[32] = {0};
    std::snprintf(lenbuf, sizeof(lenbuf), "%zu", payload.size());

    Buffer resp;
    if (http_code == 200)
        resp = "HTTP/1.1 200 OK\r\n";
    else if (http_code == 400)
        resp = "HTTP/1.1 400 Bad Request\r\n";
    else if (http_code == 404)
        resp = "HTTP/1.1 404 Not Found\r\n";
    else
        resp = "HTTP/1.1 500 Internal Server Error\r\n";

    resp += Buffer("Content-Type: ") + content_type + "\r\n";
    resp += Buffer("Content-Length: ") + lenbuf + "\r\n";
    resp += "Connection: close\r\n";
    resp += "\r\n";
    resp += payload.c_str();
    return resp;
}

Buffer CHcSvdfBusiness::MakeTextResponse(int http_code, const std::string &text, const char *content_type)
{
    json body;
    body["code"] = (http_code == 200) ? 0 : -1;
    body["message"] = text;
    return MakeJsonResponse(http_code, body, content_type);
}

Buffer CHcSvdfBusiness::MakeSseHeaders()
{
    Buffer resp = "HTTP/1.1 200 OK\r\n";
    resp += "Content-Type: text/event-stream\r\n";
    resp += "Cache-Control: no-cache\r\n";
    resp += "Connection: keep-alive\r\n";
    resp += "\r\n";
    return resp;
}

std::int64_t CHcSvdfBusiness::NowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

int CHcSvdfBusiness::ThreadFunc()
{
    EPEvents events(EVENT_SIZE);
    while ((m_epoll != -1))
    {
        ssize_t n = m_epoll.WaitEvents(events);
        if (n < 0)
            break;
        if (n == 0)
            continue;

        for (ssize_t i = 0; i < n; i++)
        {
            if (events[i].events & EPOLLERR)
                continue;
            if (!(events[i].events & EPOLLIN))
                continue;

            CSocketBase *pClient = (CSocketBase *)events[i].data.ptr;
            if (!pClient)
                continue;

            Buffer data;
            int ret = pClient->Recv(data);
            if (ret <= 0)
            {
                // 连接关闭/异常：清理资源
                int fd = (int)(*pClient);
                TRACEW("client disconnected fd=%d ret=%d", fd, ret);
                m_sse.Remove(fd);
                m_epoll.Del(*pClient);
                m_recv_buffers.erase(fd);
                auto it = m_clients.find(fd);
                if (it != m_clients.end())
                {
                    delete it->second;
                    m_clients.erase(it);
                }
                continue;
            }

            if (m_recvCallback)
                (*m_recvCallback)(pClient, data);
        }
    }
    return 0;
}
