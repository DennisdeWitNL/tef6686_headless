#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QImage>
#include <QWidget>

class QPainter;
class Tuner;

// Tekent het hoofdscherm van de firmware na: 320 x 240, met dezelfde coordinaten, lettertypes, pictogrammen en kleuren.
class Display : public QWidget {
    Q_OBJECT
public:
    explicit Display(const Tuner &tuner, QWidget *parent = nullptr);
    void setMessage(const QString &text) { message = text; }   // Zolang er geen tuner is
    void setStep(int number) { step = number; }                // Het groene streepje, 1 t/m 4; 0 is geen
    QImage render(int pixelsPerPoint);
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override { return width * 3 / 4; }
    QSize sizeHint() const override { return {640, 480}; }
    QSize minimumSizeHint() const override { return {240, 180}; }

signals:
    void wheelStep(int direction);

protected:
    void paintEvent(QPaintEvent *) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    struct Glyph { int w, h, advance, dy, dx; QByteArray mask; };
    struct Font { int ascent = 0, space = 0; QHash<char32_t, Glyph> glyphs; };
    enum Align { Left, Center, Right };

    void load();
    void draw(QPainter &p);
    QImage enlarge(const QByteArray &mask, int w, int h, const QColor &color) const;
    void stamp(QPainter &p, const QString &key, const QByteArray &mask, int w, int h, int x, int y, const QColor &color);
    void icon(QPainter &p, const QString &name, int x, int y, const QColor &color);
    int textWidth(const QString &text, const QString &font) const;
    void print(QPainter &p, const QString &text, double x, int y, const QString &font, const QColor &color, Align align = Left);
    void box(QPainter &p, const QString &text, int x, int y, int w, int center, bool on);

    const Tuner &tuner;
    QString message;
    int step = 0, zoom = 0, wheelRest = 0;
    QHash<QString, Font> fonts;
    QHash<QString, Glyph> icons;
    QHash<QString, QColor> colors;
    QStringList types;
    QHash<QString, QImage> stamps;
    QElapsedTimer timer;
    qint64 drawn = 0, peakHeld = 0;
    int bars = 0, peak = 0;
};
