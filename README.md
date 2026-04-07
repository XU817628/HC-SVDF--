# HC-SVDF 面向产线的智能诊断管控平台（最小可运行版本）

这是一个用于求职/面试讲解的演示型项目，跑通完整链路：

设备数据接入（模拟边缘端） -> 智能诊断（简化逻辑） -> 触发报警（落盘 + MySQL） -> Qt 客户端展示（设备树/报警列表/实时曲线）

---

## 目录结构

- 服务端（基于“易播服务器”骨架重构）
  - epoll + Reactor
  - 多进程：主进程接入 / 子进程业务处理
  - 线程池：业务子进程多 worker
  - 日志子进程：本地 unix domain socket 收日志并落盘
  - MySQL ORM：报警记录写入数据库
- 边缘端模拟器
  - 多线程模拟多个设备
  - 周期心跳 + 振动数据上传（支持故障注入）
- Qt 客户端（Qt Widgets）
  - 设备树（在线/离线）
  - 设备详情（最后诊断状态、RMS）
  - 报警列表（轮询查询）
  - 实时曲线（SSE 推送）
  - 视频区域占位（后续可替换为 RTSP/VLC）

---

## 协议（HTTP + JSON + SSE）

- 设备心跳
  - `POST /api/device/heartbeat`
  - Body: `{"device_id":"dev1000"}`
- 振动数据
  - `POST /api/device/vibration`
  - Body: `{"device_id":"dev1000","ts_ms":1710000000000,"samples":[0.1,0.2,...]}`
- 客户端查询
  - `GET /api/devices`
  - `GET /api/alarms?limit=100`
- 实时推送（SSE）
  - `GET /api/stream?device_id=dev1000`
  - event: `vibration`（推送 rms） / `alarm` / `hello`

---

## 依赖

服务端/模拟器：
- Linux（需要 fork/epoll/socketpair/sendmsg/recvmsg）
- g++ / clang + cmake
- MySQL client 开发库（libmysqlclient）

Qt 客户端：
- Qt 5 或 Qt 6（Widgets + Network）

---

## 编译

### 1) MySQL 初始化

先创建数据库（表会由服务端启动时自动建）：

- 参考脚本：[init.sql](file:///e:/STUDY/Work_C/AI_TraeProjects/EPlayer_rebuild/sql/init.sql)

### 2) 服务端 + 边缘端模拟器

```bash
mkdir -p build
cd build
cmake ..
make -j
```

生成：
- `bin/hcsvdf_server`：服务端
- `bin/edge_sim`：边缘端模拟器（可通过 `-DBUILD_EDGE_SIM=OFF` 关闭编译）

### 3) Qt 客户端（qmake）

Qt 客户端已切换为 qmake 工程（推荐直接用 Qt Creator 打开 `client_qt/hcsvdf_client_qt.pro`）。

命令行方式：

```bash
cd client_qt
qmake hcsvdf_client_qt.pro
make -j
```

---

## 运行演示流程

1) 配置服务端（可选）
- 默认配置文件：[server.json](file:///e:/STUDY/Work_C/AI_TraeProjects/EPlayer_rebuild/config/server.json)

2) 启动服务端

```bash
./bin/hcsvdf_server
```

3) 启动模拟设备端（默认 2 个设备，8 秒后故障注入）

```bash
./bin/edge_sim --ip 127.0.0.1 --port 9527 --devices 2 --fault_after 8
```

4) 启动 Qt 客户端
- 选择某个设备后，会自动订阅 SSE 并绘制实时 RMS 曲线
- 故障注入触发后，报警列表出现新记录，设备详情显示故障类型
