#include <QLabel>
#include <QPushButton>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QtTest>

#ifdef Q_OS_MACOS
#include <util.h>
#include <unistd.h>
#endif

#include "Language.h"
#include "MainWindow.h"
#include "Panel.h"
#include "Screen.h"

// Een tuner die alleen doet wat het venster nodig heeft. Hij kan een aantal keer niet antwoorden op s1
struct FakeTuner {
    QTcpServer server;
    QTcpSocket *socket = nullptr;
    int ignore = 0, asked = 0;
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
#ifdef Q_OS_MACOS
    void rescue_data() {
        QTest::addColumn<QByteArray>("says");
        QTest::newRow("stil") << QByteArray();
        QTest::newRow("foutmelding") << QByteArray("ERROR: no supported TEF668x tuner found\n");
    }
    void rescue() {                                          // Een tuner die vastzit na het aanzetten van de computer
        QFETCH(QByteArray, says);
        int master, slave;
        char path[128];
        QCOMPARE(openpty(&master, &slave, path, nullptr, nullptr), 0);
        MainWindow window;
        window.show();
        window.connectSerial(path);
        const auto shows = [&](const QString &text) {
            for (auto *label : window.findChildren<QLabel *>()) if (label->text().contains(text)) return true;
            return false;
        };
        const QString restarting = MainWindow::tr("%1: geen antwoord, de tuner wordt opnieuw gestart (%2 van 3)…").section("%1", 1).section("%2", 0, 0);
        QVERIFY(!shows(restarting));
        if (!says.isEmpty()) QCOMPARE(write(master, says.constData(), says.size()), says.size());
        QTRY_VERIFY_WITH_TIMEOUT(shows(restarting), says.isEmpty() ? 9000 : 3000);
        QCOMPARE(write(master, "OK\nT98000\n", 10), 10);
        QTest::qWait(500);
        QVERIFY(!shows(restarting));                         // Verbonden: geen nieuwe reset
        ::close(slave);
        ::close(master);
    }
#endif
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
