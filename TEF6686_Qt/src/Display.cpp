#include "Display.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QPainter>
#include <QPainterPath>
#include <QRegularExpression>
#include <QWheelEvent>
#include <QtEndian>
#include <algorithm>
#include <array>
#include <cmath>

#include "Tuner.h"

Display::Display(const Tuner &tuner, QWidget *parent) : QWidget(parent), tuner(tuner) {
    QSizePolicy policy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    policy.setHeightForWidth(true);
    setSizePolicy(policy);
    setAttribute(Qt::WA_OpaquePaintEvent);
    setAccessibleName(tr("Display van de tuner"));
    load();
    timer.start();
}

void Display::load() {
    QFile file(":/display-assets.json");
    if (!file.open(QIODevice::ReadOnly)) qFatal("display-assets.json ontbreekt");
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();

    // Lettertypes in het VLW-formaat: per teken de maten en daarna de dekking per pixel
    const QJsonObject fontData = root["fonts"].toObject();
    for (auto it = fontData.begin(); it != fontData.end(); ++it) {
        const QByteArray data = QByteArray::fromBase64(it.value().toString().toLatin1());
        const auto number = [&](int at) { return qFromBigEndian<qint32>(data.constData() + at); };
        Font font;
        const int count = number(0);
        font.ascent = number(16);
        font.space = (font.ascent + number(20)) * 2 / 7;
        int at = 24 + count * 28;
        for (int i = 0; i < count; i++) {
            const int head = 24 + i * 28;
            Glyph g{number(head + 8), number(head + 4), number(head + 12), number(head + 16), number(head + 20), {}};
            g.mask = data.mid(at, g.w * g.h);
            at += g.w * g.h;
            font.glyphs.insert(char32_t(number(head)), g);
        }
        fonts.insert(it.key(), font);
    }
    const QJsonObject iconData = root["icons"].toObject();
    for (auto it = iconData.begin(); it != iconData.end(); ++it) {
        const QJsonArray a = it.value().toArray();
        icons.insert(it.key(), {a[0].toInt(), a[1].toInt(), 0, 0, 0, QByteArray::fromBase64(a[2].toString().toLatin1())});
    }
    const QJsonObject colorData = root["colors"].toObject();
    static const QRegularExpression rgb("(\\d+),(\\d+),(\\d+)");
    for (auto it = colorData.begin(); it != colorData.end(); ++it) {
        const auto m = rgb.match(it.value().toString());
        colors.insert(it.key(), QColor(m.captured(1).toInt(), m.captured(2).toInt(), m.captured(3).toInt()));
    }
    const bool dutch = QLocale().language() == QLocale::Dutch;       // Zoals Language::use() hem zet
    for (const auto &type : root[dutch ? "ptyNl" : "pty"].toArray()) types << type.toString();
}

// Vergroot een masker met een vloeiende rand: tussen de pixels wordt een kromme getrokken (Catmull-Rom) en de overgang
// wordt daarna steiler gemaakt, zodat de rand scherp blijft. Rondom blijft een pixel ruimte.
QImage Display::enlarge(const QByteArray &mask, int w, int h, const QColor &color) const {
    const int W = (w + 2) * zoom, H = (h + 2) * zoom;
    QVector<std::array<float, 4>> curve(zoom);
    for (int i = 0; i < zoom; i++) {
        const float t = std::fmod((i + .5f) / zoom + .5f, 1.f), t2 = t * t, t3 = t2 * t;
        curve[i] = {-t / 2 + t2 - t3 / 2, 1 - 2.5f * t2 + 1.5f * t3, t / 2 + 2 * t2 - 1.5f * t3, (t3 - t2) / 2};
    }
    const auto first = [this](int i) { return int(std::floor((i + .5f) / zoom - .5f)) - 2; };
    QVector<float> rows(W * h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < W; x++) {
            float v = 0;
            for (int k = 0, at = first(x); k < 4; k++, at++)
                if (at >= 0 && at < w) v += uchar(mask[y * w + at]) * curve[x % zoom][k];
            rows[y * W + x] = v;
        }
    const float steep = std::clamp(zoom * .6f, 1.f, 3.f);
    QImage image(W, H, QImage::Format_ARGB32_Premultiplied);
    for (int y = 0; y < H; y++) {
        auto *out = reinterpret_cast<QRgb *>(image.scanLine(y));
        for (int x = 0; x < W; x++) {
            float v = 0;
            for (int k = 0, at = first(y); k < 4; k++, at++)
                if (at >= 0 && at < h) v += rows[at * W + x] * curve[y % zoom][k];
            const int alpha = std::clamp(int(std::lround((v - 112) * steep + 128)), 0, 255);
            out[x] = qPremultiply(qRgba(color.red(), color.green(), color.blue(), alpha));
        }
    }
    return image;
}

