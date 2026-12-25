#include "Tuner.h"

#include <QRegularExpression>
#include <QTimeZone>

Tuner::Tuner(QObject *parent) : QObject(parent) { reset(); }

void Tuner::reset() {
    on = stereo = mono = mute = hasMore = false;
    khz = usn = wam = bw = fine = 0;
    mode = Unknown;
    dbf = 0;
    more = {};
    badSmooth = 40;
    scan.clear();
    mpx = {};
    crystal = {};
    clockAt.invalidate();
    clearRds();
}

void Tuner::clearRds() {
    pi.clear();
    ps = QString(8, ' ');
    rt = QString(64, ' ');
    piSure = clockFresh = false;
    pty = 0;
    ab = -1;
    rdsAt.invalidate();
    rtAt.start();
}

QString Tuner::modeName(Mode mode) {
    static const char *const names[] = {"AM", "USB", "LSB", "NFM", "CW", "RTTY", "SAM", "FM", "PSK31", ""};
    return names[mode];
}

bool Tuner::offers(Mode m) const {
    if (mode == Unknown || m == Unknown) return false;
    if (m == WFM) return true;                               // Vanaf de AM-banden: terug naar FM
    if (khz < 33000) return more.band == 5 || m == AM || m == SAM;
    return khz >= 108000 && m != PSK;
}

bool Tuner::canTuneFine() const {
    return (isAM() && more.band == 5 && isSSB()) || (isAir() && (isSSB() || mode == AM || mode == NFM));
}

QString Tuner::frequencyText() const {
    if (isAM()) return QString::number(khz) + (isSSB() ? "." + QString::number(fine / 10) : QString());
    if (!isAir()) return QString::number(khz / 1000., 'f', khz % 10 ? 3 : 2);
    int shown = khz;
    QString digit = QString::number(fine / 10);
    if (mode == AM && !fine) {                               // De kanalen van 8,33 kHz: 8 is 8,3 en 17 is 16,7 kHz
        const int part = khz % 25;
        digit = part == 8 ? "3" : part == 17 ? "7" : "0";
        if (part == 17) shown--;
    }
    return QString::number(shown / 1000., 'f', 3) + (canTuneFine() ? digit : QString());
}

QString Tuner::radioText() const {
    QString text = rt.section('\r', 0, 0);
    while (text.endsWith(' ')) text.chop(1);
    return text;
}

QDateTime Tuner::clock() const { return clockBase.addMSecs(clockAt.elapsed()); }

void Tuner::rdsGroup(const QByteArray &hex) {
    const auto word = [&](int i) { return hex.mid(i * 4, 4).toInt(nullptr, 16); };
    const int errors = hex.mid(12, 2).toInt(nullptr, 16);
    const bool badB = (errors & 3) > 1, badC = (errors >> 2 & 3) > 1, badD = (errors >> 4 & 3) > 1;
    rdsAt.start();
    if (badB) return;
    const int b = word(0), c = word(1), d = word(2), group = b >> 12;
    const bool versionB = b >> 11 & 1;
    pty = b >> 5 & 31;
    const auto put = [](QString &text, int at, int value) {
        const int codes[] = {value >> 8, value & 255};
        for (int code : codes) text[at++] = code == 13 ? QChar('\r') : code < 32 ? QChar(' ') : QChar(code);
    };
    if (group == 0) {
        if (!badD) put(ps, (b & 3) * 2, d);
    } else if (group == 2 && !versionB) {
        if (ab != (b >> 4 & 1)) {
            ab = b >> 4 & 1;
            rt.fill(' ');
            rtAt.start();
        }
        if (!badC) put(rt, (b & 15) * 4, c);
        if (!badD) put(rt, (b & 15) * 4 + 2, d);
    } else if (group == 4 && !versionB && !badC && !badD) {     // Datum en tijd in UTC, met de tijdzone in halve uren
        const int day = (b & 3) << 15 | c >> 1, hour = (c & 1) << 4 | d >> 12, minute = d >> 6 & 63;
        const int half = (d & 31) * (d & 32 ? -1 : 1);
        if (day > 58000 && hour < 24 && minute < 60) {
            const qint64 minutes = (qint64(day) - 40587) * 1440 + hour * 60 + minute + half * 30;
            clockBase = QDateTime::fromSecsSinceEpoch(minutes * 60, QTimeZone::utc());
            clockAt.start();
            clockFresh = true;
        }
    }
}

