#include "Screen.h"

#include <QKeyEvent>
#include <QPainter>
#include <algorithm>

static const int W = 320, H = 240;
static const float CURVE = 2.2f;                     // Hoe scherp de randen zijn na het vergroten

static int keyOf(int key) {
    switch (key) {
    case Qt::Key_B: return Screen::Band;
    case Qt::Key_M: return Screen::Mode;
    case Qt::Key_W: return Screen::Bandwidth;
    case Qt::Key_Return: case Qt::Key_Enter: case Qt::Key_Space: return Screen::Knob;
    }
    return 0;
}

Screen::Screen(QWidget *parent) : QWidget(parent), picture(W, H, QImage::Format_RGB16), ready(W, H, QImage::Format_RGB16) {
    setMinimumSize(W, H);
    setFocusPolicy(Qt::StrongFocus);
    setAccessibleName(tr("Scherm van de tuner"));
    rebuild.setSingleShot(true);
    rebuild.setInterval(300);
    connect(&rebuild, &QTimer::timeout, this, qOverload<>(&QWidget::update));
    pending.setSingleShot(true);
    pending.setInterval(300);
    connect(&pending, &QTimer::timeout, this, &Screen::publish);
    clear();
}

void Screen::publish() {
    pending.stop();
    for (int y = 0; y < H; y++) {
        if (!dirty[y]) continue;
        std::copy_n(picture.constScanLine(y), W * 2, ready.scanLine(y));
        stale[y] = true;
        dirty[y] = false;
    }
    update();
}

void Screen::finished() {
    marks = true;
    publish();
}

void Screen::clear() {
    if (!rebuild.isActive()) rebuild.start();
    picture.fill(Qt::black);
    std::fill(std::begin(dirty), std::end(dirty), true);
    std::fill(std::begin(table), std::end(table), quint16(0));
    light = 255;
    inverted = false;
    publish();
}

bool Screen::receive(const QByteArray &line) {
    const bool good = draw(line);
    if (!marks) publish();                                   // Oudere firmware: meteen
    else if (!pending.isActive()) pending.start();
    return good;
}

bool Screen::draw(const QByteArray &line) {
    QByteArray data;
    data.reserve(line.size());
    for (qsizetype i = 1; i < line.size(); i++) {            // Na de #
        if (line[i] != 0x10) data += line[i];
        else if (++i < line.size()) data += char(line[i] ^ 0x40);
    }
    const auto *p = reinterpret_cast<const uchar *>(data.constData()), *const end = p + data.size();
    const auto two = [&p] { p += 2; return p[-2] << 8 | p[-1]; };
    const auto enter = [this](int color) { table[(color * 0x9E37 & 0xFFFF) >> 8] = quint16(color); };
    while (p < end) {
        const uchar order = *p++;
        const auto left = end - p;
        switch (order) {
        case 'S': {
            clear();
            break;
        }
        case 'C':
            if (left < 2) return false;
            enter(two());
            break;
        case 'P': {
            if (left < 4) return false;
            const int x = two(), y = *p++, color = table[*p++];
            if (x >= W || y >= H) return false;
            reinterpret_cast<quint16 *>(picture.scanLine(y))[x] = quint16(color);
            dirty[y] = true;
            break;
        }
        case 'F': {
            if (left < 7) return false;
            const int x = two(), y = *p++, w = two(), h = *p++, color = table[*p++];
            if (x + w > W || y + h > H) return false;
            if (w == W && h == H && !rebuild.isActive()) rebuild.start();
            std::fill_n(dirty + y, h, true);
            for (int i = y; i < y + h; i++) std::fill_n(reinterpret_cast<quint16 *>(picture.scanLine(i)) + x, w, quint16(color));
            break;
        }
        case 'I': {
            if (left < 5) return false;
            const int x = two(), y = *p++, w = two();
            if (x + w > W || y >= H) return false;
            auto *row = reinterpret_cast<quint16 *>(picture.scanLine(y)) + x;
            dirty[y] = true;
            const auto *above = y ? reinterpret_cast<const quint16 *>(picture.constScanLine(y - 1)) + x : nullptr;
            for (int i = 0; i < w;) {
                if (p >= end) return false;
                const int token = *p++, n = token < 0xC0 ? (token & 63) + 1 : 1;
                if (i + n > w) return false;
                if (token < 0x40) {
                    if (p >= end) return false;
                    std::fill_n(row + i, n, table[*p++]);
                } else if (token < 0x80) {
                    if (!above) return false;
                    std::copy_n(above + i, n, row + i);
                } else if (token < 0xC0) {
                    if (end - p < n) return false;
                    for (int k = 0; k < n; k++) row[i + k] = table[*p++];
                } else {
                    if (token != 0xC0 || end - p < 2) return false;
                    const int color = two();
                    enter(color);
                    row[i] = quint16(color);
                }
                i += n;
            }
            break;
        }
        case 'M': {
            if (left < 6) return false;
            const int x = two(), y = *p++, w = two(), n = *p++;
            if (x + w > W || y >= H || n >= w || end - p < n) return false;
            auto *row = reinterpret_cast<quint16 *>(picture.scanLine(y)) + x;
            dirty[y] = true;
            std::copy(row + n, row + w, row);
            for (int i = w - n; i < w; i++) row[i] = table[*p++];
            break;
        }
        case 'L': case 'N':
            if (left < 1) return false;
            if (order == 'L') light = *p++; else inverted = *p++;
            break;
        default:
            return false;
        }
    }
    return true;
}

