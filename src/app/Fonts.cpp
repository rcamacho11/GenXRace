#include "app/Fonts.h"

#include <QFont>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QLoggingCategory>

Q_LOGGING_CATEGORY(lcFonts, "genxrace.fonts")

namespace genxrace {

bool registerFonts()
{
    static const char *const files[] = {
        ":/qt/qml/GenXRace/assets/fonts/TitilliumWeb-Regular.ttf",
        ":/qt/qml/GenXRace/assets/fonts/TitilliumWeb-SemiBold.ttf",
        ":/qt/qml/GenXRace/assets/fonts/TitilliumWeb-Bold.ttf",
        ":/qt/qml/GenXRace/assets/fonts/MaterialSymbolsRounded.ttf",
    };

    bool ok = true;
    for (const char *file : files) {
        if (QFontDatabase::addApplicationFont(QString::fromLatin1(file)) < 0) {
            qCWarning(lcFonts) << "Could not load font" << file;
            ok = false;
        }
    }

    QFont font(kTextFamily);
    font.setPixelSize(14);
    QGuiApplication::setFont(font);
    return ok;
}

} // namespace genxrace
