#include "MainWindow.h"

#include <QBoxLayout>
#include <QFrame>
#include <QGroupBox>
#include <QHeaderView>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QNetworkRequest>
#include <QSplitter>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    buildUi();

    // 定时轮询（演示用：简单且稳定）
    connect(&m_devicesTimer, &QTimer::timeout, this, &MainWindow::pollDevices);
    connect(&m_alarmsTimer, &QTimer::timeout, this, &MainWindow::pollAlarms);
    m_devicesTimer.start(800);
    m_alarmsTimer.start(1200);

    // 初次拉取
    pollDevices();
    pollAlarms();
}

MainWindow::~MainWindow()
{
    stopSse();
}

void MainWindow::buildUi()
{
    auto *splitter = new QSplitter(this);
    splitter->setOrientation(Qt::Horizontal);

    // 左侧：设备树
    m_deviceTree = new QTreeWidget(splitter);
    m_deviceTree->setHeaderLabels(QStringList() << "Device" << "State");
    m_deviceTree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_deviceTree->header()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    connect(m_deviceTree, &QTreeWidget::itemSelectionChanged, this, &MainWindow::onDeviceSelectionChanged);

    // 右侧：详情 + 曲线 + 报警列表
    auto *right = new QWidget(splitter);
    auto *rightLayout = new QVBoxLayout(right);

    // 设备详情
    auto *detailBox = new QGroupBox("Device Detail", right);
    auto *detailLayout = new QGridLayout(detailBox);
    detailLayout->addWidget(new QLabel("Device ID:"), 0, 0);
    m_detailDeviceId = new QLabel("-", detailBox);
    detailLayout->addWidget(m_detailDeviceId, 0, 1);
    detailLayout->addWidget(new QLabel("State:"), 1, 0);
    m_detailState = new QLabel("-", detailBox);
    detailLayout->addWidget(m_detailState, 1, 1);
    detailLayout->addWidget(new QLabel("Fault Type:"), 2, 0);
    m_detailFault = new QLabel("-", detailBox);
    detailLayout->addWidget(m_detailFault, 2, 1);
    detailLayout->addWidget(new QLabel("RMS:"), 3, 0);
    m_detailRms = new QLabel("-", detailBox);
    detailLayout->addWidget(m_detailRms, 3, 1);
    rightLayout->addWidget(detailBox);

    // 视频占位（后续可替换为 RTSP/VLC 渲染窗口）
    auto *videoFrame = new QFrame(right);
    videoFrame->setFrameStyle(QFrame::Panel | QFrame::Sunken);
    videoFrame->setMinimumHeight(180);
    auto *videoLayout = new QVBoxLayout(videoFrame);
    auto *videoLabel = new QLabel("Video Placeholder (RTSP/VLC future)", videoFrame);
    videoLabel->setAlignment(Qt::AlignCenter);
    videoLayout->addWidget(videoLabel);
    m_videoPlaceholder = videoFrame;
    rightLayout->addWidget(videoFrame);

    // 实时曲线
    m_waveform = new WaveformWidget(right);
    rightLayout->addWidget(m_waveform);

    // 报警列表
    m_alarmTable = new QTableWidget(right);
    m_alarmTable->setColumnCount(6);
    m_alarmTable->setHorizontalHeaderLabels(QStringList() << "ID"
                                                          << "Device"
                                                          << "Time(ms)"
                                                          << "Level"
                                                          << "Fault"
                                                          << "RMS");
    m_alarmTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_alarmTable->verticalHeader()->setVisible(false);
    m_alarmTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    rightLayout->addWidget(m_alarmTable, 1);

    splitter->setStretchFactor(0, 0);
    splitter->setStretchFactor(1, 1);
    setCentralWidget(splitter);
}

void MainWindow::onDeviceSelectionChanged()
{
    auto items = m_deviceTree->selectedItems();
    if (items.isEmpty())
        return;

    QTreeWidgetItem *it = items.first();
    QString deviceId = it->data(0, Qt::UserRole).toString();
    if (deviceId.isEmpty())
        deviceId = it->text(0);

    if (deviceId == m_currentDeviceId)
        return;

    m_currentDeviceId = deviceId;
    m_detailDeviceId->setText(deviceId);
    m_waveform->clear();

    stopSse();
    startSse(deviceId);
}

void MainWindow::pollDevices()
{
    QNetworkRequest req(QUrl(m_serverBase + "/api/devices"));
    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        QByteArray data = reply->readAll();
        reply->deleteLater();
        updateDevicesUi(data);
    });
}

void MainWindow::pollAlarms()
{
    QNetworkRequest req(QUrl(m_serverBase + "/api/alarms?limit=100"));
    QNetworkReply *reply = m_net.get(req);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        QByteArray data = reply->readAll();
        reply->deleteLater();
        updateAlarmsUi(data);
    });
}

void MainWindow::startSse(const QString &deviceId)
{
    QNetworkRequest req(QUrl(m_serverBase + "/api/stream?device_id=" + deviceId));
    // SSE 不需要特殊 header，但服务端会返回 text/event-stream
    m_sseReply = m_net.get(req);
    m_sseBuffer.clear();

    connect(m_sseReply, &QIODevice::readyRead, this, &MainWindow::onSseReadyRead);
    connect(m_sseReply, &QNetworkReply::finished, this, &MainWindow::onSseFinished);
}

