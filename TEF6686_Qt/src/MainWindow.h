#pragma once
#include <QHash>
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
class MpxPlot;
class PanelKey;
class PanelKnob;
class ScanPlot;
class Screen;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow();
    void setName(const QString &text);
    void connectSerial(const QString &port);
    void connectNetwork(const QString &host, quint16 port, const QString &password);
    void showMpx();
    // Alles om na het wisselen van de taal in een nieuw venster verder te gaan
    struct Session {
        QString port, host, password, name;
        quint16 netPort = 0;
        int step = 0;
        bool mpx = false, compact = false, onTop = false;
        QByteArray geometry;
    };
    Session session() const;
    void resume(const Session &session);
    static void newWindow();          // Start het programma nog een keer

signals:
    void languageChosen(const QString &code);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    void buildMenus();
    QWidget *buildControls();
    void refreshPorts();
    void toggleConnection();
    void askNetwork();
    void askName();
    void showCrystal();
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
    void updateMpx();
    QWidget *buildKeys();
    void askScreen();
    void screenLine(const QByteArray &line);
    void showScreen(bool on);
    void restart();                          // Begin opnieuw met verbinden, op dezelfde poort
    void askTuner();                         // Vraag om antwoord tot het komt; blijft het uit, dan volgt een reset
    void combine(int first, int second);
    void arm(int key);                       // Zet een knop vast voor een combinatie, 0 laat los
    void light();                            // De lampjes volgen de toetsen die ingedrukt zijn of vaststaan
    void setCompact(bool on);
    void status(const QString &text);

    Tuner tuner;
    Link link;
    QTimer knock, frame, ports, mpxWait, screenWait, alive, silence, rescue;
    Session last;                          // Waarmee we verbonden zijn
    QString target, targetLabel, name;     // target: waaronder naam, volume en venster bewaard worden
    QStringList portList;
    bool wasAM = false;
    bool mpxOn = false;                    // We hebben de tuner om het MPX-spectrum gevraagd
    int lowFM = 80000;                     // Laatste frequentie tussen 74 en 87,5 MHz
    int damaged = 0;                       // Beschadigde regels van het scherm sinds het verbinden
    int filterKind = -1;                   // Welke lijst er in bandwidth staat

    // Het scherm van de firmware: eerst een snellere verbinding vragen (alleen USB), dan het scherm
    enum Stage { Idle, AskSpeed, TrySpeed, AskScreen, Mirroring } stage = Idle;
    bool mirrored = false;                   // Het scherm heeft in deze verbinding al gewerkt: dan niet opgeven
    int resets = 0;                          // Keren dat we de ESP32 opnieuw startten omdat er geen antwoord kwam
    int missed = 0;                          // Keren dat s1 geen antwoord kreeg

    Display *display;
    Screen *screen;
    QHash<int, PanelKey *> keyButtons;      // Ook de combinaties, met hun toetsen samen als nummer
    PanelKnob *knob;
    int armed = 0;
    int combining = 0;                       // De toetsen van een combinatie die loopt
    ScanPlot *plot;
    MpxPlot *mpxPlot;
    QWidget *bar, *controls, *keyRow;
    QComboBox *source, *stepBox, *bandwidth, *unit, *scanRange, *modulation;
    QPushButton *toggle, *mono, *ims, *eq, *mute, *scanButton, *mpxButton;
    QLineEdit *frequency;
    QSlider *volume;
    QLabel *statusText;
    QPlainTextEdit *log;
    QAction *compact, *nameAction, *showPlot, *showLog, *mirror, *onTop;
};
