#include <QApplication>
#include <QCommandLineParser>
#include <QMenu>
#include <QTimer>

#include <functional>
#include <memory>

#include "Language.h"
#include "MainWindow.h"
#include "Panel.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    applyPanelStyle(app);
    QCoreApplication::setOrganizationName("TEF6686");
    QCoreApplication::setApplicationName("TEF6686 Display");
    QCoreApplication::setApplicationVersion(APP_VERSION);

    Language language;
    language.use(Language::saved());
    const auto text = [](const char *source) { return QCoreApplication::translate("main", source); };

    QCommandLineParser parser;
    parser.setApplicationDescription(text("Virtueel display voor een TEF6686-tuner. Start het programma een keer per tuner."));
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOptions({
        {"port", text("Meteen verbinden met deze USB-poort, bijvoorbeeld COM5 of cu.usbserial-110."), text("poort")},
        {"connect", text("Meteen verbinden via het netwerk."), text("adres:poort")},
        {"password", text("Wachtwoord voor --connect."), text("wachtwoord"), "password"},
        {"name", text("Naam in de titelbalk."), text("naam")},
        {"mpx", text("Meteen het MPX-spectrum tonen.")},
        {"screenshot", text("Bewaar het venster na een aantal seconden als afbeelding en stop (om te testen)."), text("bestand")},
        {"after", text("Aantal seconden voor --screenshot."), text("seconden"), "5"},
    });
    parser.process(app);

#ifdef Q_OS_MACOS
    QMenu dock;                                              // Rechtsklik op het pictogram in het Dock
    QAction *another = dock.addAction(QString());
    QObject::connect(another, &QAction::triggered, [] { MainWindow::newWindow(); });
    dock.setAsDockMenu();
#endif

    std::unique_ptr<MainWindow> window;
    std::function<void()> open = [&] {
        window = std::make_unique<MainWindow>();
#ifdef Q_OS_MACOS
        another->setText(text("Nieuw venster"));
#endif
        // Een andere taal: hetzelfde venster opnieuw maken. Pas nadat het menu klaar is, want dat verdwijnt mee
        QObject::connect(window.get(), &MainWindow::languageChosen, &app, [&](const QString &code) {
            const MainWindow::Session session = window->session();
            QApplication::setQuitOnLastWindowClosed(false);
            window->close();
            language.use(code);
            open();
            window->show();
            window->resume(session);
            QApplication::setQuitOnLastWindowClosed(true);
        }, Qt::QueuedConnection);
    };
    open();
    window->show();
    if (parser.isSet("port")) {
        window->connectSerial(parser.value("port"));
    } else if (parser.isSet("connect")) {
        const QString where = parser.value("connect");
        const int colon = int(where.lastIndexOf(':'));
        const quint16 port = colon < 0 ? 7373 : where.mid(colon + 1).toUShort();
        window->connectNetwork(colon < 0 ? where : where.left(colon), port, parser.value("password"));
    }
    if (parser.isSet("mpx")) window->showMpx();
    if (parser.isSet("name")) window->setName(parser.value("name"));

    if (parser.isSet("screenshot"))
        QTimer::singleShot(int(parser.value("after").toDouble() * 1000), &app, [&] {
            window->grab().save(parser.value("screenshot"));
            window->close();
        });
    return QApplication::exec();
}
