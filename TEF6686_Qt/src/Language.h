#pragma once
#include <QHash>
#include <QTranslator>

// De teksten in de broncode zijn Nederlands; resources/en.json heeft bij elke tekst de Engelse. Engels is de standaard.
class Language : public QTranslator {
    Q_OBJECT
public:
    explicit Language(QObject *parent = nullptr);
    static QString saved();                  // "en" of "nl", uit de instellingen
    static void save(const QString &code);
    void use(const QString &code);           // Geldt voor wat daarna gemaakt wordt, ook voor de komma of punt in getallen
    QString current() const { return code; }

    bool isEmpty() const override { return false; }
    QString translate(const char *context, const char *source, const char *comment = nullptr, int n = -1) const override;

private:
    QHash<QString, QString> english;
    QString code;
};