void Display::stamp(QPainter &p, const QString &key, const QByteArray &mask, int w, int h, int x, int y, const QColor &color) {
    const QString full = key + color.name();
    auto it = stamps.constFind(full);
    if (it == stamps.constEnd()) it = stamps.insert(full, enlarge(mask, w, h, color));
    p.drawImage(QRectF(x - 1, y - 1, w + 2, h + 2), *it);
}

void Display::icon(QPainter &p, const QString &name, int x, int y, const QColor &color) {
    const Glyph &g = icons[name];
    stamp(p, name, g.mask, g.w, g.h, x, y, color);
}

int Display::textWidth(const QString &text, const QString &name) const {
    const Font &font = *fonts.constFind(name);
    const auto all = text.toUcs4();
    int width = 0;
    for (qsizetype i = 0; i < all.size(); i++) {
        const auto g = font.glyphs.constFind(char32_t(all[i]));
        if (all[i] == ' ') width += font.space;
        else if (g == font.glyphs.constEnd()) width += font.space + 1;
        else width += (width == 0 && g->dx < 0 ? -g->dx : 0) + (i < all.size() - 1 ? g->advance : g->dx + g->w);
    }
    return width;
}

void Display::print(QPainter &p, const QString &text, double x, int y, const QString &name, const QColor &color, Align align) {
    const Font &font = *fonts.constFind(name);
    if (align == Right) x -= textWidth(text, name);
    if (align == Center) x -= textWidth(text, name) / 2;
    p.save();
    p.translate(x, 0);                                       // De lichtkrant schuift met delen van een pixel
    int at = 0;
    for (const auto code : text.toUcs4()) {
        const auto g = font.glyphs.constFind(char32_t(code));
        if (code == ' ' || g == font.glyphs.constEnd()) { at += font.space + (code == ' ' ? 0 : 1); continue; }
        if (g->w && g->h) stamp(p, name + '/' + QString::number(code), g->mask, g->w, g->h, at + g->dx, y + font.ascent - g->dy, color);
        at += g->advance;
    }
    p.restore();
}

static void roundRect(QPainter &p, double x, double y, double w, double h, const QColor &color, bool outline = false) {
    p.setPen(outline ? QPen(color, 1) : QPen(Qt::NoPen));
    p.setBrush(outline ? QBrush(Qt::NoBrush) : QBrush(color));
    if (outline) p.drawRoundedRect(QRectF(x + .5, y + .5, w - 1, h - 1), 1.5, 1.5);
    else p.drawRoundedRect(QRectF(x, y, w, h), 2, 2);
}

static void dot(QPainter &p, double x, double y, double r, const QColor &color) {
    p.setPen(Qt::NoPen);
    p.setBrush(color);
    p.drawEllipse(QPointF(x + .5, y + .5), r + .5, r + .5);
}

static void ring(QPainter &p, double x, double y, double r, double thick, const QColor &color) {
    p.setPen(QPen(color, thick));
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(QPointF(x, y), r, r);
}

void Display::box(QPainter &p, const QString &text, int x, int y, int w, int center, bool on) {
    roundRect(p, x, y, w, 18, colors[on ? "SecondaryColor" : "GreyoutColor"]);
    print(p, text, center, y + 2, "16", colors["BackgroundColor"], Center);
}

