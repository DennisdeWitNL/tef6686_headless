#pragma once
#include <QTimer>
#include <QWidget>

class Tuner;

// Signaalsterkte over de FM-band. Klikken of de rode lijn slepen stemt af.
class ScanPlot : public QWidget {
    Q_OBJECT
public:
    explicit ScanPlot(const Tuner &tuner, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {640, 150}; }

signals:
    void tune(int khz);

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;

private:
    bool hasScan() const;
    void drag(double x);
    void sendTune();

    const Tuner &tuner;
    QTimer pace;             // Tijdens het slepen niet elke pixel naar de tuner sturen
    QTimer settle;           // Na het loslaten blijft de lijn staan tot de tuner er is
    int target = 0, sent = 0;
    bool dragging = false;
};
