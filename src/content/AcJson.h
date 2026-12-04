#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QString>

namespace genxrace {

// Assetto Corsa's JSON is not strict. ui_car.json can hold raw line breaks and tabs inside
// strings (the Abarth 500 EsseEsse does), a byte order mark, trailing commas, and text that is
// not UTF-8. AcJson repairs what it can before parsing.
class AcJson
{
public:
    // Control characters inside strings become spaces, trailing commas before } or ] go, a
    // leading byte order mark is dropped, and text that is not UTF-8 is read as Latin-1.
    static QByteArray repair(const QByteArray &text);

    // The top-level object, or an empty object with error set.
    static QJsonObject parse(const QByteArray &text, QString *error = nullptr);
    static QJsonObject readFile(const QString &path, QString *error = nullptr);
};

} // namespace genxrace
