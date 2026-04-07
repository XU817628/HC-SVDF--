#include "WaveformWidget.h"

#include <QPainter>
#include <QtMath>

WaveformWidget::WaveformWidget(QWidget *parent) : QWidget(parent)
{
    setMinimumHeight(220);
    setAutoFillBackground(true);
}

void WaveformWidget::addPoint(qint64 tsMs, double value)
{
    m_points.push_back(Point{tsMs, value});
    while (m_points.size() > m_maxPoints)
        m_points.pop_front();
    update();
}

void WaveformWidget::clear()
{
    m_points.clear();
    update();
}

void WaveformWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);

    // 背景
    p.fillRect(rect(), QColor(20, 20, 20));

    // 绘图区（留边距）
    const int left = 50;
    const int top = 15;
    const int right = 15;
    const int bottom = 30;
    QRect plot = rect().adjusted(left, top, -right, -bottom);

    // 坐标轴
    p.setPen(QPen(QColor(160, 160, 160), 1));
    p.drawRect(plot);

    if (m_points.isEmpty())
    {
        p.setPen(QColor(200, 200, 200));
        p.drawText(plot, Qt::AlignCenter, "No data");
        return;
    }

    // 计算 y 范围（自动缩放）
    double minV = m_points.first().value;
    double maxV = m_points.first().value;
    for (const auto &pt : m_points)
    {
        minV = qMin(minV, pt.value);
        maxV = qMax(maxV, pt.value);
    }
    if (qFuzzyCompare(minV, maxV))
    {
        minV -= 1.0;
        maxV += 1.0;
    }
    // 给一点余量
    const double pad = (maxV - minV) * 0.1;
    minV -= pad;
    maxV += pad;

    // y 轴刻度
    p.setPen(QColor(180, 180, 180));
    p.drawText(5, plot.top() + 10, QString::number(maxV, 'f', 2));
    p.drawText(5, plot.bottom(), QString::number(minV, 'f', 2));

    // 折线点映射
    QPolygonF poly;
    poly.reserve(m_points.size());
    for (int i = 0; i < m_points.size(); i++)
    {
        const double xRatio = (m_points.size() <= 1) ? 0.0 : (double)i / (double)(m_points.size() - 1);
        const double yRatio = (m_points[i].value - minV) / (maxV - minV);
        const double x = plot.left() + xRatio * plot.width();
        const double y = plot.bottom() - yRatio * plot.height();
        poly.append(QPointF(x, y));
    }

    // 绘制折线
    p.setPen(QPen(QColor(0, 220, 120), 2));
    p.drawPolyline(poly);

    // 最后一个点强调
    p.setBrush(QColor(255, 80, 80));
    p.setPen(Qt::NoPen);
    p.drawEllipse(poly.last(), 4, 4);
}

