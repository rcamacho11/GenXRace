#include "store/Database.h"

#include <QAtomicInt>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSqlError>
#include <QSqlQuery>

#include <algorithm>

namespace genxrace {

namespace {

QAtomicInt connectionCounter;

// genxrace.db.bak-v<version>
const QRegularExpression kBackupName(QStringLiteral("^(.+)\\.bak-v(\\d+)$"));

} // namespace

Database::Database()
    : m_name(QStringLiteral("genxrace-%1").arg(connectionCounter.fetchAndAddRelaxed(1)))
{
}

Database::~Database()
{
    close();
}

QString Database::defaultMigrationsDir()
{
    return QStringLiteral(":/genxrace/migrations");
}

QList<Database::Migration> Database::migrations(const QString &dir)
{
    static const QRegularExpression name(QStringLiteral("^(\\d{4})_.+\\.sql$"));
    QList<Migration> list;
    const QStringList files = QDir(dir).entryList({QStringLiteral("*.sql")}, QDir::Files, QDir::Name);
    for (const QString &f : files) {
        const auto m = name.match(f);
        if (m.hasMatch())
            list.append({m.captured(1).toInt(), QDir(dir).filePath(f)});
    }
    std::sort(list.begin(), list.end(),
              [](const Migration &a, const Migration &b) { return a.version < b.version; });
    return list;
}

int Database::latestVersion(const QString &migrationsDir)
{
    const auto list = migrations(migrationsDir);
    return list.isEmpty() ? 0 : list.last().version;
}

QStringList Database::splitStatements(const QString &sql)
{
    QStringList out;
    QString current;
    QString word;
    int blockDepth = 0;
    bool inTrigger = false;
    const int n = int(sql.size());

    auto endWord = [&] {
        if (word.isEmpty())
            return;
        const QString upper = word.toUpper();
        if (upper == QLatin1String("TRIGGER"))
            inTrigger = true;
        else if (inTrigger && upper == QLatin1String("BEGIN"))
            ++blockDepth;
        else if (inTrigger && upper == QLatin1String("END") && blockDepth > 0)
            --blockDepth;
        word.clear();
    };

    for (int i = 0; i < n; ++i) {
        const QChar c = sql.at(i);
        // -- comment to end of line
        if (c == QLatin1Char('-') && i + 1 < n && sql.at(i + 1) == QLatin1Char('-')) {
            endWord();
            while (i < n && sql.at(i) != QLatin1Char('\n'))
                ++i;
            current += QLatin1Char('\n');
            continue;
        }
        // quoted text: '...', "...", with doubled quotes as escapes
        if (c == QLatin1Char('\'') || c == QLatin1Char('"')) {
            endWord();
            current += c;
            for (++i; i < n; ++i) {
                current += sql.at(i);
                if (sql.at(i) == c) {
                    if (i + 1 < n && sql.at(i + 1) == c) {
                        current += sql.at(++i);
                        continue;
                    }
                    break;
                }
            }
            continue;
        }
        if (c.isLetterOrNumber() || c == QLatin1Char('_')) {
            word += c;
            current += c;
            continue;
        }
        endWord();
        if (c == QLatin1Char(';') && blockDepth == 0) {
            const QString statement = current.trimmed();
            if (!statement.isEmpty())
                out.append(statement);
            current.clear();
            inTrigger = false;
            continue;
        }
        current += c;
    }
    endWord();
    const QString rest = current.trimmed();
    if (!rest.isEmpty())
        out.append(rest);
    return out;
}

bool Database::fail(const QString &message)
{
    m_error = message;
    return false;
}

bool Database::exec(const QString &sql)
{
    QSqlQuery q(connection());
    if (!q.exec(sql))
        return fail(QStringLiteral("%1\n%2").arg(q.lastError().text(), sql.left(200)));
    return true;
}

bool Database::openConnection(bool readOnly)
{
    QSqlDatabase db = QSqlDatabase::contains(m_name) ? QSqlDatabase::database(m_name, false)
                                                     : QSqlDatabase::addDatabase(QStringLiteral("QSQLITE"), m_name);
    db.close();
    db.setDatabaseName(m_file);
    db.setConnectOptions(readOnly ? QStringLiteral("QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=2000")
                                  : QStringLiteral("QSQLITE_BUSY_TIMEOUT=2000"));
    if (!db.open())
        return fail(db.lastError().text());
    m_readOnly = readOnly;
    return true;
}

bool Database::open(const QString &file, const QString &migrationsDir)
{
    close();
    m_error.clear();
    m_file = QDir::cleanPath(QFileInfo(file).absoluteFilePath());

    const auto pending = migrations(migrationsDir);
    if (pending.isEmpty())
        return fail(QStringLiteral("No migrations found in %1").arg(migrationsDir));
    const int latest = pending.last().version;

    if (!QDir().mkpath(QFileInfo(m_file).absolutePath()))
        return fail(QStringLiteral("Cannot create the folder for %1").arg(m_file));
    const bool existed = QFileInfo(m_file).size() > 0;

    if (!openConnection(false))
        return false;

    // auto_vacuum only takes effect before the first table exists, so set it on a new file.
    if (!existed && !exec(QStringLiteral("PRAGMA auto_vacuum = INCREMENTAL")))
        return false;

    const int version = schemaVersion();
    if (version > latest) {
        // An older GenXRace on newer data: never write to it.
        if (!openConnection(true) || !exec(QStringLiteral("PRAGMA query_only = ON")))
            return false;
        return exec(QStringLiteral("PRAGMA foreign_keys = ON"));
    }

    for (const char *pragma : {"PRAGMA foreign_keys = ON", "PRAGMA journal_mode = WAL",
                               "PRAGMA synchronous = NORMAL", "PRAGMA busy_timeout = 2000"}) {
        if (!exec(QString::fromLatin1(pragma)))
            return false;
    }

    if (version < latest && existed && !backup(version))
        return false;

    QSqlDatabase db = connection();
    for (const Migration &m : pending) {
        if (m.version <= version)
            continue;
        QFile f(m.path);
        if (!f.open(QIODevice::ReadOnly))
            return fail(QStringLiteral("Cannot read %1").arg(m.path));
        const QStringList statements = splitStatements(QString::fromUtf8(f.readAll()));

        if (!db.transaction())
            return fail(db.lastError().text());
        for (const QString &s : statements) {
            if (!exec(s)) {
                const QString error = m_error;
                db.rollback();
                return fail(QStringLiteral("Migration %1 failed: %2").arg(m.version).arg(error));
            }
        }
        if (!exec(QStringLiteral("PRAGMA user_version = %1").arg(m.version))) {
            db.rollback();
            return false;
        }
        if (!db.commit())
            return fail(db.lastError().text());
    }
    return true;
}

bool Database::backup(int fromVersion)
{
    const QString target = QStringLiteral("%1.bak-v%2").arg(m_file).arg(fromVersion);
    QFile::remove(target);
    QString quoted = target;
    quoted.replace(QLatin1Char('\''), QStringLiteral("''"));
    if (!exec(QStringLiteral("VACUUM INTO '%1'").arg(quoted)))
        return fail(QStringLiteral("Backup before migrating failed: %1").arg(m_error));
    pruneBackups();
    return true;
}

void Database::pruneBackups()
{
    // Keep the last two backups.
    const QFileInfo info(m_file);
    QDir dir = info.absoluteDir();
    QList<QPair<int, QString>> found;
    const QStringList files =
        dir.entryList({info.fileName() + QStringLiteral(".bak-v*")}, QDir::Files);
    for (const QString &f : files) {
        const auto m = kBackupName.match(f);
        if (m.hasMatch())
            found.append({m.captured(2).toInt(), dir.filePath(f)});
    }
    std::sort(found.begin(), found.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    for (int i = 2; i < found.size(); ++i)
        QFile::remove(found.at(i).second);
}

void Database::close()
{
    if (QSqlDatabase::contains(m_name)) {
        {
            QSqlDatabase db = QSqlDatabase::database(m_name, false);
            db.close();
        }
        QSqlDatabase::removeDatabase(m_name);
    }
    m_readOnly = false;
}

bool Database::isOpen() const
{
    return QSqlDatabase::contains(m_name) && QSqlDatabase::database(m_name, false).isOpen();
}

int Database::schemaVersion() const
{
    QSqlQuery q(connection());
    if (q.exec(QStringLiteral("PRAGMA user_version")) && q.next())
        return q.value(0).toInt();
    return -1;
}

QSqlDatabase Database::connection() const
{
    return QSqlDatabase::database(m_name, false);
}

} // namespace genxrace
