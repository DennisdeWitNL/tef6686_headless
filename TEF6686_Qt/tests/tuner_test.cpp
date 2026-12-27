#include <QCryptographicHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QtTest>

#include "Display.h"
#include "Language.h"
#include "Link.h"
#include "Screen.h"
#include "Tuner.h"

class TunerTest : public QObject {
    Q_OBJECT
private slots:
    void signal() {
        Tuner t;
        QSignalSpy connected(&t, &Tuner::connected);
        for (const char *line : {"OK", "T103600", "Ss40.5,9,12,236", "B1", "Y0"}) t.receive(line);
        QCOMPARE(connected.count(), 1);
        QCOMPARE(t.khz, 103600);
        QVERIFY(t.stereo && t.mono && t.mute && !t.isAM());
        QCOMPARE(t.dbf, 40.5);
        QCOMPARE(t.wam, 9);
        QCOMPARE(t.usn, 12);
        QCOMPARE(t.bw, 236);
    }
    void displayData() {
        Tuner t;
        t.receive("$610,24,27,-2,54,625,236,0,1,0,0,0,1,1,0,0");
        QVERIFY(t.hasMore);
        QCOMPARE(t.more.level, 610);
        QCOMPARE(t.more.offset, -2);
        QCOMPARE(t.more.ims, 1);
        Tuner bad;
        bad.receive("$1,2,3");
        bad.receive("$610,24,27,x,54,625,236,0,1,0,0,0,1,1,0,0");
        QVERIFY(!bad.hasMore);
    }
    void rds() {
        Tuner t;
        for (const char *line : {"T103600", "P8368", "R0388E0CD484900", "R0389CDCD545A00", "R038ACDCD5A5A00", "R038BCDCD212100",
                                 "R23805261646900", "R2381746F0D2000"}) t.receive(line);
        QCOMPARE(t.pi, QString("8368"));
        QVERIFY(t.piSure);
        QCOMPARE(t.stationName(), QString("HITZZZ!!"));
        QCOMPARE(t.pty, 28);
        QCOMPARE(t.radioText(), QString("Radito"));
        t.receive("R0388E0CD414130");                        // Blok D onbruikbaar: niets veranderen
        QCOMPARE(t.stationName(), QString("HITZZZ!!"));
        t.receive("T98000");
        QVERIFY(t.pi.isEmpty() && t.stationName().isEmpty());
    }
    void clock() {                                           // 23-12-2026 21:35 UTC, een uur later hier
        Tuner t;
        const int day = 61397, b = 4 << 12 | day >> 15, c = (day << 1 | 21 >> 4) & 0xFFFF, d = (21 & 15) << 12 | 35 << 6 | 2;
        t.receive(QString("R%1%2%3").arg(b, 4, 16, QChar('0')).arg(c, 4, 16, QChar('0')).arg(d, 4, 16, QChar('0')).toUpper().toLatin1() + "00");
        QVERIFY(t.clockKnown());
        QCOMPARE(t.clock().toString("yyyy-MM-dd HH:mm"), QString("2026-12-23 22:35"));
    }
    void scan() {
        Tuner t;
        QSignalSpy scanned(&t, &Tuner::scanned);
        t.receive("U87500 = 12, 87600 = -3, 87700 = 55,");
        QCOMPARE(scanned.count(), 1);
        QCOMPARE(t.scan.size(), 3);
        QCOMPARE(t.scan[1].level, -3);
    }
    void mpx() {
        Tuner t;
        QSignalSpy answered(&t, &Tuner::mpxAnswered), measured(&t, &Tuner::mpxMeasured);
        t.receive("p1");
        t.receive("p-1");
        QCOMPARE(answered.count(), 2);
        QVERIFY(answered[0][0].toBool() && !answered[1][0].toBool());
        const QByteArray bins = "C8" + QByteArray("50").repeated(235);
        t.receive("p168750,512,0,67,31,-14," + bins);
        QCOMPARE(measured.count(), 1);
        QCOMPARE(t.mpx.db.size(), 236);
        QCOMPARE(t.mpx.db[0], 0.);
        QCOMPARE(t.mpx.db[1], -60.);
        QCOMPARE(t.mpx.pilot, 6.7);
        QCOMPARE(t.mpx.power, -1.4);
        QVERIFY(qAbs(t.mpx.binKHz * 512 - 168.75) < 1e-9);
        for (const QByteArray &bad : {QByteArray("p168750,512,0,67,31,-14,") + bins.chopped(1), QByteArray("p168750,0,0,67,31,-14,") + bins,
                                      QByteArray("p168750,512,0,67,31,-14,"), QByteArray("p1,2"), QByteArray("p")}) t.receive(bad);
        QCOMPARE(measured.count(), 1);
        t.reset();
        QVERIFY(t.mpx.db.isEmpty());
    }
    void screen() {                                          // De tekenopdrachten van de firmware
        Screen s;
        const auto at = [&](int x, int y) { return s.image().pixelColor(x, y).rgb(); };
        const auto place = [](int color) { return char((color * 0x9E37 & 0xFFFF) >> 8); };
        const QByteArray red = QByteArray("\xF8\x00", 2), blue = QByteArray("\x00\x1F", 2);
        const char r = place(0xF800), b = place(0x001F);
        QVERIFY(s.receive("#S"));
        QVERIFY(s.receive("#C" + red + QByteArray("F\x01\x3E\x05\x00\x02\x03", 7) + r));    // 2 x 3 op (318, 5)
        QCOMPARE(at(318, 5), qRgb(255, 0, 0));
        QCOMPARE(at(319, 7), qRgb(255, 0, 0));
        QCOMPARE(at(319, 8), qRgb(0, 0, 0));
        // Rij 16 (0x10 wordt 0x10 0x50): 1 nieuwe kleur, 2 keer rood, 1 los; rij 17 is hetzelfde als erboven
        QVERIFY(s.receive("#" + QByteArray("I\x00\x00\x10\x50\x00\x04", 7) + "\xC0" + blue + "\x01" + r + "\x80" + b + QByteArray("I\x00\x00\x11\x00\x04\x43", 7)));
        for (int y : {16, 17}) {
            QCOMPARE(at(0, y), qRgb(0, 0, 255));
            QCOMPARE(at(1, y), qRgb(255, 0, 0));
            QCOMPARE(at(2, y), qRgb(255, 0, 0));
            QCOMPARE(at(3, y), qRgb(0, 0, 255));
        }
        QVERIFY(s.receive("#" + QByteArray("M\x00\x00\x11\x00\x04\x02", 7) + r + b));               // Rij 17 schuift 2 op
        QCOMPARE(at(0, 17), qRgb(255, 0, 0));
        QCOMPARE(at(1, 17), qRgb(0, 0, 255));
        QCOMPARE(at(2, 17), qRgb(255, 0, 0));
        QCOMPARE(at(3, 17), qRgb(0, 0, 255));
        QVERIFY(s.receive("#L\x20"));
        QCOMPARE(s.brightness(), 32);
        for (const QByteArray &bad : {QByteArray("#?"), QByteArray("#F\x01"), QByteArray("#F\x01\x3F\x05\x00\x02\x03\x00", 9), QByteArray("#I\x00\x00\xF0\x00\x01\x00\x00", 9),
                                      QByteArray("#I\x00\x00\x00\x00\x02\x40", 8), QByteArray("#P\x00\x00", 4)}) QVERIFY(!s.receive(bad));
        QSignalSpy keys(&s, &Screen::keysChanged), touched(&s, &Screen::touched);
        s.resize(640, 480);
        QTest::keyPress(&s, Qt::Key_W);
        QTest::keyPress(&s, Qt::Key_B);
        QCOMPARE(keys.last()[0].toInt(), Screen::Bandwidth | Screen::Band);
        QTest::keyRelease(&s, Qt::Key_W);
        QTest::keyRelease(&s, Qt::Key_B);
        QCOMPARE(s.held(), 0);
        QTest::mouseClick(&s, Qt::LeftButton, {}, {200, 100});
        QCOMPARE(touched.last()[0].toInt(), 100);
        QCOMPARE(touched.last()[1].toInt(), 50);
    }
    void crystal() {
        Tuner t;
        QSignalSpy known(&t, &Tuner::crystalKnown);
        for (const char *bad : {"i", "i1", "i1,2", "i1,9216,2", "ix,9216,0"}) t.receive(bad);
        QCOMPARE(known.count(), 0);
        t.receive("i1234,12000,1");
        QCOMPARE(known.count(), 1);
        QVERIFY(t.crystal.adc == 1234 && t.crystal.khz == 12000 && t.crystal.open);
        t.reset();
        QCOMPARE(t.crystal.khz, 0);
    }
    void rebuild() {                                         // Bij een nieuwe opbouw blijft het vorige beeld even staan
        Screen s;
        s.resize(320, 240);
        s.show();
        const char white = char((0xFFFFu * 0x9E37u & 0xFFFF) >> 8);
        const QByteArray fill = QByteArray("#C\xFF\xFF", 4) + QByteArray("F\x00\x00\x00\x01\x40\xF0", 7) + white;
        QVERIFY(s.receive(fill));
        QTRY_COMPARE(s.grab().toImage().pixelColor(9, 9), QColor(Qt::white));
        QVERIFY(s.receive("#S"));
        QCOMPARE(s.image().pixelColor(5, 5), QColor(Qt::black));
        QCOMPARE(s.grab().toImage().pixelColor(9, 9), QColor(Qt::white));
        QTRY_COMPARE(s.grab().toImage().pixelColor(9, 9), QColor(Qt::black));
    }
    void language() {                                        // Elke tekst in de broncode heeft een Engelse, met dezelfde %1
        Language language;
        language.use("en");
        static const QRegularExpression call("\\b(?:tr|text)\\(\\s*((?:\"(?:[^\"\\\\]|\\\\.)*\"\\s*)+)\\)"), part("\"((?:[^\"\\\\]|\\\\.)*)\"");
        int count = 0;
        const QDir dir(SOURCE_DIR);
        for (const QString &name : dir.entryList({"*.cpp", "*.h"})) {
            QFile file(dir.filePath(name));
            QVERIFY(file.open(QIODevice::ReadOnly));
            auto calls = call.globalMatch(QString::fromUtf8(file.readAll()));
            while (calls.hasNext()) {
                QString source;
                auto parts = part.globalMatch(calls.next().captured(1));
                while (parts.hasNext()) source += parts.next().captured(1);
                source.replace("\\n", "\n").replace("\\\"", "\"");
                const QString english = language.translate("", source.toUtf8());
                QVERIFY2(!english.isEmpty(), qPrintable(name + ": " + source));
                for (int i = 1; i < 5; i++) QCOMPARE(english.contains("%" + QString::number(i)), source.contains("%" + QString::number(i)));
                count++;
            }
        }
        QVERIFY(count > 120);
        QCOMPARE(Link::tr("Het wachtwoord klopt niet"), QString("The password is incorrect"));
        QCOMPARE(QLocale().toString(9.5), QString("9.5"));
        language.use("nl");
        QCOMPARE(Link::tr("Het wachtwoord klopt niet"), QString("Het wachtwoord klopt niet"));
        QCOMPARE(QLocale().toString(9.5), QString("9,5"));
    }
    void programmeTypes() {                                  // Het eigen display volgt de taal, met alle 32 types
        QFile file(":/display-assets.json");
        QVERIFY(file.open(QIODevice::ReadOnly));
        const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        QCOMPARE(root["pty"].toArray().size(), 32);
        QCOMPARE(root["ptyNl"].toArray().size(), 32);
        QCOMPARE(root["pty"].toArray()[1].toString(), QString("News"));
        QCOMPARE(root["ptyNl"].toArray()[1].toString(), QString("Nieuws"));
    }
    void rubbish() {
        Tuner t;
        for (const char *line : {"", "T", "Tabc", "R12", "PZZZZ", "\xff\x01\x80", "$", "S", "U", "Ss1,2"}) t.receive(line);
        QCOMPARE(t.khz, 0);
        QVERIFY(!t.on && t.pi.isEmpty());
    }
    void login_data() {
        QTest::addColumn<QString>("password");
        QTest::addColumn<bool>("good");
        QTest::newRow("goed") << "geheim" << true;
        QTest::newRow("fout") << "anders" << false;
    }
    void login() {                                           // Aanmelden via het netwerk, zoals de firmware het doet
        QFETCH(QString, password);
        QFETCH(bool, good);
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QByteArray received;
        connect(&server, &QTcpServer::newConnection, this, [&] {
            QTcpSocket *s = server.nextPendingConnection();
            s->write("abcdefghijklmnop\n");
            connect(s, &QTcpSocket::readyRead, this, [&, s] {
                const bool first = received.isEmpty();
                received += s->readAll();
                if (!first) return;
                const QByteArray expected = QCryptographicHash::hash("abcdefghijklmnopgeheim", QCryptographicHash::Sha1).toHex();
                s->write(received.trimmed() == expected ? "o1,0\nT98000\n" : "a0\n");
            });
        });
        Link link;
        QSignalSpy ready(&link, &Link::ready), line(&link, &Link::line), closed(&link, &Link::closed);
        link.openNetwork("localhost", server.serverPort(), password);
        if (good) {
            QTRY_COMPARE(line.count(), 1);
            QCOMPARE(ready.count(), 1);
            link.close();
            QTRY_VERIFY(received.endsWith("X\n"));
            QCOMPARE(closed.count(), 0);
        } else {
            QTRY_COMPARE(closed.count(), 1);
            QCOMPARE(ready.count(), 0);
            QVERIFY(!link.isOpen());
        }
    }
    void nobodyThere() {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const quint16 port = server.serverPort();
        server.close();
        Link link;
        QSignalSpy closed(&link, &Link::closed);
        link.openNetwork("127.0.0.1", port, "x");
        QVERIFY(link.isOpen());
        // Windows probeert een geweigerde verbinding een paar keer opnieuw: dat duurt seconden per adres.
        // Daarom hier één adres (localhost is er twee) en langer wachten dan de 8 s van Link zelf
        QTRY_COMPARE_WITH_TIMEOUT(closed.count(), 1, 10000);
        QCOMPARE(closed[0][0].toString(), QString("Op dit adres luistert geen tuner"));
        QVERIFY(!link.isOpen());
        link.openNetwork("127.0.0.1", port, "x");            // Meteen weer sluiten mag ook
        link.close();
        QTest::qWait(50);
        QCOMPARE(closed.count(), 1);
    }
    void modes() {                                           // Modulatie en afstemmen onder 1 kHz
        Tuner t;
        Display display(t);
        QSignalSpy problem(&t, &Tuner::problem);
        t.receive("OK");
        t.receive("T98000");
        t.receive("$610,24,27,-2,54,625,236,0,1,0,0,0,1,1,0,0");         // Oudere firmware
        QCOMPARE(t.mode, Tuner::Unknown);
        QVERIFY(!t.offers(Tuner::WFM));
        t.receive("$610,24,27,-2,54,625,236,0,1,0,0,0,1,1,0,0,7,0");
        QVERIFY(t.isFM() && t.offers(Tuner::WFM) && !t.offers(Tuner::USB));
        QCOMPARE(t.frequencyText(), QString("98.00"));
        t.receive("T648");
        t.receive("$520,25,22,0,0,30,4,2,0,0,0,0,4,0,4,0,6,0");
        QVERIFY(t.offers(Tuner::SAM) && !t.offers(Tuner::USB) && !t.canTuneFine());
        t.receive("T14200");
        t.receive("$429,8,24,1,0,30,3,3,0,0,0,0,5,0,4,0,1,50");
        QVERIFY(t.offers(Tuner::PSK) && t.canTuneFine() && t.isAM());
        QCOMPARE(t.frequencyText(), QString("14200.5"));
        display.render(2);
        t.receive("t1420170");
        QCOMPARE(t.frequencyText(), QString("14201.7"));
        t.receive("T145500");
        t.receive("$350,23,25,2,0,30,8,4,0,0,0,0,6,0,4,0,3,0");
        QVERIFY(t.isAir() && !t.isFM() && t.offers(Tuner::USB) && !t.offers(Tuner::PSK));
        QCOMPARE(t.frequencyText(), QString("145.5000"));
        t.receive("T118017");
        t.receive("$350,23,25,2,0,30,8,4,0,0,0,0,6,0,4,0,0,0");
        QCOMPARE(t.frequencyText(), QString("118.0167"));
        display.render(2);
        t.receive("$350,23,25,2,0,30,8,4,0,0,0,0,6,0,4,0,99,0");         // Onbekende modulatie
        QCOMPARE(t.mode, Tuner::Unknown);
        t.receive("m-1");
        QCOMPARE(problem.count(), 1);
    }
    void drawing() {                                         // Elke toestand moet te tekenen zijn, op elke maat
        Tuner t;
        Display display(t);
        display.setMessage("Geen verbinding");
        QCOMPARE(display.render(2).size(), QSize(640, 480));
        t.receive("OK");
        t.receive("T103600");
        t.receive("$297,120,90,5,59,520,236,0,0,1,0,0,1,1,0,0");
        const QImage fm = display.render(4);
        QCOMPARE(fm.pixelColor(20 * 4, 108 * 4), QColor(0, 255, 0));    // Begin van de signaalmeter
        QCOMPARE(fm.pixelColor(186 * 4, 108 * 4), QColor(57, 60, 57));  // Einde: niet verlicht
        t.receive("T747");
        QVERIFY(display.render(1).size() == QSize(320, 240));
    }
};

QTEST_MAIN(TunerTest)
#include "tuner_test.moc"