// Vergroten zonder blokjes. Vloeiend uitvergroten maakt de trapjes rond maar ook wazig; daarna trekt een steile curve elke
// beeldpunt naar de lichtste of donkerste kleur in de buurt, zodat de randen weer scherp zijn. Dat werkt omdat de
// firmware haar letters al met grijstinten langs de rand tekent.
void Screen::smooth(int zoom) {
    if (big.width() != W * zoom) {
        big = QImage(W * zoom, H * zoom, QImage::Format_RGB32);
        std::fill(std::begin(stale), std::end(stale), true);
    }
    // Gewichten van de drie dichtstbijzijnde punten (kwadratische B-spline)
    float weight[8][3];
    for (int i = 0; i < zoom; i++) {
        const float d = (i + 0.5f) / zoom - 0.5f;
        weight[i][0] = 0.5f * (0.5f - d) * (0.5f - d);
        weight[i][1] = 0.75f - d * d;
        weight[i][2] = 0.5f * (0.5f + d) * (0.5f + d);
    }
    static float rows[3][W + 2][3];
    int loaded[3] = {-1, -1, -1};
    const auto load = [&](int y) -> const float (*)[3] {     // Rij als R, G en B, met een punt extra aan beide kanten
        y = std::clamp(y, 0, H - 1);
        auto *row = rows[y % 3];
        if (loaded[y % 3] != y) {
            loaded[y % 3] = y;
            const auto *from = reinterpret_cast<const quint16 *>(ready.constScanLine(y));
            for (int x = -1; x <= W; x++) {
                const int c = from[std::clamp(x, 0, W - 1)];
                row[x + 1][0] = (c >> 11) * 255.f / 31;
                row[x + 1][1] = (c >> 5 & 63) * 255.f / 63;
                row[x + 1][2] = (c & 31) * 255.f / 31;
            }
        }
        return row;
    };
    for (int y = 0; y < H; y++) {
        if (!stale[y] && !(y && stale[y - 1]) && !(y < H - 1 && stale[y + 1])) continue;
        const float (*near[3])[3] = {load(y - 1), load(y), load(y + 1)};
        QRgb *out[8];
        for (int i = 0; i < zoom; i++) out[i] = reinterpret_cast<QRgb *>(big.scanLine(y * zoom + i));
        for (int x = 0; x < W; x++) {
            float low[3], high[3];
            bool flat = true;
            for (int c = 0; c < 3; c++) {
                low[c] = high[c] = near[1][x + 1][c];
                for (const auto *row : near) for (int k = 0; k < 3; k++) {
                    low[c] = std::min(low[c], row[x + k][c]);
                    high[c] = std::max(high[c], row[x + k][c]);
                }
                flat = flat && low[c] == high[c];
            }
            for (int i = 0; i < zoom; i++) for (int j = 0; j < zoom; j++) {
                int rgb[3];
                for (int c = 0; c < 3; c++) {
                    float v = low[c];
                    if (!flat && high[c] > low[c]) {
                        v = 0;
                        for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) v += weight[i][a] * weight[j][b] * near[a][x + b][c];
                        const float range = high[c] - low[c], t = std::clamp(((v - low[c]) / range - 0.5f) * CURVE + 0.5f, 0.f, 1.f);
                        v = low[c] + range * t;
                    }
                    rgb[c] = int(v + 0.5f);
                }
                out[i][x * zoom + j] = qRgb(rgb[0], rgb[1], rgb[2]);
            }
        }
    }
    std::fill(std::begin(stale), std::end(stale), false);
}

