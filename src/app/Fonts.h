#pragma once

#include <QString>

namespace genxrace {

// Family names, as the bundled font files declare them.
inline const QString kTextFamily = QStringLiteral("Titillium Web");
inline const QString kIconFamily = QStringLiteral("Material Symbols Rounded");

// Registers Titillium Web (400, 600, 700) and Material Symbols Rounded from the resources
// and makes Titillium Web the application font. Returns false if any file failed to load.
bool registerFonts();

} // namespace genxrace