void MainWindow::stopSse()
{
    if (!m_sseReply)
        return;
    disconnect(m_sseReply, nullptr, this, nullptr);
    m_sseReply->abort();
    m_sseReply->deleteLater();
    m_sseReply = nullptr;
    m_sseBuffer.clear();
}

void MainWindow::onSseReadyRead()
{
    if (!m_sseReply)
        return;

    m_sseBuffer += m_sseReply->readAll();

    // 最小版 SSE 解析器：
    // - 一条事件由若干行组成，以空行（\n\n）结束
    // - 我们只关心 event: 和 data:
    while (true)
    {
        int sep = m_sseBuffer.indexOf("\n\n");
        if (sep < 0)
            break;

        QByteArray block = m_sseBuffer.left(sep);
        m_sseBuffer = m_sseBuffer.mid(sep + 2);

        QString eventName;
        QByteArray dataLine;

        const QList<QByteArray> lines = block.split('\n');
        for (const QByteArray &ln : lines)
        {
            if (ln.startsWith("event:"))
            {
                eventName = QString::fromUtf8(ln.mid(6)).trimmed();
            }
            else if (ln.startsWith("data:"))
            {
                dataLine = ln.mid(5).trimmed();
            }
        }

        if (!eventName.isEmpty() && !dataLine.isEmpty())
        {
            handleSseEvent(eventName, dataLine);
        }
    }
}

void MainWindow::onSseFinished()
{
    // 连接断开：由轮询机制保证 UI 仍可工作；你也可以在这里做重连
    stopSse();
}

void MainWindow::updateDevicesUi(const QByteArray &jsonBytes)
{
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return;

    QJsonObject root = doc.object();
    QJsonArray devs = root.value("devices").toArray();

    // 先缓存当前选择
    QString selectedId = m_currentDeviceId;

    m_deviceTree->clear();
    for (const QJsonValue &v : devs)
    {
        QJsonObject o = v.toObject();
        QString id = o.value("device_id").toString();
        QString state = o.value("state").toString();

        auto *item = new QTreeWidgetItem(m_deviceTree);
        item->setText(0, id);
        item->setText(1, state);
        item->setData(0, Qt::UserRole, id);
        if (state == "online")
            item->setForeground(1, QBrush(QColor(0, 160, 0)));
        else
            item->setForeground(1, QBrush(QColor(200, 80, 80)));
    }
    m_deviceTree->expandAll();

    // 更新右侧详情（如果已选设备存在）
    if (!selectedId.isEmpty())
    {
        for (int i = 0; i < m_deviceTree->topLevelItemCount(); i++)
        {
            QTreeWidgetItem *it = m_deviceTree->topLevelItem(i);
            if (it->data(0, Qt::UserRole).toString() == selectedId)
            {
                m_deviceTree->setCurrentItem(it);

                // 同步详情：fault/rms 来自 diag
                QJsonObject diag = devs[i].toObject().value("diag").toObject();
                m_detailState->setText(it->text(1));
                m_detailFault->setText(diag.value("fault_type").toString());
                m_detailRms->setText(QString::number(diag.value("rms").toDouble(), 'f', 4));
                return;
            }
        }
    }
}

void MainWindow::updateAlarmsUi(const QByteArray &jsonBytes)
{
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return;

    QJsonObject root = doc.object();
    QJsonArray alarms = root.value("alarms").toArray();

    m_alarmTable->setRowCount(alarms.size());
    for (int i = 0; i < alarms.size(); i++)
    {
        QJsonObject a = alarms[i].toObject();
        m_alarmTable->setItem(i, 0, new QTableWidgetItem(QString::number(a.value("id").toDouble())));
        m_alarmTable->setItem(i, 1, new QTableWidgetItem(a.value("device_id").toString()));
        m_alarmTable->setItem(i, 2, new QTableWidgetItem(QString::number((qint64)a.value("ts_ms").toDouble())));
        m_alarmTable->setItem(i, 3, new QTableWidgetItem(a.value("level").toString()));
        m_alarmTable->setItem(i, 4, new QTableWidgetItem(a.value("fault_type").toString()));
        m_alarmTable->setItem(i, 5, new QTableWidgetItem(QString::number(a.value("rms").toDouble(), 'f', 4)));
    }
}

void MainWindow::handleSseEvent(const QString &eventName, const QByteArray &jsonBytes)
{
    QJsonParseError err;
    QJsonDocument doc = QJsonDocument::fromJson(jsonBytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject())
        return;

    QJsonObject o = doc.object();
    if (eventName == "vibration")
    {
        qint64 ts = (qint64)o.value("ts_ms").toDouble();
        double rms = o.value("rms").toDouble();
        m_waveform->addPoint(ts, rms);
        m_detailRms->setText(QString::number(rms, 'f', 4));
    }
    else if (eventName == "alarm")
    {
        // 报警发生时，右侧 detail 的故障类型同步更新
        m_detailFault->setText(o.value("fault_type").toString());
    }
    else if (eventName == "hello")
    {
        // 可选：用于调试 SSE 是否连通
    }
}

