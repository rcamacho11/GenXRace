#pragma once

#include <QString>

namespace genxrace {

// Where GenXRace keeps its data: genxrace.db, its backups and settings.ini.
//
//   GenXRace.exe                  %LOCALAPPDATA%\GenXRace\
//   GenXRace.exe --profile dev    %LOCALAPPDATA%\GenXRace\profiles\dev\
//
// The app and genxrace-seed both resolve the folder here, so they always agree. Nothing in
// this class creates or writes anything; ensureRoot() is the only call that touches the disk.
class DataPaths
{
public:
    // %LOCALAPPDATA%\GenXRace, the real driver's data.
    static QString realRoot();

    // a-z, 0-9 and dash, 1 to 32 characters.
    static bool isValidProfileName(const QString &name);
    static QString profileNameRule();

    // An empty name is the real data folder. An invalid name gives isValid() == false.
    static DataPaths forProfile(const QString &profile);

    // A data folder at an explicit path, for tests and temporary folders.
    static DataPaths at(const QString &root, const QString &profile = QString());

    bool isValid() const { return !m_root.isEmpty(); }
    QString root() const { return m_root; }
    QString profile() const { return m_profile; }
    bool isProfile() const { return !m_profile.isEmpty(); }

    QString databaseFile() const;
    QString settingsFile() const;

    // True when root() is the real %LOCALAPPDATA%\GenXRace folder, however it is spelled.
    bool isRealRoot() const;

    // "GenXRace", or "GenXRace (dev)" on a profile.
    QString windowTitle() const;

    // Creates root() if it is missing. Returns false if it cannot.
    bool ensureRoot() const;

private:
    QString m_root;
    QString m_profile;
};

} // namespace genxrace
