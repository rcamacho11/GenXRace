#pragma once

#include <QSqlDatabase>
#include <QString>
#include <QStringList>

namespace genxrace {

// The one SQLite connection to genxrace.db (docs/database.md).
//
// open() sets the pragmas, then runs every numbered migration above PRAGMA user_version, each
// in its own transaction, after copying the file with VACUUM INTO. A file newer than this
// build (a higher user_version than it knows) is opened read-only instead.
class Database
{
public:
    Database();
    ~Database();
    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    // The migrations built into GenXRace (Qt resources).
    static QString defaultMigrationsDir();

    // Opens or creates file. Returns false and sets lastError() on any failure, leaving the
    // file as it was before the failing migration.
    bool open(const QString &file, const QString &migrationsDir = defaultMigrationsDir());
    void close();

    bool isOpen() const;
    bool isReadOnly() const { return m_readOnly; }
    QString file() const { return m_file; }
    QString lastError() const { return m_error; }

    // PRAGMA user_version of the open file.
    int schemaVersion() const;
    // The highest migration number in migrationsDir.
    static int latestVersion(const QString &migrationsDir = defaultMigrationsDir());

    QSqlDatabase connection() const;

    // Splits a migration into statements: on ';' outside quotes and comments, keeping
    // CREATE TRIGGER ... BEGIN ... END in one piece. Comments are dropped.
    static QStringList splitStatements(const QString &sql);

private:
    struct Migration
    {
        int version;
        QString path;
    };
    static QList<Migration> migrations(const QString &dir);

    bool fail(const QString &message);
    bool exec(const QString &sql);
    bool openConnection(bool readOnly);
    bool backup(int fromVersion);
    void pruneBackups();

    QString m_name;
    QString m_file;
    QString m_error;
    bool m_readOnly = false;
};

} // namespace genxrace
