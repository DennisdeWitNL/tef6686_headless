#include "Panel.h"

#include <QApplication>
#include <QMouseEvent>
#include <QPainter>
#include <QStyleFactory>
#include <QStyleHints>
#include <cmath>

static const QColor BODY(0x1a, 0x1b, 0x1c), WELL(0x0f, 0x10, 0x11), KEY(0x31, 0x33, 0x35), KEY_OVER(0x3a, 0x3c, 0x3e), KEY_DOWN(0x24, 0x25, 0x27);
static const QColor EDGE(0x4d, 0x50, 0x53), INK(0xe4, 0xe1, 0xd8), INK_OFF(0x6b, 0x6c, 0x6c), LEGEND(0x83, 0xce, 0xee), LAMP(0xff, 0xd6, 0x1a), LAMP_OFF(0x16, 0x17, 0x18);
static const double CLICK = 18;              // Graden per klik van de draaiknop

void applyPanelStyle(QApplication &app) {
    app.setStyle(QStyleFactory::create("Fusion"));
#if QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    app.styleHints()->setColorScheme(Qt::ColorScheme::Dark);        // Ook de titelbalk
#endif
    QPalette p;
    p.setColor(QPalette::Window, BODY);
    p.setColor(QPalette::WindowText, INK);
    p.setColor(QPalette::Base, WELL);
    p.setColor(QPalette::AlternateBase, BODY);
    p.setColor(QPalette::Text, INK);
    p.setColor(QPalette::PlaceholderText, INK_OFF);
    p.setColor(QPalette::Button, KEY);
    p.setColor(QPalette::ButtonText, INK);
    p.setColor(QPalette::BrightText, Qt::white);
    p.setColor(QPalette::ToolTipBase, KEY);
    p.setColor(QPalette::ToolTipText, INK);
    p.setColor(QPalette::Highlight, QColor(0x2b, 0x5d, 0x78));
    p.setColor(QPalette::HighlightedText, Qt::white);
    p.setColor(QPalette::Link, LEGEND);
    for (auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText}) p.setColor(QPalette::Disabled, role, INK_OFF);
    app.setPalette(p);
    app.setStyleSheet(R"(
        QLineEdit, QSpinBox { background: #0f1011; color: #ffd61a; border: 1px solid #3c3e41; border-radius: 2px; padding: 0 6px; min-height: 28px; selection-background-color: #2b5d78; }
        QLineEdit:focus, QSpinBox:focus { border-color: #83ceee; }
        QLineEdit:disabled { color: #6b6c6c; }
        QPlainTextEdit { background: #0f1011; color: #a8b6a8; border: 1px solid #3c3e41; font-family: Menlo, Consolas, monospace; font-size: 11px; }
        QStatusBar { color: #a09e97; } QStatusBar::item { border: none; } QStatusBar QLabel { color: #a09e97; }
        QToolTip { background: #313335; color: #e4e1d8; border: 1px solid #55585b; padding: 3px; }
        QSlider::groove:horizontal { height: 4px; background: #0b0c0c; border: 1px solid #3c3e41; }
        QSlider::sub-page:horizontal { background: #83ceee; border: 1px solid #3c3e41; }
        QSlider::sub-page:horizontal:disabled { background: #3c3e41; }
        QSlider::handle:horizontal { width: 10px; margin: -8px 0; background: #c9c6bd; border: 1px solid #0b0c0c; border-radius: 1px; }
        QSlider::handle:horizontal:disabled { background: #55585b; }
    )");
}

// De kap van een toets: plat, met een lichte bovenkant en een donkere rand eronder die verdwijnt als hij ingedrukt is
static QRectF cap(QPainter &p, const QRect &rect, bool down, bool over, bool enabled) {
    p.setPen(Qt::NoPen);
    p.setBrush(WELL);
    p.drawRoundedRect(rect, 3, 3);
    const QRectF top = QRectF(rect).adjusted(1, down ? 2 : 1, -1, down ? -1 : -3);
    p.setBrush(down ? KEY_DOWN : over && enabled ? KEY_OVER : KEY);
    p.drawRoundedRect(top, 2, 2);
    if (!down) p.fillRect(QRectF(top.x() + 2, top.y(), top.width() - 4, 1), EDGE);
    return top;
}

PanelKey::PanelKey(const QString &text, const QString &legend, QWidget *parent) : QPushButton(text, parent), legend(legend) {
    setAttribute(Qt::WA_Hover);
    setSizePolicy(legend.isEmpty() ? QSizePolicy::Fixed : QSizePolicy::Expanding, QSizePolicy::Fixed);
}

void PanelKey::setLit(bool on) {
    if (on == lit) return;
    lit = on;
    update();
}

QFont PanelKey::small() const {
    QFont f = font();
    f.setPixelSize(10);
    f.setCapitalization(QFont::AllUppercase);
    return f;
}

QSize PanelKey::sizeHint() const {
    const int w = std::max(fontMetrics().horizontalAdvance(text()), legend.isEmpty() ? 0 : QFontMetrics(small()).horizontalAdvance(legend));
    return {w + (legend.isEmpty() ? 26 : 18), legend.isEmpty() ? 30 : 46};
}

void PanelKey::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool on = lit || isChecked();
    const QRectF top = cap(p, rect(), isDown() || lit, underMouse(), isEnabled());
    if (isCheckable() || !legend.isEmpty()) {                // Het lampje
        const QRectF lamp(top.center().x() - 9, top.y() + (legend.isEmpty() ? 2 : 4), 18, 3);
        if (on && isEnabled()) {
            p.setBrush(QColor(LAMP.red(), LAMP.green(), LAMP.blue(), 50));
            p.drawRoundedRect(lamp.adjusted(-3, -3, 3, 3), 3, 3);
        }
        p.setBrush(on && isEnabled() ? LAMP : LAMP_OFF);
        p.drawRect(lamp);
    }
    p.setPen(isEnabled() ? INK : INK_OFF);
    const QRectF words = top.adjusted(0, legend.isEmpty() ? 2 : 6, 0, 0);
    if (legend.isEmpty()) {
        p.drawText(words, Qt::AlignCenter, text());
    } else {
        QFont f = font();
        f.setWeight(QFont::DemiBold);
        p.setFont(f);
        p.drawText(words.adjusted(0, 2, 0, -words.height() / 2 + 3), Qt::AlignCenter, text());
        p.setFont(small());
        p.setPen(isEnabled() ? LEGEND : INK_OFF);
        p.drawText(words.adjusted(0, words.height() / 2 + 1, 0, -2), Qt::AlignCenter, legend);
    }
    if (hasFocus()) {
        p.setBrush(Qt::NoBrush);
        p.setPen(QPen(LEGEND, 1));
        p.drawRoundedRect(top.adjusted(.5, .5, -.5, -.5), 2, 2);
    }
}

void PanelChoice::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(hasFocus() ? LEGEND : QColor(0x3c, 0x3e, 0x41), 1));
    p.setBrush(underMouse() && isEnabled() ? QColor(0x1f, 0x21, 0x22) : WELL);
    p.drawRoundedRect(QRectF(rect()).adjusted(.5, .5, -.5, -.5), 2, 2);
    p.setPen(isEnabled() ? INK : INK_OFF);
    const QRect words = rect().adjusted(8, 0, -20, 0);
    p.drawText(words, Qt::AlignVCenter | Qt::AlignLeft, fontMetrics().elidedText(currentText(), Qt::ElideRight, words.width()));
    p.setPen(Qt::NoPen);
    p.setBrush(isEnabled() ? QColor(0xa0, 0x9e, 0x97) : INK_OFF);
    const double x = width() - 12, y = height() / 2.0;
    p.drawPolygon(QPolygonF({{x - 4, y - 2}, {x + 4, y - 2}, {x, y + 3}}));
}

PanelKnob::PanelKnob(QWidget *parent) : QWidget(parent) {
    setFixedSize(sizeHint());
    setAccessibleName(tr("Draaiknop"));
    setToolTip(tr("Draaiknop: sleep aan de rand, klik links of rechts op de rand, of gebruik het scrollwiel of de pijltjes.\nKlik in het midden om hem in te drukken (Enter)"));
}

double PanelKnob::radius() const { return std::min(width(), height()) / 2.0 - 3; }

double PanelKnob::angleOf(const QPointF &at) const {
    const QPointF d = at - QRectF(rect()).center();
    return std::atan2(d.y(), d.x()) * 180 / M_PI;
}

void PanelKnob::show(int clicks) {
    angle = std::fmod(angle + clicks * CLICK, 360);
    update();
}

void PanelKnob::setLit(bool on) {
    lit = on;
    update();
}

void PanelKnob::paintEvent(QPaintEvent *) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.translate(QRectF(rect()).center());
    const double r = radius();
    p.setPen(Qt::NoPen);
    p.setBrush(WELL);
    p.drawEllipse(QPointF(0, 1), r + 2, r + 2);
    p.setBrush(QColor(0x29, 0x2b, 0x2d));
    p.drawEllipse(QPointF(), r, r);
    p.save();
    p.rotate(angle);
    for (int i = 0; i < 48; i++) {                           // Ribbels
        p.setPen(QPen(i % 2 ? QColor(0x1b, 0x1c, 0x1d) : QColor(0x4a, 0x4d, 0x50), 1.6));
        p.drawLine(QPointF(r - 6, 0), QPointF(r - .5, 0));
        p.rotate(7.5);
    }
    p.setPen(QPen(INK, 2.5, Qt::SolidLine, Qt::FlatCap));    // De streep, boven als er niet gedraaid is
    p.drawLine(QPointF(0, -r + 8), QPointF(0, -r * .62));
    p.restore();
    const bool pressed = down || lit;
    p.setPen(QPen(WELL, 1.5));
    p.setBrush(pressed ? KEY_DOWN : KEY);
    p.drawEllipse(QPointF(), r * .52, r * .52);
    p.setPen(Qt::NoPen);
    p.setBrush(pressed ? LAMP : LAMP_OFF);
    p.drawRect(QRectF(-7, -1.5, 14, 3));
}

void PanelKnob::mousePressEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) return;
    const QPointF d = event->position() - QRectF(rect()).center();
    if (std::hypot(d.x(), d.y()) < radius() * .52) {
        down = true;
        emit pushed(true);
    } else {
        dragging = true;
        moved = false;
        rest = 0;
        last = angleOf(event->position());
    }
    update();
}

void PanelKnob::mouseMoveEvent(QMouseEvent *event) {
    if (!dragging) return;
    const double now = angleOf(event->position());
    rest += std::remainder(now - last, 360);
    last = now;
    if (const int clicks = int(rest / CLICK)) {
        rest -= clicks * CLICK;
        moved = true;
        emit turned(clicks);
    }
}

void PanelKnob::mouseReleaseEvent(QMouseEvent *event) {
    if (event->button() != Qt::LeftButton) return;
    if (down) emit pushed(false);
    else if (dragging && !moved) emit turned(event->position().x() < width() / 2.0 ? -1 : 1);
    down = dragging = false;
    update();
}

void PanelKnob::wheelEvent(QWheelEvent *event) {
    wheel += event->angleDelta().y();
    if (const int clicks = wheel / 120) {
        wheel -= clicks * 120;
        emit turned(clicks);
    }
    event->accept();
}
