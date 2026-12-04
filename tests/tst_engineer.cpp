// EngineerStream and EngineerBridge without a real Claude Code: stream-json framing, the end of a
// turn, the login check, and the command line. No network, no process of claude.exe.

#include "engineer/EngineerBridge.h"
#include "engineer/EngineerStream.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

using genxrace::EngineerBridge;
using genxrace::EngineerStream;

class TestEngineer : public QObject
{
    Q_OBJECT

private slots:
    void turnEndsOnResult()
    {
        EngineerStream s;
        // Recorded shape of Claude Code 2.1.332 stream-json output (trimmed).
        const QByteArray out =
            "{\"type\":\"system\",\"subtype\":\"init\",\"tools\":[]}\n"
            "{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"Bus Stop, \"}}}\n"
            "{\"type\":\"stream_event\",\"event\":{\"type\":\"content_block_delta\",\"delta\":{\"type\":\"text_delta\",\"text\":\"brake later.\"}}}\n";
        QVERIFY(s.feed(out).isEmpty());
        QVERIFY(s.sawInit());
        QCOMPARE(s.partial(), QStringLiteral("Bus Stop, brake later."));
        const auto turns = s.feed("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":false,\"result\":\"Bus Stop, brake later.\"}\n");
        QCOMPARE(turns.size(), 1);
        QCOMPARE(turns.first().text, QStringLiteral("Bus Stop, brake later."));
        QVERIFY(!turns.first().isError);
        QVERIFY(s.partial().isEmpty());
    }

    void linesSplitAcrossReads()
    {
        EngineerStream s;
        QVERIFY(s.feed("{\"type\":\"result\",\"is_err").isEmpty());
        const auto turns = s.feed("or\":false,\"result\":\"ok\"}\n");
        QCOMPARE(turns.size(), 1);
        QCOMPARE(turns.first().text, QStringLiteral("ok"));
    }

    void loginErrorIsRecognised()
    {
        EngineerStream s;
        const auto turns = s.feed("{\"type\":\"result\",\"subtype\":\"success\",\"is_error\":true,"
                                  "\"result\":\"Invalid API key. Please run /login\"}\n");
        QCOMPARE(turns.size(), 1);
        QVERIFY(turns.first().isError);
        QVERIFY(turns.first().needsLogin);
    }

    void assistantTextIsUsedWhenResultIsEmpty()
    {
        EngineerStream s;
        s.feed("{\"type\":\"assistant\",\"message\":{\"content\":[{\"type\":\"text\",\"text\":\"Two sentences.\"}]}}\n");
        const auto turns = s.feed("{\"type\":\"result\",\"is_error\":false}\n");
        QCOMPARE(turns.first().text, QStringLiteral("Two sentences."));
    }

    void userMessageIsOneLineOfStreamJson()
    {
        const QByteArray line = EngineerStream::userMessage(QStringLiteral("How are my tyres?\nAnd fuel?"));
        QVERIFY(line.endsWith('\n'));
        QCOMPARE(line.count('\n'), 1);
        const QJsonObject o = QJsonDocument::fromJson(line).object();
        QCOMPARE(o.value(QStringLiteral("type")).toString(), QStringLiteral("user"));
        const QJsonObject msg = o.value(QStringLiteral("message")).toObject();
        QCOMPARE(msg.value(QStringLiteral("role")).toString(), QStringLiteral("user"));
        QCOMPARE(msg.value(QStringLiteral("content")).toArray().first().toObject().value(QStringLiteral("text")).toString(),
                 QStringLiteral("How are my tyres?\nAnd fuel?"));
    }

    void commandLineHasNoToolsAndOwnRules()
    {
        EngineerBridge b;
        b.setRulesFile(QStringLiteral("C:/x/coaching-rules.md"));
        const QStringList args = b.arguments();
        QVERIFY(args.contains(QStringLiteral("-p")));
        QCOMPARE(args.at(args.indexOf(QStringLiteral("--input-format")) + 1), QStringLiteral("stream-json"));
        QCOMPARE(args.at(args.indexOf(QStringLiteral("--output-format")) + 1), QStringLiteral("stream-json"));
        QCOMPARE(args.at(args.indexOf(QStringLiteral("--tools")) + 1), QString());
        QVERIFY(args.contains(QStringLiteral("--strict-mcp-config")));
        QVERIFY(args.contains(QStringLiteral("--no-session-persistence")));
        QVERIFY(args.contains(QStringLiteral("--append-system-prompt-file")));
    }

    void missingClaudeSaysSo()
    {
        QTemporaryDir dir;
        EngineerBridge b;
        b.setProgram(dir.filePath(QStringLiteral("no-claude.exe")));
        b.setWorkDir(dir.path());
        b.setEnabled(true);
        QCOMPARE(b.state(), EngineerBridge::State::Missing);
        b.setEnabled(false);
        QCOMPARE(b.state(), EngineerBridge::State::Off);
    }

    void offDropsWhatWasQueued()
    {
        EngineerBridge b;
        b.send(QStringLiteral("debrief"), QStringLiteral("lap"));
        QCOMPARE(b.queued(), 0); // off: nothing is queued
    }
};

QTEST_GUILESS_MAIN(TestEngineer)
#include "tst_engineer.moc"
