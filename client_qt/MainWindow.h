/*
    主窗口（Qt Widgets）

    UI 结构（最小可运行版）：
    - 左侧：设备树（QTreeWidget）
    - 右侧：
        - 设备详情（QGroupBox + QLabel）
        - 视频占位（QFrame）
        - 实时曲线（WaveformWidget）
        - 报警列表（QTableWidget）

    网络交互：
    - 使用 QNetworkAccessManager 拉取：
        GET /api/devices   （定时轮询，用于在线状态与详情）
        GET /api/alarms    （定时轮询，用于报警列表）
    - 使用 SSE 长连接实时更新曲线：
        GET /api/stream?device_id=xxx
*/

#pragma once

#include "WaveformWidget.h"

#include <QMainWindow>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTimer>
#include <QTreeWidget>
#include <QTableWidget>
#include <QLabel>

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow() override;

private slots:
    void onDeviceSelectionChanged();
    void pollDevices();
    void pollAlarms();

    void onSseReadyRead();
    void onSseFinished();

private:
    void buildUi();
    void startSse(const QString &deviceId);
    void stopSse();

    void updateDevicesUi(const QByteArray &jsonBytes);
    void updateAlarmsUi(const QByteArray &jsonBytes);
    void handleSseEvent(const QString &eventName, const QByteArray &jsonBytes);

private:
    // 服务端地址（最小版：写死；后续可做配置界面或 ini）
    QString m_serverBase = "http://127.0.0.1:9527";

    QNetworkAccessManager m_net;
    QTimer m_devicesTimer;
    QTimer m_alarmsTimer;

    // SSE
    QNetworkReply *m_sseReply = nullptr;
    QByteArray m_sseBuffer;
    QString m_currentDeviceId;

    // UI
    QTreeWidget *m_deviceTree = nullptr;
    QLabel *m_detailDeviceId = nullptr;
    QLabel *m_detailState = nullptr;
    QLabel *m_detailFault = nullptr;
    QLabel *m_detailRms = nullptr;

    QWidget *m_videoPlaceholder = nullptr;
    WaveformWidget *m_waveform = nullptr;
    QTableWidget *m_alarmTable = nullptr;
};

