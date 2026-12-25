#include "MpxPlot.h"

#include <QMouseEvent>
#include <QPainter>
#include <algorithm>

#include "Tuner.h"

static const double TOP_KHZ = 73;

MpxPlot::MpxPlot(const Tuner &tuner, QWidget *parent) : QWidget(parent), tuner(tuner) {
    setMinimumHeight(150);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setToolTip(tr("0 dB is 75 kHz zwaai. Klik om de pieken vast te houden"));
    setAccessibleName(tr("MPX-spectrum"));
}

void MpxPlot::setMessage(const QString &text) {
    message = text;
    peaks.clear();
    update();
}

void MpxPlot::measured() {
    const auto &db = tuner.mpx.db;
    if (khz != tuner.khz || peaks.size() != db.size()) {     // Een andere zender: de pieken beginnen opnieuw
        khz = tuner.khz;
        peaks = db;
    }
    for (int i = 0; i < db.size(); i++) peaks[i] = std::max(peaks[i], db[i]);
    // De onderkant volgt de ruis, zoals op het display van de firmware
    QVector<double> sorted = db.mid(1);
    std::nth_element(sorted.begin(), sorted.begin() + sorted.size() / 10, sorted.end());
    const double floor = sorted[sorted.size() / 10] - 3;
    const int wanted = std::clamp(int(-floor + 3) / 4 * 4, 20, 80);
    if (wanted > range || (wanted < range && -floor < range - 7)) {
        if (++votes >= 5) {                                  // Een halve seconde lang
            range = wanted;
            votes = 0;
        }
    } else {
        votes = 0;
    }
    update();
}

void MpxPlot::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) return;
    hold = !hold;
    peaks = tuner.mpx.db;
    update();
}

void MpxPlot::paintEvent(QPaintEvent *) {
    const QColor text(0xa2, 0xac, 0xba), grid(0x2a, 0x30, 0x39), marker(0x5a, 0x66, 0x78);
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), Qt::black);
    p.setPen(text);
    const auto &mpx = tuner.mpx;
    if (mpx.db.isEmpty()) {
        p.drawText(rect(), Qt::AlignCenter, message);
        return;
    }
    const QRectF area(38, 26, width() - 50, height() - 48);
    const auto x = [&](double khz) { return area.left() + khz / TOP_KHZ * area.width(); };
    const auto y = [&](double db) { return area.top() - std::clamp(db, -double(range), 0.) / range * area.height(); };

    for (int i = 0; i <= 4; i++) {
        const double db = -range * i / 4.;
        p.setPen(grid);
        p.drawLine(QPointF(area.left(), y(db)), QPointF(area.right(), y(db)));
        p.setPen(text);
        p.drawText(QRectF(0, y(db) - 8, 33, 16), Qt::AlignRight | Qt::AlignVCenter, QString::number(db));
    }
    const auto label = [&](double khz, const QString &name) {
        p.setPen(text);
        p.drawText(QRectF(x(khz) - 35, area.bottom() + 2, 70, 18), Qt::AlignCenter, name);
    };
    const QList<double> lines = mpx.polar ? QList<double>{31.25, 57} : QList<double>{19, 38, 57};
    for (double khz : lines) {
        p.setPen(QPen(marker, 1, Qt::DashLine));
        p.drawLine(QPointF(x(khz), area.top()), QPointF(x(khz), area.bottom()));
        label(khz, locale().toString(khz));
    }
    label(0, "0");
    p.drawText(QRectF(area.right() - 60, area.bottom() + 2, 68, 18), Qt::AlignRight | Qt::AlignVCenter, tr("73 kHz"));

    const auto curve = [&](const QVector<double> &db) {
        QPolygonF line;
        for (int i = 0; i < db.size(); i++) line << QPointF(x(i * mpx.binKHz), y(db[i]));
        return line;
    };
    p.save();
    p.setClipRect(area.adjusted(0, -1, 0, 1));
    const QPolygonF line = curve(mpx.db);
    QPolygonF fill = line;
    fill << QPointF(line.last().x(), area.bottom()) << QPointF(line.first().x(), area.bottom());
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 0, 60));
    p.drawPolygon(fill);
    p.setBrush(Qt::NoBrush);
    if (hold && peaks.size() == mpx.db.size()) {
        p.setPen(QPen(QColor(0xff, 0x60, 0x50), 1));
        p.drawPolyline(curve(peaks));
    }
    p.setPen(QPen(Qt::yellow, 1.5));
    p.drawPolyline(line);
    p.restore();

    const auto number = [this](double value) { return locale().toString(value, 'f', 1); };
    const QString values = tr("%1 %2 kHz   ·   RDS %3 kHz   ·   MPX-vermogen %4 dBr")
        .arg(mpx.polar ? tr("Hulpdraaggolf") : tr("Piloot"), number(mpx.pilot), number(mpx.rds), (mpx.power >= 0 ? "+" : "") + number(mpx.power));
    p.setPen(Qt::white);
    p.drawText(QRectF(area.left(), 2, area.width(), 20), Qt::AlignLeft | Qt::AlignVCenter, values);
    if (hold) {
        p.setPen(QColor(0xff, 0x60, 0x50));
        p.drawText(QRectF(area.left(), 2, area.width(), 20), Qt::AlignRight | Qt::AlignVCenter, tr("Pieken"));
    }
}