void Tuner::mpxLine(const QByteArray &rest) {
    const QList<QByteArray> parts = rest.split(',');
    if (parts.size() == 1) {                                 // Het antwoord op p1 of p0
        if (rest == "1" || rest == "-1") emit mpxAnswered(rest == "1");
        return;
    }
    if (parts.size() != 7) return;
    int v[6];
    for (int i = 0; i < 6; i++) {
        bool ok = false;
        v[i] = parts[i].toInt(&ok);
        if (!ok) return;
    }
    const QByteArray bins = QByteArray::fromHex(parts[6]);
    if (v[0] <= 0 || v[1] <= 0 || bins.size() < 16 || bins.size() * 2 != parts[6].size()) return;
    mpx.binKHz = v[0] / 1000. / v[1];
    mpx.polar = v[2];
    mpx.pilot = v[3] / 10.;
    mpx.rds = v[4] / 10.;
    mpx.power = v[5] / 10.;
    mpx.db.clear();
    for (char bin : bins) mpx.db << (quint8(bin) - 200) / 2.;
    emit mpxMeasured();
}

void Tuner::receive(const QByteArray &raw) {
    const QByteArray line = raw.trimmed();
    if (line.isEmpty()) return;
    const QByteArray rest = line.mid(1);
    static const QRegularExpression signal("^([sSmM])(-?[\\d.]+),(-?\\d+),(-?\\d+),(-?\\d+)");
    static const QRegularExpression station("^([0-9A-F]{4})(\\?*)$");
    static const QRegularExpression group("^[0-9A-F]{14}$");
    static const QRegularExpression point("(\\d+) = (-?\\d+)");
    bool number = false;
    const int value = rest.toInt(&number);

    switch (line[0]) {
    case 'S':
        if (const auto m = signal.match(QString::fromLatin1(rest)); m.hasMatch()) {
            stereo = m.captured(1) == "s";
            dbf = m.captured(2).toDouble();
            wam = m.captured(3).toInt();
            usn = m.captured(4).toInt();
            bw = m.captured(5).toInt();
        }
        break;
    case '$': {
        const QList<QByteArray> parts = rest.split(',');
        const int count = int(parts.size());
        if (count != 16 && count != 18) return;              // 16: firmware zonder keuze van de modulatie
        int v[18];
        for (int i = 0; i < count; i++) {
            bool ok = false;
            v[i] = parts[i].toInt(&ok);
            if (!ok) return;
        }
        more = {v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], v[9], v[10], v[11], v[12], v[13], v[14], v[15]};
        hasMore = true;
        mode = count == 18 && v[16] >= AM && v[16] < Unknown ? Mode(v[16]) : Unknown;
        fine = count == 18 ? qBound(0, v[17], 99) : 0;
        badSmooth = (badSmooth * 9 + 5) / 10 + more.badBlocks;
        break;
    }
    case 'T':
        if (!number) return;
        if (value != khz) {
            clearRds();
            fine = 0;
        }
        khz = value;
        break;
    case 't':                                                // Hetzelfde in stappen van 10 Hz
        if (!number || value < 0) return;
        khz = value / 100;
        fine = value % 100;
        break;
    case 'm':
        if (number && value < 0) emit problem(tr("deze modulatie kan niet op deze frequentie"));
        break;
    case 'i': {
        static const QRegularExpression choice("^(-?\\d{1,5}),(\\d{1,6}),([01])$");
        const auto m = choice.match(QString::fromLatin1(rest));
        if (!m.hasMatch()) return;
        crystal = {m.captured(1).toInt(), m.captured(2).toInt(), m.captured(3) == "1"};
        emit crystalKnown();
        break;
    }
    case 'p':
        mpxLine(rest);
        break;
    case 'P':
        if (const auto m = station.match(QString::fromLatin1(rest)); m.hasMatch()) {
            pi = m.captured(1);
            piSure = m.captured(2).isEmpty();
        }
        break;
    case 'R':
        if (group.match(QString::fromLatin1(rest)).hasMatch()) rdsGroup(rest);
        break;
    case 'U': {
        scan.clear();
        auto all = point.globalMatch(QString::fromLatin1(rest));
        while (all.hasNext()) {
            const auto m = all.next();
            scan.append({m.captured(1).toInt(), m.captured(2).toInt()});
        }
        emit scanned();
        break;
    }
    case 'B':
        if (number) mono = value == 1;
        break;
    case 'Y':
        if (number) mute = value == 0;
        break;
    case 'O':
        if (line == "OK" && !on) {
            on = true;
            emit connected();
        }
        break;
    case 'E':
        if (line.startsWith("ERROR:")) emit problem(QString::fromLatin1(line));
        break;
    }
    emit changed();
}