void Display::draw(QPainter &p) {
    const qint64 now = timer.elapsed();
    const int ticks = int(std::min<qint64>(10, (now - drawn) / 20));
    if (ticks) drawn = now;
    const QColor W = colors["ActiveColor"], Y = colors["PrimaryColor"], G = colors["GreyoutColor"], B = colors["FrameColor"];
    const QColor red = colors["BarSignificantColor"], green = colors["BarInsignificantColor"];
    const auto fill = [&p](int x, int y, int w, int h, const QColor &color) { p.fillRect(QRect(x, y, w, h), color); };
    const auto shade = [&](int i, int from, int to) {        // Van groen naar rood
        return i < from ? green : i >= to ? red : QColor::fromHsv(120 - (i - from) * 120 / (to - from), 255, 255);
    };

    fill(0, 0, 320, 240, colors["BackgroundColor"]);
    static const int lines[][4] = {{0, 0, 320, 1}, {0, 239, 320, 1}, {0, 0, 1, 240}, {319, 0, 1, 240}, {0, 30, 320, 1},
        {0, 100, 320, 1}, {0, 160, 195, 1}, {0, 180, 320, 1}, {0, 217, 320, 1}, {30, 0, 1, 30}, {66, 0, 1, 30}, {105, 0, 1, 30},
        {162, 0, 1, 30}, {248, 0, 1, 30}, {195, 100, 1, 80}, {195, 144, 125, 1}, {210, 180, 1, 37}, {257, 144, 1, 36}};
    for (const auto &l : lines) fill(l[0], l[1], l[2], l[3], B);
    if (!tuner.on) {
        bars = peak = 0;
        print(p, message, 160, 56, "28", colors["SecondaryColor"], Center);
        return;
    }

    const auto &m = tuner.more;
    const bool full = tuner.hasMore, low = tuner.isAM(), air = tuner.isAir(), am = low || air;
    const bool known = tuner.mode != Tuner::Unknown;
    const int level = full ? m.level : int(std::lround(tuner.dbf * 10 - 108.75));
    const int usn = full ? m.usn : tuner.usn * 10, wam = full ? m.wam : tuner.wam * 10;
    const bool rds = !am && (full ? m.rds != 0 : tuner.rdsRecent());
    const QColor rdsColor = colors[rds ? "RDSColor" : "RDSDropoutColor"];
    const int offset = full ? m.offset : 0, edge = am ? 2 : 250;
    const bool muted = full ? m.muted != 0 : tuner.mute;
    const bool tuned = full && !muted && std::abs(offset) <= edge && (am || (usn < 250 && wam < 250));

    // Bovenste balk: afstemming, stereo, RDS, klok, bandbreedte, luidspreker, wifi
    const auto arrow = [&](int x, int tip, bool lit) {
        p.setPen(Qt::NoPen);
        p.setBrush(lit ? colors["SignificantColor"] : G);
        p.drawPolygon(QPolygonF({QPointF(x, 3), QPointF(tip, 15), QPointF(x, 27)}));
    };
    arrow(3, 12, offset > edge);
    arrow(27, 18, offset < -edge);
    dot(p, 15, 15, 3, tuned ? colors["InsignificantColor"] : G);
    if (tuner.mono) ring(p, 48.5, 16, 9.6, 2.1, colors["SecondaryColor"]);
    else for (double x : {42.9, 53.6}) ring(p, x, 16, 9.6, 2.1, tuner.stereo ? colors["StereoColor"] : G);
    icon(p, "RDSLogo", 68, 5, rds ? colors["RDSColor"] : G);

    const bool clock = tuner.clockKnown();
    const QDateTime time = clock ? tuner.clock() : QDateTime();
    const QString date = clock ? time.toString("dd-MM-yy") : QString("00-00-00");
    const int width = textWidth(date, "16"), left = 134 - width / 2;
    const QColor clockColor = !clock ? G : tuner.clockFresh && rds ? colors["RDSColor"] : colors["RDSDropoutColor"];
    if (clock) {
        print(p, time.toString("HH:mm"), left + width, 1, "16", clockColor, Right);
        print(p, date, 134, 15, "16", clockColor, Center);
    }
    ring(p, left + 5.5, 8.5, 4.8, 1.1, clockColor);
    p.drawPolyline(QPolygonF({QPointF(left + 5.5, 5.8), QPointF(left + 5.5, 8.7), QPointF(left + 7.6, 8.7)}));
    const bool autoBw = !full || m.bwSet == 0;
    print(p, QString::number(full ? m.bw : tuner.bw), 203, 4, "28", autoBw ? colors["BWAutoColor"] : Y, Right);
    print(p, "kHz", 246, 4, "28", W, Right);
    icon(p, "Speaker", 249, 4, muted || tuner.mute ? Y : G);
    icon(p, "WiFi4", 282, 3, G);
    icon(p, "WiFiX", 282, 3, red);

    // Frequentie
    const int mode = full ? m.mode : 0;                      // MAN, AUTO, MEM, BAND
    box(p, "MAN", 2, 36, 40, 22, mode == 0);
    box(p, mode == 3 ? "BAND" : "AUTO", 2, 58, 40, 22, mode == 1 || mode == 3);
    box(p, "MEM", 2, 80, 40, 22, mode == 2);
    const int khz = tuner.khz;
    print(p, air ? "VHF" : !am ? khz >= 65000 && khz <= 74000 ? "OIRT" : "FM" : khz < 300 ? "LW" : khz < 1800 ? "MW" : "SW", 70, 32, "16", Y);
    static const int marksFM[] = {222, 191, 144, 113}, marksAM[] = {222, 191, 159, 129};
    for (int i = 0; i < 4; i++) fill((am ? marksAM : marksFM)[i], 38, 15, 4, step == i + 1 ? colors["InsignificantColor"] : G);
    if (tuner.isFM() ? khz % 10 != 0 : air && tuner.canTuneFine()) print(p, tuner.frequencyText(), 244, 56, "48", colors["FreqColor"], Right);
    else print(p, tuner.frequencyText() + ' ', 264, 40, "freq", colors["FreqColor"], Right);
    print(p, low ? "kHz" : "MHz", 258, 76, "28", W);
    roundRect(p, 248, 36, 69, 18, colors[autoBw || am ? "SecondaryColor" : "GreyoutColor"]);
    print(p, am && known ? Tuner::modeName(tuner.mode) : am && !autoBw ? QString("AM") : QString("AUTO BW"), 282, 38, "16", colors["BackgroundColor"], Center);
    box(p, am ? "NR" : "iMS", 249, 57, 30, 265, !am && full && m.ims);
    box(p, am ? "CO" : "EQ", 287, 57, 30, 301, am ? wam > 0 : full && m.eq);

    // Signaalmeter: 87 streepjes
    print(p, "S", 7, 101, "16", W, Center);
    const int strength = std::clamp(am ? (level + 230) / 10 : level / 10 * 100 / 70, 0, 87);
    for (int i = 0; i < 87; i++) fill(16 + 2 * i, 105, 2, 6, i < strength ? shade(i, 21, 52) : G);
    fill(16, 114, 174, 1, W);
    const auto marks = [&](int y) {
        for (int i = 0; i < 84; i++)
            if (i > 54 ? (i - 53) % 10 == 0 : (i + 1) % 6 == 0) fill(22 + 2 * i, y, 2, 2, i > 54 ? red : green);
    };
    marks(112);
    struct Label { const char *text; int x; };
    for (const Label &l : {Label{"1", 21}, {"3", 41}, {"5", 61}, {"7", 81}, {"9", 101}, {"+10", 127}, {"+30", 160}}) print(p, l.text, l.x, 115, "16", W);

    // Modulatiemeter: FM de zwaai in 0,1 kHz, AM de modulatie in %
    double mod = full && !muted ? m.modulation : 0;
    if (!am && full) {                                       // De ruis eraf, zoals ShowModLevel()
        const double noise = m.cn >= 24 ? 0 : 1000 * std::pow((24 - std::max(m.cn, 0)) / 24., .6);
        mod = m.cn >= 3 && mod > noise ? std::sqrt(mod * mod - noise * noise) : 0;
    }
    bars = std::max(std::clamp(int(mod * 86 / (am ? 120 : 1000)), 0, 86), bars - 3 * ticks);
    if (bars > peak) { peak = bars; peakHeld = now; }
    else if (now - peakHeld >= 1000) peak = std::max(bars, peak - 3 * ticks);
    const QColor scale = full ? W : G;
    print(p, am ? QString("M") : QString(QChar(0x394)), 7, 128, "16", scale, Center);
    for (int i = 0; i < 87; i++) fill(16 + 2 * i, 133, 2, 6, i < bars ? am ? shade(i, 21, 51) : shade(i, 51, 64) : G);
    if (peak) fill(16 + 2 * peak, 133, 2, 6, mod > (am ? 80 : 750) ? colors["ModBarSignificantColor"] : Y);
    fill(16, 143, 174, 1, scale);
    if (am) {
        marks(141);
        for (const Label &l : {Label{"10", 24}, {"30", 54}, {"50", 84}, {"70", 114}, {"100", 160}}) print(p, l.text, l.x, 144, "16", scale);
    } else {
        for (int f = 5; f <= 95; f += 5) {
            const int x = 16 + 2 * (f * 86 / 100);
            fill(x, 141, 2, 2, !full ? G : f >= 75 ? red : colors["ModBarInsignificantColor"]);
            if (f % 15 == 0) print(p, QString::number(f), x + 1, 144, "16", scale, Center);
        }
    }

    // Sterkte en kwaliteit
    print(p, QString::number(level / 10), 280, 104, "48", colors["FreqColor"], Right);
    print(p, '.' + QString::number(std::abs(level % 10)), 285, 102, "28", colors["FreqColor"]);
    print(p, QString("dB") + QChar(0x3BC) + 'V', 316, 128, "16", W, Right);
    const auto percent = [am](int v) { return am ? QString("--") : QString::number(std::clamp(v * 99 / 1000, 0, 99)); };
    print(p, "SQ:", 197, 147, "16", W);
    print(p, !full || m.squelch <= 0 ? "--" : QString::number(m.squelch / 10), 223, 147, "16", Y);
    print(p, "CN:", 197, 165, "16", W);
    print(p, tuned && m.cn ? QString::number(m.cn) : "--", 234, 165, "16", Y, Right);
    print(p, "dB", 255, 165, "16", W, Right);
    print(p, "US:", 259, 147, "16", W);
    print(p, percent(usn), 299, 147, "16", Y, Right);
    print(p, "%", 316, 147, "16", W, Right);
    print(p, "MP:", 259, 165, "16", W);
    print(p, percent(wam), 299, 165, "16", Y, Right);
    print(p, "%", 316, 165, "16", W, Right);
    if (am) return;

    // RDS
    print(p, "PTY:", 3, 163, "16", W);
    if (!tuner.pi.isEmpty()) print(p, QString("%1/%2").arg(tuner.pty).arg(types.value(tuner.pty)), 34, 163, "16", rdsColor);
    print(p, "PS:", 3, 193, "16", W);
    p.save();
    p.setClipRect(36, 185, 150, 31);
    print(p, tuner.ps, 36, 189, "28", rdsColor);
    p.restore();
    print(p, "PI:", 212, 193, "16", W);
    if (!tuner.pi.isEmpty()) print(p, tuner.pi + (tuner.piSure ? "" : "?"), 275, 189, "28", rdsColor, Center);
    const int bad = full ? tuner.badSmooth / 10 : rds ? 0 : 4;
    static const int quality[][3] = {{205, 186, 26}, {199, 192, 20}, {193, 198, 14}, {187, 204, 8}};
    for (int i = 0; i < 4; i++)
        roundRect(p, quality[i][0], quality[i][1], 4, quality[i][2], i < bad ? G : colors[bad < 2 ? "RDSBarInsignificantColor" : "RDSBarSignificantColor"], i < bad);
    print(p, "RT:", 3, 221, "16", W);
    const QString text = tuner.radioText();
    p.save();
    p.setClipRect(36, 220, 275, 19);
    if (textWidth(text, "16") < 270) {
        print(p, text, 36, 222, "16", rdsColor);
    } else {                                                 // Lichtkrant: 1 pixel per 15 ms, aan het begin een seconde stil
        const QString loop = text + "       ";
        const int length = textWidth(loop, "16");
        const double x = std::max(0., std::floor((tuner.rtAt.elapsed() % (length * 15 + 1000) - 1000) / 15. * zoom) / zoom);
        print(p, loop, 36 - x, 222, "16", rdsColor);
        print(p, loop, 36 - x + length, 222, "16", rdsColor);
    }
    p.restore();
    dot(p, 314, 223, 2, tuner.ab == 0 ? colors["InsignificantColor"] : G);
    dot(p, 314, 234, 2, tuner.ab == 1 ? colors["InsignificantColor"] : G);
}

