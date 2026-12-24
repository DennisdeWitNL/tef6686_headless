#include "ScanPlot.h"

#include <QMouseEvent>
#include <QPainter>
#include <algorithm>
#include <cmath>

#include "Tuner.h"

ScanPlot::ScanPlot(const Tuner &tuner, QWidget *parent) : QWidget(parent), tuner(tuner) {
    setMinimumHeight(110);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setCursor(Qt::SizeHorCursor);
    setToolTip(tr("Klik of sleep om af te stemmen"));
    pace.setInterval(150);
    connect(&pace, &QTimer::timeout, this, &ScanPlot::sendTune);
    settle.setSingleShot(true);
    settle.setInterval(1500);
    connect(&settle, &QTimer::timeout, this, [this] { target = 0; update(); });
    setAccessibleName(tr("Signaalsterkte over de FM-band"));
}

void ScanPlot::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Qt::black);
    p.setPen(QColor(0xa2, 0xac, 0xba));
    const auto &scan = tuner.scan;
    if (scan.size() < 2 || scan.last().khz <= scan.first().khz) {
        p.drawText(rect(), Qt::AlignCenter, tr("Nog geen scan"));
        return;
    }
    const int first = scan.first().khz, last = scan.last().khz, bottom = height() - 22;
    int top = 70;
    for (const auto &point : scan) top = std::max(top, point.level);
    const auto x = [&](double khz) { return (khz - first) / (last - first) * width(); };
    const int span = last - first, grid = span <= 25000 ? 2000 : span <= 60000 ? 5000 : span <= 120000 ? 10000 : 25000;
    for (int f = (first / grid + 1) * grid; f < last; f += grid) {
        p.setPen(QColor(0x2a, 0x30, 0x39));
        p.drawLine(QPointF(x(f), 0), QPointF(x(f), bottom));
        p.setPen(QColor(0xa2, 0xac, 0xba));
        p.drawText(QRectF(x(f) - 30, bottom, 60, 20), Qt::AlignCenter, QString::number(f / 1000));
    }
    QPolygonF line;
    for (const auto &point : scan) line << QPointF(x(point.khz), bottom - 3. - point.level * (bottom - 10.) / top);
    p.setPen(QPen(Qt::yellow, 1.5));
    p.drawPolyline(line);
    if (!dragging && target == tuner.khz) target = 0;
    const int khz = target ? target : tuner.khz;
    if (khz >= first && khz <= last) {
        p.setPen(QPen(Qt::red, dragging ? 2 : 1));
        p.drawLine(QPointF(x(khz), 0), QPointF(x(khz), bottom));
    }
    if (dragging) {                                          // De frequentie naast de lijn, aan de kant met ruimte
        const bool left = x(khz) > width() - 90;
        const QRectF label(left ? x(khz) - 86 : x(khz) + 6, 4, 80, 20);
        p.fillRect(label, QColor(0, 0, 0, 200));
        p.setPen(Qt::white);
        p.drawText(label, Qt::AlignCenter, QString("%1 MHz").arg(khz / 1000., 0, 'f', 1));
    }
}

bool ScanPlot::hasScan() const {
    return tuner.on && tuner.scan.size() > 1 && tuner.scan.last().khz > tuner.scan.first().khz;
}

void ScanPlot::drag(double x) {
    const int first = tuner.scan.first().khz, last = tuner.scan.last().khz;
    const double khz = first + std::clamp(x / width(), 0., 1.) * (last - first);
    target = std::clamp(int(std::lround(khz / 100)) * 100, first, last);
    update();
}

void ScanPlot::sendTune() {
    if (!target || target == sent) return;
    sent = target;
    emit tune(target);
}

void ScanPlot::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton || !hasScan()) return;
    dragging = true;
    sent = 0;
    settle.stop();
    drag(event->position().x());
    sendTune();
    pace.start();
}

void ScanPlot::mouseMoveEvent(QMouseEvent *event) {
    if (dragging && hasScan()) drag(event->position().x());
}

void ScanPlot::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton || !dragging) return;
    dragging = false;
    pace.stop();
    if (hasScan()) sendTune();
    settle.start();
}
