#pragma once
#include <QHostAddress>
#include <QLockFile>
#include <QObject>
#include <QSerialPort>
#include <QTcpSocket>
#include <QTimer>
#include <memory>

// Een verbinding met een tuner: USB-poort of netwerk (XDR-GTK via wifi, of de simulator).
class Link : public QObject {
    Q_OBJECT
public:
    explicit Link(QObject *parent = nullptr);
    ~Link() override;
    void openSerial(const QString &port);
    void openNetwork(const QString &host, quint16 port, const QString &password);
    void close();
    bool isOpen() const { return active; }
    void send(const QByteArray &line);
    bool isSerial() const { return serial; }
    void setSpeed(qint32 baud);
    void resetBoard();               // Alleen USB: start de ESP32 opnieuw, zoals de knop EN op het bordje
    // Gebruikt een ander venster van dit programma deze USB-poort?
    static bool inUse(const QString &port);

signals:
    void ready();                    // Er kan gepraat worden
    void line(const QByteArray &line);   // Zonder regeleinde; regels met # zijn bytes van het scherm
    void received();                 // Er kwam iets binnen, ook als het nog geen hele regel is
    void closed(const QString &reason);   // Alleen als we het zelf niet gevraagd hebben

private:
    void tryNextAddress(const QString &problem);
    void read();
    void fail(const QString &reason);
    void drop();
    static QString lockPath(const QString &port);

    QSerialPort *serial = nullptr;
    QTcpSocket *socket = nullptr;
    QIODevice *device = nullptr;
    std::unique_ptr<QLockFile> lock;
    QTimer timeout;
    QList<QHostAddress> addresses;
    quint16 netPort = 0;
    int lookup = -1;
    bool active = false;
    QByteArray buffer, password;
    bool greeted = false;            // Netwerk: het zout voor het wachtwoord is binnen
    bool usable = false;
};
