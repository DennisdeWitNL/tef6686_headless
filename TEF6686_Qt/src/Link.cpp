#include "Link.h"

#include <QCryptographicHash>
#include <QDir>
#include <QHostInfo>

Link::Link(QObject *parent) : QObject(parent) {
    timeout.setSingleShot(true);
    timeout.setInterval(8000);
    connect(&timeout, &QTimer::timeout, this, [this] { fail(tr("Geen antwoord van de tuner")); });
}

Link::~Link() { close(); }

QString Link::lockPath(const QString &port) {
    const QByteArray name = QCryptographicHash::hash(port.toUtf8(), QCryptographicHash::Sha1).toHex();
    return QDir::temp().filePath("tef6686-display-" + QString::fromLatin1(name) + ".lock");
}

bool Link::inUse(const QString &port) {
    QLockFile test(lockPath(port));
    test.setStaleLockTime(0);
    return !test.tryLock(0) && test.error() == QLockFile::LockFailedError;
}

void Link::openSerial(const QString &port) {
    close();
    lock = std::make_unique<QLockFile>(lockPath(port));
    lock->setStaleLockTime(0);
    if (!lock->tryLock(0) && lock->error() == QLockFile::LockFailedError) {
        lock.reset();
        emit closed(tr("%1 is al open in een ander venster").arg(port));
        return;
    }
    active = true;
    serial = new QSerialPort(port, this);
    serial->setBaudRate(QSerialPort::Baud115200);
    if (!serial->open(QIODevice::ReadWrite)) {
        const QString reason = serial->error() == QSerialPort::PermissionError
            ? tr("%1 is al in gebruik, bijvoorbeeld door XDR-GTK").arg(port) : serial->errorString();
        drop();
        emit closed(reason);
        return;
    }
    // Deze lijnen bedienen op een ESP32-bordje reset en BOOT. Eerst RTS en dan DTR: zo start de tuner niet opnieuw
    serial->setRequestToSend(false);
    serial->setDataTerminalReady(false);
    device = serial;
    connect(serial, &QSerialPort::readyRead, this, &Link::read);
    connect(serial, &QSerialPort::errorOccurred, this, [this](QSerialPort::SerialPortError error) {
        if (error == QSerialPort::ResourceError || error == QSerialPort::ReadError || error == QSerialPort::WriteError
            || error == QSerialPort::DeviceNotFoundError || error == QSerialPort::PermissionError)
            fail(tr("USB-verbinding weg"));
    });
    usable = true;
    emit ready();
}

void Link::openNetwork(const QString &host, quint16 port, const QString &secret) {
    close();
    active = true;
    password = secret.toUtf8();
    netPort = port;
    timeout.start();
    lookup = QHostInfo::lookupHost(host, this, [this](const QHostInfo &info) {
        lookup = -1;
        // Zelf alle adressen langs, IPv4 eerst: "localhost" is ook een IPv6-adres, waar de simulator niet op luistert
        for (const auto &address : info.addresses())
            addresses.insert(address.protocol() == QAbstractSocket::IPv4Protocol ? 0 : addresses.size(), address);
        tryNextAddress(info.errorString());
    });
}

void Link::tryNextAddress(const QString &problem) {
    if (addresses.isEmpty()) return fail(problem);
    if (socket) {
        socket->disconnect(this);
        socket->deleteLater();
    }
    socket = new QTcpSocket(this);
    device = socket;
    connect(socket, &QTcpSocket::readyRead, this, &Link::read);
    connect(socket, &QTcpSocket::disconnected, this, [this] { fail(tr("De tuner heeft de verbinding verbroken")); });
    connect(socket, &QTcpSocket::errorOccurred, this, [this](QAbstractSocket::SocketError error) {
        if (error == QAbstractSocket::RemoteHostClosedError) return;      // Daarna volgt disconnected
        if (socket->state() == QAbstractSocket::ConnectedState) fail(socket->errorString());
        else tryNextAddress(error == QAbstractSocket::ConnectionRefusedError
            ? tr("Op dit adres luistert geen tuner") : socket->errorString());
    });
    socket->connectToHost(addresses.takeFirst(), netPort);
}

void Link::read() {
    buffer += device->readAll();
    emit received();
    if (buffer.size() > 100000) buffer.clear();              // Geen tuner: hier komen nooit regels uit
    qsizetype end;
    while (device && (end = buffer.indexOf('\n')) >= 0) {
        const QByteArray text = buffer.startsWith('#') ? buffer.left(end) : buffer.left(end).trimmed();
        buffer.remove(0, end + 1);
        if (usable) {
            emit line(text);
        } else if (!greeted) {                               // Aanmelden zoals XDR-GTK: SHA-1 van zout en wachtwoord
            greeted = true;
            socket->write(QCryptographicHash::hash(text + password, QCryptographicHash::Sha1).toHex() + '\n');
        } else if (text.startsWith('a')) {
            fail(tr("Het wachtwoord klopt niet"));
        } else if (text.startsWith('o')) {
            timeout.stop();
            usable = true;
            emit ready();
        }
    }
}

void Link::send(const QByteArray &text) {
    if (usable) device->write(text + '\n');
}

void Link::setSpeed(qint32 baud) {
    if (!serial || serial->baudRate() == baud) return;
    serial->waitForBytesWritten(200);
    serial->setBaudRate(baud);
}

void Link::resetBoard() {
    if (!serial) return;
    serial->setDataTerminalReady(false);                     // BOOT los: anders start hij in de flashstand
    serial->setRequestToSend(true);
    buffer.clear();
    QTimer::singleShot(100, serial, [port = serial] { port->setRequestToSend(false); });
}

void Link::close() {
    if (!active) return;
    if (usable) {                                            // Netjes afmelden
        device->disconnect(this);                            // Een fout hierbij is geen nieuws meer, ook niet voor een venster dat sluit
        device->write("X\n");
        if (serial) serial->waitForBytesWritten(300); else socket->waitForBytesWritten(300);
    }
    drop();
}

void Link::fail(const QString &reason) {
    if (!active) return;
    drop();
    emit closed(reason);
}

void Link::drop() {
    timeout.stop();
    if (lookup >= 0) QHostInfo::abortHostLookup(lookup);
    lookup = -1;
    addresses.clear();
    active = false;
    device = nullptr;
    usable = greeted = false;
    buffer.clear();
    for (QIODevice *old : {static_cast<QIODevice *>(serial), static_cast<QIODevice *>(socket)}) {
        if (!old) continue;
        old->disconnect(this);
        old->close();
        old->deleteLater();
    }
    serial = nullptr;
    socket = nullptr;
    lock.reset();
}
