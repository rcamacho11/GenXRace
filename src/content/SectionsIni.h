#pragma once

#include "store/SessionStore.h"

#include <QByteArray>
#include <QList>
#include <QString>

namespace genxrace {

// data/sections.ini: [SECTION_n] with IN, OUT and TEXT, positions normalised to the lap.
// Names are kept exactly as AC writes them ("Hawtorns Bend" included); an empty TEXT becomes
// "Turn n" with n counted from 1.
class SectionsIni
{
public:
    static QList<CornerInfo> parse(const QByteArray &text);
    static QList<CornerInfo> readFile(const QString &path);
};

} // namespace genxrace
