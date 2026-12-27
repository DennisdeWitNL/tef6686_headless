#pragma once
#include <QImage>
#include <QTimer>
#include <QWidget>

// Het scherm van de tuner: de firmware stuurt wat zij tekent (regels met #, zie remote.cpp van de firmware).
class Screen : public QWidget {
    Q_OBJECT
public:
    enum Key { Band = 1, Mode = 2, Bandwidth = 4, Knob = 8 };

    explicit Screen(QWidget *parent = nullptr);
    void clear();
    bool receive(const QByteArray &line);    // False als de regel niet klopt
    void finished();                         // De tuner is klaar met een ronde tekenen (e): nu mag het te zien zijn
    const QImage &image() const { return picture; }
    int brightness() const { return light; }
    void hold(int key, bool down);           // Een toets van de tuner
    int held() const { return keys; }
    QSize sizeHint() const override { return {640, 480}; }

signals:
    void keysChanged(int keys);
    void turned(int clicks);                 // Boven 0 is omhoog
    void touched(int x, int y);
    void released();

protected:
    void paintEvent(QPaintEvent *) override;
    void hideEvent(QHideEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    QRectF area() const;
    void smooth(int zoom);                   // Werkt big bij voor de rijen die veranderd zijn
    void touch(const QPointF &at, bool must);

    bool draw(const QByteArray &line);
    void publish();                          // Wat er getekend is mag te zien zijn

    QImage picture, ready, big;              // Wat binnenkomt, het laatste beeld dat af is, en dat vergroot
    QTimer pending;                          // Loopt zolang de tuner bezig is: tekst die verandert wist ze eerst
    bool marks = false;                      // Deze firmware meldt met e dat ze klaar is
    QTimer rebuild;                          // Loopt als de tuner het scherm opnieuw opbouwt: zolang blijft het vorige beeld staan
    bool dirty[240], stale[240];             // Rijen die nog naar ready moeten, en van ready naar big
    quint16 table[256];
    int light = 255, keys = 0, wheel = 0;
    bool inverted = false, touching = false;
    QPoint last;
};