QRectF Screen::area() const {
    const double scale = std::min(width() / double(W), height() / double(H));
    return {(width() - W * scale) / 2, (height() - H * scale) / 2, W * scale, H * scale};
}

void Screen::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.fillRect(rect(), Qt::black);
    const QRectF to = area();
    const int zoom = std::clamp(int(std::ceil(to.width() * devicePixelRatioF() / W)), 1, 8);
    if (!rebuild.isActive() || big.width() != W * zoom) smooth(zoom);
    QImage shown = big;
    if (inverted) shown.invertPixels();
    p.setRenderHint(QPainter::SmoothPixmapTransform);
    p.drawImage(to, shown);
    // Vanaf de helft (de standaard) het volle beeld: de monitor heeft zijn eigen helderheid. 1 % blijft een beetje leesbaar
    if (light < 128) p.fillRect(to, QColor(0, 0, 0, light ? (128 - light) * 3 / 2 : 255));
}

void Screen::hideEvent(QHideEvent *event) {                 // De volgende tuner begint niet met het beeld van deze
    rebuild.stop();
    pending.stop();
    marks = false;
    big = {};
    QWidget::hideEvent(event);
}

void Screen::hold(int key, bool down) {
    const int now = down ? keys | key : keys & ~key;
    if (now == keys) return;
    keys = now;
    emit keysChanged(keys);
}

void Screen::touch(const QPointF &at, bool must) {
    const QRectF on = area();
    const QPoint point(int((at.x() - on.x()) * W / on.width()), int((at.y() - on.y()) * H / on.height()));
    if (must && !QRect(0, 0, W, H).contains(point)) return;
    const QPoint inside(std::clamp(point.x(), 0, W - 1), std::clamp(point.y(), 0, H - 1));
    if (touching && inside == last) return;
    touching = true;
    last = inside;
    emit touched(inside.x(), inside.y());
}

void Screen::mousePressEvent(QMouseEvent *event) {
    if (event->button() == Qt::LeftButton) touch(event->position(), true);
}

void Screen::mouseMoveEvent(QMouseEvent *event) {
    if (touching) touch(event->position(), false);
}

void Screen::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton || !touching) return;
    touching = false;
    emit released();
}

void Screen::wheelEvent(QWheelEvent *event) {
    wheel += event->angleDelta().y();
    if (const int clicks = wheel / 120) {
        wheel -= clicks * 120;
        emit turned(clicks);
    }
    event->accept();
}

void Screen::keyPressEvent(QKeyEvent *event) {
    if (event->key() == Qt::Key_Up || event->key() == Qt::Key_Right) emit turned(1);
    else if (event->key() == Qt::Key_Down || event->key() == Qt::Key_Left) emit turned(-1);
    else if (const int key = keyOf(event->key()); key && !event->modifiers().testFlag(Qt::ControlModifier)) { if (!event->isAutoRepeat()) hold(key, true); }
    else QWidget::keyPressEvent(event);
}

void Screen::keyReleaseEvent(QKeyEvent *event) {
    if (const int key = keyOf(event->key())) { if (!event->isAutoRepeat()) hold(key, false); }
    else QWidget::keyReleaseEvent(event);
}

void Screen::focusOutEvent(QFocusEvent *event) {             // Anders blijft een toets hangen
    if (keys) {
        keys = 0;
        emit keysChanged(0);
    }
    QWidget::focusOutEvent(event);
}