QImage Display::render(int pixelsPerPoint) {
    if (zoom != pixelsPerPoint) {                            // Andere maat: alle tekens opnieuw
        zoom = pixelsPerPoint;
        stamps.clear();
    }
    QImage image(320 * zoom, 240 * zoom, QImage::Format_RGB32);
    QPainter p(&image);
    p.setRenderHint(QPainter::Antialiasing);
    p.scale(zoom, zoom);
    draw(p);
    return image;
}

void Display::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), Qt::black);
    QSizeF size(320, 240);
    size.scale(this->size(), Qt::KeepAspectRatio);
    // Op hele beeldpunten tekenen en dan iets verkleinen, dat blijft scherp bij elke venstergrootte
    const int wanted = std::clamp(int(std::ceil(size.width() * devicePixelRatioF() / 320)), 1, 8);
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(QRectF(QPointF((width() - size.width()) / 2, (height() - size.height()) / 2), size), render(wanted));
}

void Display::wheelEvent(QWheelEvent *event) {
    wheelRest += event->angleDelta().y();
    if (std::abs(wheelRest) >= 120) {                        // Een klik van het muiswiel; een trackpad geeft kleine stukjes
        emit wheelStep(wheelRest > 0 ? 1 : -1);
        wheelRest = 0;
    }
    event->accept();
}
