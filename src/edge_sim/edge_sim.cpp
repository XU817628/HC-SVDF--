/*
    边缘端模拟器（最小可运行版）

    目标：
    - 模拟“多个设备端”并发连接服务端
    - 周期性发送：
        1) 心跳：POST /api/device/heartbeat
        2) 振动数据：POST /api/device/vibration
    - 支持“故障注入”：
        - 运行一段时间后提升振动幅值，使 RMS 超过服务端阈值，触发报警链路

    说明：
    - 为了便于调试，协议采用 HTTP + JSON；
    - 服务端最小版采用 Connection: close，因此模拟器每次请求新建 TCP 连接。
*/

#include <arpa/inet.h>
#include <netinet/in.h>
#include <sys/socket.h>
#include <unistd.h>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>
#include <thread>
#include <vector>

static std::int64_t NowMs()
{
    using namespace std::chrono;
    return duration_cast<milliseconds>(system_clock::now().time_since_epoch()).count();
}

static int TcpConnect(const std::string &ip, int port)
{
    int fd = ::socket(AF_INET, SOCK_STREAM, 0);
    if (fd < 0)
        return -1;

    sockaddr_in addr;
    std::memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons((uint16_t)port);
    if (::inet_pton(AF_INET, ip.c_str(), &addr.sin_addr) != 1)
    {
        ::close(fd);
        return -2;
    }

    if (::connect(fd, (sockaddr *)&addr, sizeof(addr)) != 0)
    {
        ::close(fd);
        return -3;
    }
    return fd;
}

static int HttpPostJson(const std::string &ip, int port, const std::string &path, const std::string &json_body)
{
    int fd = TcpConnect(ip, port);
    if (fd < 0)
        return -1;

    std::string req;
    req += "POST " + path + " HTTP/1.1\r\n";
    req += "Host: " + ip + "\r\n";
    req += "Content-Type: application/json\r\n";
    req += "Connection: close\r\n";
    req += "Content-Length: " + std::to_string(json_body.size()) + "\r\n";
    req += "\r\n";
    req += json_body;

    const char *p = req.c_str();
    std::size_t left = req.size();
    while (left > 0)
    {
        ssize_t n = ::send(fd, p, left, 0);
        if (n <= 0)
        {
            ::close(fd);
            return -2;
        }
        p += n;
        left -= (std::size_t)n;
    }

    // 读到服务端关闭连接为止（忽略内容，便于兼容）
    char buf[1024];
    while (true)
    {
        ssize_t n = ::recv(fd, buf, sizeof(buf), 0);
        if (n <= 0)
            break;
    }
    ::close(fd);
    return 0;
}

static std::string JsonEscape(const std::string &s)
{
    // 最小版 escape：只处理 \ 和 "
    std::string out;
    out.reserve(s.size() + 8);
    for (char c : s)
    {
        if (c == '\\' || c == '"')
            out.push_back('\\');
        out.push_back(c);
    }
    return out;
}

static std::string BuildHeartbeat(const std::string &device_id)
{
    return std::string("{\"device_id\":\"") + JsonEscape(device_id) + "\"}";
}

static std::string BuildVibration(const std::string &device_id, std::int64_t ts_ms, const std::vector<double> &samples)
{
    std::string out;
    out.reserve(128 + samples.size() * 12);
    out += "{\"device_id\":\"";
    out += JsonEscape(device_id);
    out += "\",\"ts_ms\":";
    out += std::to_string(ts_ms);
    out += ",\"samples\":[";
    for (std::size_t i = 0; i < samples.size(); i++)
    {
        char tmp[32];
        std::snprintf(tmp, sizeof(tmp), "%.6f", samples[i]);
        out += tmp;
        if (i + 1 < samples.size())
            out += ",";
    }
    out += "]}";
    return out;
}

struct SimConfig
{
    std::string server_ip = "127.0.0.1";
    int server_port = 9527;

    int device_count = 2;
    int heartbeat_ms = 1000;
    int vibration_ms = 200;
    int samples_per_frame = 128;

    // 故障注入：多少秒后开始“高幅值”
    int fault_after_s = 8;
};

static void DeviceThread(SimConfig cfg, int index)
{
    std::string device_id = "dev" + std::to_string(1000 + index);
    std::int64_t start = NowMs();

    std::int64_t next_hb = 0;
    std::int64_t next_vib = 0;

    while (true)
    {
        std::int64_t now = NowMs();
        if (next_hb == 0)
            next_hb = now;
        if (next_vib == 0)
            next_vib = now;

        if (now >= next_hb)
        {
            std::string body = BuildHeartbeat(device_id);
            HttpPostJson(cfg.server_ip, cfg.server_port, "/api/device/heartbeat", body);
            next_hb += cfg.heartbeat_ms;
        }

        if (now >= next_vib)
        {
            double t = (double)(now - start) / 1000.0;
            bool fault = (t >= (double)cfg.fault_after_s);

            // 正常：小幅正弦 + 微弱噪声；故障：幅值提高，确保 RMS 超阈值
            double amp = fault ? 3.0 : 0.6;
            std::vector<double> samples;
            samples.reserve((std::size_t)cfg.samples_per_frame);
            for (int i = 0; i < cfg.samples_per_frame; i++)
            {
                double x = amp * std::sin(2.0 * 3.1415926 * 30.0 * (t + i * 0.001));
                double noise = 0.05 * std::sin(2.0 * 3.1415926 * 7.0 * (t + i * 0.003));
                samples.push_back(x + noise);
            }

            std::string body = BuildVibration(device_id, now, samples);
            HttpPostJson(cfg.server_ip, cfg.server_port, "/api/device/vibration", body);
            next_vib += cfg.vibration_ms;
        }

        // 轻微休眠，避免 busy loop
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
}

int main(int argc, char **argv)
{
    SimConfig cfg;

    // 最小版参数解析（够用即可）
    for (int i = 1; i < argc; i++)
    {
        if (std::strcmp(argv[i], "--ip") == 0 && i + 1 < argc)
            cfg.server_ip = argv[++i];
        else if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc)
            cfg.server_port = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--devices") == 0 && i + 1 < argc)
            cfg.device_count = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--hb") == 0 && i + 1 < argc)
            cfg.heartbeat_ms = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--vib") == 0 && i + 1 < argc)
            cfg.vibration_ms = std::atoi(argv[++i]);
        else if (std::strcmp(argv[i], "--fault_after") == 0 && i + 1 < argc)
            cfg.fault_after_s = std::atoi(argv[++i]);
    }

    std::printf("[edge_sim] server=%s:%d devices=%d hb=%dms vib=%dms fault_after=%ds\n",
                cfg.server_ip.c_str(), cfg.server_port, cfg.device_count,
                cfg.heartbeat_ms, cfg.vibration_ms, cfg.fault_after_s);

    std::vector<std::thread> threads;
    for (int i = 0; i < cfg.device_count; i++)
    {
        threads.emplace_back(DeviceThread, cfg, i);
    }
    for (auto &t : threads)
    {
        t.join();
    }
    return 0;
}

