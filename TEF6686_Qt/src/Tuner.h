#pragma once
#include <QDateTime>
#include <QElapsedTimer>
#include <QObject>
#include <QStringList>
#include <QVector>

// Alles wat we van de tuner weten, gevuld uit de regels van het XDR-GTK-protocol.
class Tuner : public QObject {
    Q_OBJECT
public:
    // De extra gegevens van de headless-firmware ($...), na het commando d1
    struct More {
        int level, usn, wam, offset, cn, modulation, bw, bwSet, ims, eq, mode, muted, band, rds, badBlocks, squelch;
    };
    enum Mode { AM, USB, LSB, NFM, CW, RTTY, SAM, WFM, PSK, Unknown };   // Zoals DEMOD_... in de firmware
    struct Point { int khz, level; };
    // Het MPX-spectrum (p...), na het commando p1. 0 dB is 75 kHz zwaai
    struct Mpx {
        double binKHz = 0, pilot = 0, rds = 0, power = 0;    // Zwaai in kHz, vermogen in dBr
        bool polar = false;
        QVector<double> db;
    };

    // Hoe de firmware bij de start het kristal koos (i...), na het commando i
    struct Crystal { int adc = -1, khz = 0; bool open = false; };

    explicit Tuner(QObject *parent = nullptr);
    void reset();
    void receive(const QByteArray &line);
    bool isAM() const { return khz > 0 && khz < 33000; }
    bool isAir() const { return hasMore && more.band == 6 && khz > 100000; }   // Boven 108 MHz, maar niet in gewone FM
    bool isFM() const { return !isAM() && !isAir(); }
    bool isSSB() const { return mode == USB || mode == LSB || mode == CW || mode == RTTY || mode == PSK; }
    bool canTuneFine() const;        // Kan de firmware hier onder 1 kHz afstemmen (commando t)
    bool offers(Mode mode) const;    // Kan de tuner deze modulatie op deze frequentie
    static QString modeName(Mode mode);
    QString frequencyText() const;   // Zoals op het display, zonder eenheid
    QString radioText() const;       // Tot de regelafsluiter, zonder spaties aan het eind
    QString stationName() const { return ps.trimmed(); }
    bool clockKnown() const { return clockAt.isValid(); }
    QDateTime clock() const;         // Plaatselijke tijd van de zender, als UTC opgeslagen
    bool rdsRecent() const { return rdsAt.isValid() && rdsAt.elapsed() < 3000; }

    bool on = false, stereo = false, mono = false, mute = false, hasMore = false;
    Mode mode = Unknown;             // Unknown: firmware zonder het commando m
    int fine = 0;                    // x 10 Hz, boven op khz
    int khz = 0, usn = 0, wam = 0, bw = 0;
    double dbf = 0;
    More more{};
    int badSmooth = 40;              // Foute RDS-blokken, 10 keer het gemiddelde
    QVector<Point> scan;
    Mpx mpx;
    Crystal crystal;                 // khz 0: firmware zonder het commando i

    QString pi, ps, rt;
    bool piSure = false, clockFresh = false;
    int pty = 0, ab = -1;
    QElapsedTimer rdsAt, rtAt, clockAt;

signals:
    void connected();                // De firmware heeft x met OK beantwoord
    void changed();
    void scanned();
    void crystalKnown();
    void mpxAnswered(bool possible);
    void mpxMeasured();
    void problem(const QString &text);

private:
    void clearRds();
    void mpxLine(const QByteArray &rest);
    void rdsGroup(const QByteArray &hex);
    QDateTime clockBase;
};
