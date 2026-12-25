#pragma once
#include <QVector>
#include <QWidget>

class Tuner;

// Het spectrum van het MPX-signaal (0 - 73 kHz), gemeten door de firmware. Klikken zet de pieklijn aan of uit.
class MpxPlot : public QWidget {
    Q_OBJECT
public:
    explicit MpxPlot(const Tuner &tuner, QWidget *parent = nullptr);
    QSize sizeHint() const override { return {640, 210}; }
    void setMessage(const QString &text);    // Te zien zolang er geen meting is
    void measured();                         // Er is een nieuwe meting

protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *event) override;

private:
    const Tuner &tuner;
    QString message;
    QVector<double> peaks;
    int range = 60, votes = 0, khz = 0;      // range: dB van boven naar beneden
    bool hold = false;
};
