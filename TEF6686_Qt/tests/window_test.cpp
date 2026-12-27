#include <QLabel>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#include "Language.h"
#include "MainWindow.h"
#include "Panel.h"
#include "Screen.h"

// Een tuner die alleen doet wat het venster nodig heeft. Hij kan een aantal keer niet antwoorden op s1
struct FakeTuner {
    QTcpServer server;
    QTcpSocket *socket = nullptr;
    int ignore = 0, asked = 0, crystalIgnore = 0;
    bool in = false;
    FakeTuner() {
        server.listen(QHostAddress::LocalHost);
        QObject::connect(&server, &QTcpServer::newConnection, &server, [this] {
            socket = server.nextPendingConnection();
            in = false;
            socket->write("abcdefghijklmnop\n");
            QObject::connect(socket, &QTcpSocket::readyRead, socket, [this] {
                while (socket->canReadLine()) {
                    const QByteArray line = socket->readLine().trimmed();
                    if (!in) { in = true; socket->write("o1,0\n"); }
                    else if (line == "x") socket->write("OK\nT98000\n");
                    else if (line == "i") { if (crystalIgnore-- <= 0) socket->write("i1234,9216,1\n"); }
                    else if (line.startsWith('k')) socket->write("k\n");
                    else if (line == "s1" && ++asked && ignore-- <= 0) socket->write("s1\n#S\n");
                }
            });
        });
    }
};

class WindowTest : public QObject {
    Q_OBJECT
    QTemporaryDir dir;
private slots:
    void initTestCase() {                                    // Niet in de instellingen van de gebruiker
        QSettings::setDefaultFormat(QSettings::IniFormat);
        QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, dir.path());
    }
    void keysStay_data() {
        QTest::addColumn<int>("ignore");
        QTest::newRow("meteen hersteld") << 0;
        QTest::newRow("een antwoord kwijt") << 1;
        QTest::newRow("lang geen antwoord") << 4;            // Dan begint het verbinden opnieuw
    }
    void keysStay() {
        QFETCH(int, ignore);
        FakeTuner tuner;
        MainWindow window;
        window.show();
        auto *key = window.findChild<QPushButton *>("MODE");
        auto *screen = window.findChild<Screen *>();
        QVERIFY(key && screen && !key->isVisible());
        window.connectNetwork("127.0.0.1", tuner.server.serverPort(), "x");
        QTRY_VERIFY(key->isVisible());
        tuner.ignore = ignore;
        const int before = tuner.asked;
        tuner.socket->write("#?\n");                         // Beschadigd: de app vraagt het scherm opnieuw
        QTRY_VERIFY_WITH_TIMEOUT(tuner.asked > before + ignore, 30000);
        QTRY_VERIFY(key->isVisible() && screen->isVisible());
    }
    void crystalAskedAgain() {                               // Een antwoord dat verloren gaat is geen oude firmware
        FakeTuner tuner;
        tuner.crystalIgnore = 2;
        MainWindow window;
        window.show();
        window.connectNetwork("127.0.0.1", tuner.server.serverPort(), "x");
        const auto known = [&] {
            for (auto *label : window.findChildren<QLabel *>()) if (label->text().contains("D15")) return true;
            return false;
        };
        QTRY_VERIFY_WITH_TIMEOUT(known(), 8000);
    }
    void wholeTexts() {                                      // Een gewiste tekst is niet te zien voordat de nieuwe er staat
        Screen screen;
        screen.resize(320, 240);
        screen.show();
        QTest::qWait(400);                                   // Voorbij het opnieuw opbouwen
        const auto shows = [&] { return screen.grab().toImage().pixelColor(20, 20); };
        // Een vlak van 50 x 50 linksboven, in wit (de kleur staat op plaats 61 van de tabel) en in zwart
        const QByteArray white = '#' + QByteArray::fromHex("43ffff" "46000000003232" "61"), wipe = '#' + QByteArray::fromHex("46000000003232" "00");
        QVERIFY(screen.receive(white));
        QCOMPARE(shows(), QColor(Qt::white));                // Oudere firmware, zonder e: meteen
        screen.finished();
        QVERIFY(screen.receive(wipe));
        QCOMPARE(shows(), QColor(Qt::white));
        QVERIFY(screen.receive(white));
        screen.finished();
        QVERIFY(screen.receive(wipe));                       // In dezelfde leesronde al weer verder
        QCOMPARE(shows(), QColor(Qt::white));
        QTRY_COMPARE_WITH_TIMEOUT(shows(), QColor(Qt::black), 1000);                             // Geen e meer: niet blijven hangen
    }
    void keysFit_data() {
        QTest::addColumn<QString>("code");
        QTest::newRow("Engels") << "en";
        QTest::newRow("Nederlands") << "nl";
    }
    void keysFit() {                                         // Ook in een klein venster, en met de grafiek aan en uit
        QFETCH(QString, code);
        Language language;
        language.use(code);
        FakeTuner tuner;
        MainWindow window;
        window.resize(100, 100);
        window.show();
        window.connectNetwork("127.0.0.1", tuner.server.serverPort(), "x");
        auto *screen = window.findChild<Screen *>();
        QTRY_VERIFY(screen->isVisible());
        const auto fits = [&] {
            QTest::qWait(100);
            const QRect all = window.centralWidget()->rect();
            for (auto *key : window.findChildren<PanelKey *>()) {
                if (!key->isVisible()) continue;
                const QRect at(key->mapTo(window.centralWidget(), QPoint()), key->size());
                const QRect picture(screen->mapTo(window.centralWidget(), QPoint()), screen->size());
                if (key->height() < key->sizeHint().height() || !all.contains(at) || picture.intersects(at)) {
                    qWarning() << key->text() << at << picture << all;
                    return false;
                }
            }
            return true;
        };
        QVERIFY(fits());
        QPushButton *graph = nullptr;
        for (auto *b : window.findChildren<QPushButton *>()) if (b->text() == MainWindow::tr("MPX-grafiek")) graph = b;
        QVERIFY(graph);
        graph->click();
        QVERIFY(fits());
        graph->click();
        QVERIFY(fits());
        window.resize(100, 100);
        QVERIFY(fits());
    }
    void languageMenu() {                                    // Engels is de standaard; kiezen bewaart en meldt het
        QCOMPARE(Language::saved(), QString("en"));
        FakeTuner tuner;
        MainWindow window;
        window.show();
        QSignalSpy chosen(&window, &MainWindow::languageChosen);
        auto *english = window.findChild<QAction *>("language-en"), *dutch = window.findChild<QAction *>("language-nl");
        QVERIFY(english && dutch && english->isChecked());
        english->trigger();
        QCOMPARE(chosen.count(), 0);
        window.connectNetwork("127.0.0.1", tuner.server.serverPort(), "x");
        dutch->trigger();
        QCOMPARE(chosen.count(), 1);
        QCOMPARE(Language::saved(), QString("nl"));
        const auto session = window.session();
        window.close();
        MainWindow next;                                     // Het nieuwe venster gaat verder met dezelfde tuner
        next.show();
        next.resume(session);
        auto *key = next.findChild<QPushButton *>("MODE");
        QTRY_VERIFY(key->isVisible());
        Language::save("en");
    }
};

QTEST_MAIN(WindowTest)
#include "window_test.moc"
