/*
    实时曲线绘制控件（Qt Widgets）

    设计说明：
    - 为避免引入 Qt Charts 额外依赖，最小版用 QPainter 手绘折线图；
    - 输入数据为服务端推送的 RMS（演示用），也可替换为原始振动点或频谱等。
*/

#pragma once

#include <QWidget>
#include <QVector>

class WaveformWidget : public QWidget
{
    Q_OBJECT
public:
    explicit WaveformWidget(QWidget *parent = nullptr);

    // 添加一个点（ts_ms, value），并触发刷新
    void addPoint(qint64 tsMs, double value);

    // 清空曲线（切换设备时调用）
    void clear();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    struct Point
    {
        qint64 tsMs = 0;
        double value = 0.0;
    };

    QVector<Point> m_points;
    int m_maxPoints = 200;
};

