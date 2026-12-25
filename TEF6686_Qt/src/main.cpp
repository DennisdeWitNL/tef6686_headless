#include <QApplication>
#include <QCommandLineParser>
#include <QMenu>
#include <QTimer>

#include "MainWindow.h"
#include "Panel.h"

int main(int argc, char *argv[]) {
    QApplication app(argc, argv);
    applyPanelStyle(app);
    QCoreApplication::setOrganizationName("TEF6686");
    QCoreApplication::setApplicationName("TEF6686 Display");
    QCoreApplication::setApplicationVersion(APP_VERSION);

    QCommandLineParser parser;
    parser.setApplicationDescription("Virtueel display voor een TEF6686-tuner. Start het programma een keer per tuner.");
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOptions({
        {"port", "Meteen verbinden met deze USB-poort, bijvoorbeeld COM5 of cu.usbserial-110.", "poort"},
        {"connect", "Meteen verbinden via het netwerk.", "adres:poort"},
        {"password", "Wachtwoord voor --connect.", "wachtwoord", "password"},
        {"name", "Naam in de titelbalk.", "naam"},
        {"mpx", "Meteen het MPX-spectrum tonen."},
        {"screenshot", "Bewaar het venster na een aantal seconden als afbeelding en stop (om te testen).", "bestand"},
        {"after", "Aantal seconden voor --screenshot.", "seconden", "5"},
    });
    parser.process(app);

    MainWindow window;
    window.show();
    if (parser.isSet("port")) {
        window.connectSerial(parser.value("port"));
    } else if (parser.isSet("connect")) {
        const QString where = parser.value("connect");
        const int colon = int(where.lastIndexOf(':'));
        const quint16 port = colon < 0 ? 7373 : where.mid(colon + 1).toUShort();
        window.connectNetwork(colon < 0 ? where : where.left(colon), port, parser.value("password"));
    }
    if (parser.isSet("mpx")) window.showMpx();
    if (parser.isSet("name")) window.setName(parser.value("name"));

#ifdef Q_OS_MACOS
    QMenu dock;                                              // Rechtsklik op het pictogram in het Dock
    QObject::connect(dock.addAction("Nieuw venster"), &QAction::triggered, [] { MainWindow::newWindow(); });
    dock.setAsDockMenu();
#endif
    if (parser.isSet("screenshot"))
        QTimer::singleShot(int(parser.value("after").toDouble() * 1000), &window, [&] {
            window.grab().save(parser.value("screenshot"));
            window.close();
        });
    return QApplication::exec();
}
