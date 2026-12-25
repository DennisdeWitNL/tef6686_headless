#pragma once
#include <QComboBox>
#include <QPushButton>

class QApplication;

// Het donkere front: toetsen, keuzelijsten en de draaiknop, in de stijl van een ontvanger
void applyPanelStyle(QApplication &app);

// Een toets met een lampje. De tweede tekst is wat er gebeurt als je hem lang indrukt, of welke toetsen het zijn
class PanelKey : public QPushButton {
    Q_OBJECT
public:
    explicit PanelKey(const QString &text, const QString &legend = {}, QWidget *parent = nullptr);
    void setLit(bool on);
    bool isLit() const { return lit; }
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *) override;

private:
    QFont small() const;
    QString legend;
    bool lit = false;
};

class PanelChoice : public QComboBox {
    Q_OBJECT
public:
    using QComboBox::QComboBox;
    QSize sizeHint() const override { return {QComboBox::sizeHint().width(), 30}; }
    QSize minimumSizeHint() const override { return {QComboBox::minimumSizeHint().width(), 30}; }

protected:
    void paintEvent(QPaintEvent *) override;
};

// Slepen aan de rand draait, klikken links of rechts op de rand is een klik terug of verder, het midden is indrukken
class PanelKnob : public QWidget {
    Q_OBJECT
public:
    explicit PanelKnob(QWidget *parent = nullptr);
    void show(int clicks);                   // Draai het plaatje mee
    void setLit(bool on);
    QSize sizeHint() const override { return {92, 92}; }

signals:
    void turned(int clicks);
    void pushed(bool down);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;

private:
    double radius() const;
    double angleOf(const QPointF &at) const;
    double angle = 0, last = 0, rest = 0;
    int wheel = 0;
    bool down = false, dragging = false, moved = false, lit = false;
};
