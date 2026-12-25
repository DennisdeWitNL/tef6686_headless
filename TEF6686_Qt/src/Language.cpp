#include "Language.h"

#include <QCoreApplication>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QSettings>

Language::Language(QObject *parent) : QTranslator(parent) {
    QFile file(":/en.json");
    if (!file.open(QIODevice::ReadOnly)) qFatal("en.json ontbreekt");
    const QJsonObject all = QJsonDocument::fromJson(file.readAll()).object();
    for (auto it = all.begin(); it != all.end(); ++it) english.insert(it.key(), it.value().toString());
}

QString Language::saved() { return QSettings().value("language").toString() == "nl" ? "nl" : "en"; }

void Language::save(const QString &code) { QSettings().setValue("language", code); }

void Language::use(const QString &wanted) {
    code = wanted == "nl" ? "nl" : "en";
    QLocale::setDefault(code == "nl" ? QLocale(QLocale::Dutch, QLocale::Netherlands) : QLocale(QLocale::English, QLocale::UnitedStates));
    QCoreApplication::removeTranslator(this);
    QCoreApplication::installTranslator(this);
}

QString Language::translate(const char *, const char *source, const char *, int) const {
    return code == "en" ? english.value(QString::fromUtf8(source)) : QString();     // Leeg: Qt neemt de tekst uit de broncode
}
