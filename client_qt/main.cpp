/*
    HC-SVDF Qt 客户端（Qt Widgets）

    目标（最小可运行版）：
    - 展示设备树（在线/离线）
    - 展示设备详情（最后诊断、RMS 等）
    - 展示报警列表（从服务端查询）
    - 展示实时曲线（通过 SSE 推送实时更新）
    - 视频区域：占位即可（后续可替换为 RTSP/VLC）
*/

#include "MainWindow.h"

#include <QApplication>

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);

    MainWindow w;
    w.resize(1200, 800);
    w.show();

    return app.exec();
}

