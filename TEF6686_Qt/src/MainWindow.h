#pragma once
#include <QMainWindow>

#include "Link.h"
#include "Tuner.h"

class Display;
class QAction;
class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QSlider;
class ScanPlot;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    void setName(const QString &text);
    void connectSerial(const QString &port);
    void connectNetwork(const QString &host, quint16 port, const QString &password);
    static void newWindow();          // Start het programma nog een keer

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildMenus();
    QWidget *buildControls();
    void refreshPorts();
    void toggleConnection();
    void askNetwork();
    void askName();
    void begin(const QString &key, const QString &label);
    void finish(const QString &text);
    void updateTitle();
    void updateControls();
    void tune(int khz);
    void tuneText();
    void step(int direction);
    void tuneFine(qint64 tens);
    void updateModes();
    void scan();
    void setCompact(bool on);
    void status(const QString &text);

    Tuner tuner;
    Link link;
    QTimer knock, frame, ports;
    QString target, targetLabel, name;     // target: waaronder naam, volume en venster bewaard worden
    QStringList portList;
    bool wasAM = false;
    int filterKind = -1;                   // Welke lijst er in bandwidth staat

    Display *display;
    ScanPlot *plot;
    QWidget *bar, *controls;
    QComboBox *source, *stepBox, *bandwidth, *unit, *scanRange, *modulation;
    QPushButton *toggle, *mono, *ims, *eq, *mute, *scanButton;
    QLineEdit *frequency;
    QSlider *volume;
    QLabel *statusText;
    QPlainTextEdit *log;
    QAction *compact, *nameAction, *showPlot, *showLog;
};
