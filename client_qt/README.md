# HC-SVDF Qt 客户端（qmake）

本客户端已切换为 **qmake** 工程，入口文件：`hcsvdf_client_qt.pro`。

## 在 Qt Creator 中打开

1. 打开 Qt Creator
2. 选择 `Open File or Project`
3. 打开 `client_qt/hcsvdf_client_qt.pro`
4. 选择你本机可用的 Qt Kit（Qt5/Qt6 均可）
5. Build + Run

## 命令行构建（可选）

```bash
cd client_qt
qmake hcsvdf_client_qt.pro
make -j
```

## 连接服务端

客户端默认请求地址：`http://127.0.0.1:9527`（在 `MainWindow.h` 里可改）。
