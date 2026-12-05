#include "app/AppController.h"

#include "coach/AnalysisWorker.h"
#include "content/ContentCatalog.h"
#include "app/TrackMapData.h"
#include "content/FastLaneAi.h"
#include "coach/RacingLine.h"
#include "engineer/EngineerBridge.h"
#include "store/Database.h"
#include "store/ProfileStore.h"
#include "store/SessionExporter.h"
#include "store/SessionStore.h"
#include "voice/Speaker.h"
#include "voice/VoiceWorker.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLocale>
#include <QQmlEngine>
#include <QStandardPaths>
#include <QStyleHints>
#include <QTimeZone>

#include <algorithm>
#include <cmath>

namespace genxrace {

namespace {

AppController::Options g_options;
bool g_configured = false;

const char *const kWheels[4] = {"FL", "FR", "RL", "RR"};

QString sessionTypeKey(int acType)
{
    switch (acType) {
    case 0:
        return QStringLiteral("practice");
    case 1:
        return QStringLiteral("qualify");
    case 2:
        return QStringLiteral("race");
    case 3:
        return QStringLiteral("hotlap");
    case 4:
        return QStringLiteral("time_attack");
    case 5:
        return QStringLiteral("drift");
    case 6:
        return QStringLiteral("drag");
    default:
        return QStringLiteral("unknown");
    }
}

QString sessionTypeLabel(const QString &key)
{
    if (key == QLatin1String("practice"))
        return QStringLiteral("Practice");
    if (key == QLatin1String("qualify"))
        return QStringLiteral("Qualifying");
    if (key == QLatin1String("race"))
        return QStringLiteral("Race");
    if (key == QLatin1String("hotlap"))
        return QStringLiteral("Hotlap");
    if (key == QLatin1String("time_attack"))
        return QStringLiteral("Time attack");
    if (key == QLatin1String("drift"))
        return QStringLiteral("Drift");
    if (key == QLatin1String("drag"))
        return QStringLiteral("Drag");
    return QStringLiteral("Session");
}

QString causeLabel(const QString &cause)
{
    if (cause == QLatin1String("brake_point"))
        return QStringLiteral("Brake point");
    if (cause == QLatin1String("release"))
        return QStringLiteral("Brake release");
    if (cause == QLatin1String("min_speed"))
        return QStringLiteral("Minimum speed");
    if (cause == QLatin1String("throttle"))
        return QStringLiteral("Throttle");
    if (cause == QLatin1String("coast"))
        return QStringLiteral("Coasting");
    if (cause == QLatin1String("lockup"))
        return QStringLiteral("Lockup");
    if (cause == QLatin1String("wheelspin"))
        return QStringLiteral("Wheelspin");
    if (cause == QLatin1String("gear_down") || cause == QLatin1String("gear_up"))
        return QStringLiteral("Gear");
    if (cause == QLatin1String("line_turn_in"))
        return QStringLiteral("Line at turn-in");
    if (cause == QLatin1String("line_apex"))
        return QStringLiteral("Line at the apex");
    if (cause == QLatin1String("line_exit"))
        return QStringLiteral("Line on exit");
    return QStringLiteral("Several small things");
}

// What the data shows for a cause, from this lap's metrics against the best lap's.
QString detailText(const CornerResult &lap, const std::optional<CornerResult> &best)
{
    auto diff = [](const std::optional<double> &a, const std::optional<double> &b) -> std::optional<double> {
        if (a && b)
            return *a - *b;
        return std::nullopt;
    };
    const QString &c = lap.cause;
    if (c == QLatin1String("brake_point") && best) {
        if (auto d = diff(best->brakePointM, lap.brakePointM); d && *d > 0)
            return QStringLiteral("Braking %1 m before your best lap").arg(int(std::lround(*d)));
    }
    if (c == QLatin1String("throttle") && best) {
        if (auto d = diff(lap.throttlePointM, best->throttlePointM); d && *d > 0)
            return QStringLiteral("Throttle %1 m later than your best lap").arg(int(std::lround(*d)));
    }
    if (c == QLatin1String("coast") && lap.coastS)
        return QStringLiteral("Coasting %1 s before the throttle").arg(QString::number(*lap.coastS, 'f', 1));
    if ((c == QLatin1String("min_speed") || c == QLatin1String("release")) && best) {
        if (auto d = diff(best->minSpeedKmh, lap.minSpeedKmh); d && *d > 0)
            return c == QLatin1String("release")
                ? QStringLiteral("Brake released early, %1 km/h slower at the apex").arg(int(std::lround(*d)))
                : QStringLiteral("Apex %1 km/h slower").arg(int(std::lround(*d)));
    }
    if (c == QLatin1String("lockup"))
        return QStringLiteral("Front lockup under braking");
    if (c == QLatin1String("wheelspin"))
        return QStringLiteral("Rear wheelspin on exit");
    if (c == QLatin1String("gear_down"))
        return QStringLiteral("A gear too high at the apex");
    if (c == QLatin1String("gear_up"))
        return QStringLiteral("A gear too low at the apex");
    if (c == QLatin1String("line_turn_in"))
        return QStringLiteral("Turned in inside the AI line");
    if (c == QLatin1String("line_apex"))
        return QStringLiteral("Wide of the AI line at the apex");
    if (c == QLatin1String("line_exit"))
        return QStringLiteral("Not using the track on exit");
    if (lap.minSpeedKmh)
        return QStringLiteral("Apex at %1 km/h").arg(int(std::lround(*lap.minSpeedKmh)));
    return QString();
}

// "3_clear" -> "Clear"
QString prettyWeather(const QString &preset)
{
    QString s = preset;
    const qsizetype us = s.indexOf(QLatin1Char('_'));
    if (us > 0 && s.left(us).toInt() >= 0 && s.at(0).isDigit())
        s = s.mid(us + 1);
    s.replace(QLatin1Char('_'), QLatin1Char(' '));
    if (!s.isEmpty())
        s[0] = s.at(0).toUpper();
    return s;
}

// The weather preset of the session AC is running, from its own race.ini in Documents (never the
// AC install folder). Empty when unknown.
QString currentWeatherPreset()
{
    const QString ini = QDir(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation))
                            .filePath(QStringLiteral("Assetto Corsa/cfg/race.ini"));
    QFile f(ini);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    bool inWeather = false;
    for (const QByteArray &raw : f.readAll().split('\n')) {
        const QString line = QString::fromUtf8(raw).trimmed();
        if (line.startsWith(QLatin1Char('[')))
            inWeather = line.compare(QLatin1String("[WEATHER_0]"), Qt::CaseInsensitive) == 0;
        else if (inWeather && line.startsWith(QLatin1String("NAME="), Qt::CaseInsensitive))
            return line.mid(5).trimmed();
    }
    return QString();
}

struct TyreWindow
{
    double minC;
    double maxC;
    double minPsi; // 0 when there is no psi guide
    double maxPsi;
    QString label;
};

TyreWindow tyreWindow(const QString &carClass)
{
    if (carClass == QLatin1String("GT3"))
        return {80, 100, 27.0, 28.0, QStringLiteral("Window for GT3 slicks: 80 to 100 °C, 27.0 to 28.0 psi hot")};
    if (carClass == QLatin1String("GT4") || carClass == QLatin1String("GT2") || carClass == QLatin1String("LMP")
        || carClass == QLatin1String("F1"))
        return {80, 100, 0, 0, QStringLiteral("Window for slicks: 80 to 100 °C, a starting guide")};
    if (carClass == QLatin1String("Street") || carClass == QLatin1String("Vintage"))
        return {60, 90, 0, 0, QStringLiteral("Window for road tyres: 60 to 90 °C, a starting guide")};
    return {70, 95, 0, 0, QStringLiteral("Window: 70 to 95 °C, a starting guide")};
}

QString dateText(qint64 ms)
{
    const QDateTime t = QDateTime::fromMSecsSinceEpoch(ms);
    const QDate today = QDate::currentDate();
    const QLocale en(QLocale::English);
    if (t.date() == today)
        return QStringLiteral("Today ") + t.toString(QStringLiteral("HH:mm"));
    if (t.date() == today.addDays(-1))
        return QStringLiteral("Yesterday ") + t.toString(QStringLiteral("HH:mm"));
    if (t.date().year() == today.year())
        return en.toString(t.date(), QStringLiteral("d MMM"));
    return en.toString(t.date(), QStringLiteral("d MMM yyyy"));
}

QVariantMap tile(const QString &value, const QString &sub = QString(), const QString &subTone = QStringLiteral("ink2"),
                 const QString &valueTone = QStringLiteral("ink"))
{
    return {{QStringLiteral("value"), value},
            {QStringLiteral("sub"), sub},
            {QStringLiteral("subTone"), subTone},
            {QStringLiteral("valueTone"), valueTone}};
}

// A lap's channel, shortened to at most n points for the trace chart.
QVariantList channel(const LapSamples &s, int ch, int n, double scale = 1.0)
{
    QVariantList out;
    if (s.isEmpty())
        return out;
    const int count = s.sampleCount();
    const int step = std::max(1, count / n);
    for (int i = 0; i < count; i += step)
        out.append(double(s.value(ch, i)) * scale);
    return out;
}

} // namespace

// ---------------------------------------------------------------------------
// Set-up
// ---------------------------------------------------------------------------

void AppController::configure(const Options &options)
{
    g_options = options;
    g_configured = true;
}

AppController *AppController::create(QQmlEngine *qmlEngine, QJSEngine *)
{
    auto *app = new AppController(g_configured ? g_options : Options(), qmlEngine);
    QQmlEngine::setObjectOwnership(app, QQmlEngine::CppOwnership);
    return app;
}

AppController::AppController(const Options &options, QObject *parent)
    : QObject(parent)
    , m_options(options)
{
    qRegisterMetaType<TelemetryFrame>();
    qRegisterMetaType<StaticInfo>();
    qRegisterMetaType<DriveState>();
    qRegisterMetaType<LiveState>();
    qRegisterMetaType<LapRecord>();
    qRegisterMetaType<LapSamples>();
    qRegisterMetaType<CornerMap>();
    qRegisterMetaType<CoachProfile>();
    qRegisterMetaType<QList<double>>();

    m_catalog = std::make_unique<ContentCatalog>();
    if (m_options.paths.isValid()) {
        m_settings = std::make_unique<QSettings>(m_options.paths.settingsFile(), QSettings::IniFormat);
        openDatabase();
    }
    m_engineerOn = m_settings ? m_settings->value(QStringLiteral("engineer/on"), true).toBool() : true;
    m_hud.setEngineerOn(m_engineerOn);
    m_hudOn = m_settings && m_settings->value(QStringLiteral("hud/on"), false).toBool();
    m_hudTimer.setSingleShot(true);
    connect(&m_hudTimer, &QTimer::timeout, this, &AppController::onHudTick);
    if (m_options.applyTheme)
        applyTheme();
    refreshAcInstall();
    loadProfile();
    refreshSessions();
    if (!m_sessions.isEmpty())
        loadReview(m_sessions.first().toMap().value(QStringLiteral("id")).toLongLong());
    else
        loadReview(0);
    updateLiveTiles();
    updateHud();
    startServices();
}

AppController::~AppController()
{
    stopServices();
    if (m_sessionId && m_store)
        m_store->endSession(*m_sessionId, QDateTime::currentMSecsSinceEpoch());
}

void AppController::openDatabase()
{
    if (!m_options.paths.ensureRoot()) {
        m_dbError = QStringLiteral("Cannot create %1").arg(QDir::toNativeSeparators(m_options.paths.root()));
        return;
    }
    m_db = std::make_unique<Database>();
    if (!m_db->open(m_options.paths.databaseFile())) {
        m_dbError = m_db->lastError();
        m_db.reset();
        return;
    }
    m_store = std::make_unique<SessionStore>(*m_db);
    m_profiles = std::make_unique<ProfileStore>(*m_db);
}

bool AppController::readOnly() const
{
    return m_db && m_db->isReadOnly();
}

void AppController::applyTheme()
{
    const QString theme = m_settings ? m_settings->value(QStringLiteral("ui/theme"), QStringLiteral("light")).toString()
                                     : QStringLiteral("light");
    auto *hints = QGuiApplication::styleHints();
    if (theme == QLatin1String("dark"))
        hints->setColorScheme(Qt::ColorScheme::Dark);
    else if (theme == QLatin1String("system"))
        hints->unsetColorScheme();
    else
        hints->setColorScheme(Qt::ColorScheme::Light);
}

void AppController::startServices()
{
    if (m_options.telemetry) {
        auto *reader = new TelemetryReader;
        reader->moveToThread(&m_telemetryThread);
        connect(&m_telemetryThread, &QThread::finished, reader, &QObject::deleteLater);
        connect(&m_telemetryThread, &QThread::started, reader, &TelemetryReader::start);
        connect(reader, &TelemetryReader::acRunningChanged, this, &AppController::onAcRunning);
        connect(reader, &TelemetryReader::sessionStarted, this, &AppController::onSessionStarted);
        connect(reader, &TelemetryReader::sessionEnded, this, &AppController::onSessionEnded);
        connect(reader, &TelemetryReader::liveState, this, &AppController::onLiveState);
        connect(this, &AppController::toTelemetryReference, reader, &TelemetryReader::setDeltaReference);
        connect(this, &AppController::toTelemetryCornerExits, reader, &TelemetryReader::setCornerExits);
        m_telemetry = reader;

        auto *analysis = new AnalysisWorker;
        analysis->moveToThread(&m_analysisThread);
        connect(&m_analysisThread, &QThread::finished, analysis, &QObject::deleteLater);
        connect(&m_analysisThread, &QThread::started, analysis, &AnalysisWorker::start);
        connect(reader, &TelemetryReader::cornerDone, analysis, &AnalysisWorker::onCornerDone);
        connect(reader, &TelemetryReader::lapCompleted, analysis, &AnalysisWorker::onLap);
        connect(reader, &TelemetryReader::driveState, analysis, &AnalysisWorker::onDriveState);
        connect(this, &AppController::toAnalysisSetup, analysis, &AnalysisWorker::setup);
        connect(this, &AppController::toAnalysisEngineerOn, analysis, &AnalysisWorker::setEngineerOn);
        connect(this, &AppController::toAnalysisCallsOn, analysis, &AnalysisWorker::setCallsOn);
        connect(this, &AppController::toAnalysisVerbosity, analysis, &AnalysisWorker::setVerbosity);
        connect(this, &AppController::toAnalysisSay, analysis, &AnalysisWorker::say);
        connect(this, &AppController::toAnalysisClear, analysis, &AnalysisWorker::clear);
        connect(analysis, &AnalysisWorker::callMade, this, &AppController::onCallMade);
        connect(analysis, &AnalysisWorker::lapAnalyzed, this, &AppController::onLapAnalyzed);
        connect(analysis, &AnalysisWorker::itemDone, this, &AppController::onItemDone);
        connect(analysis, &AnalysisWorker::speakNow, this, &AppController::onSpeakNow);
        m_analysis = analysis;

        // Lower priority for the polling thread too: AC wins any contention.
        m_telemetryThread.start(QThread::LowPriority);
        m_analysisThread.start(QThread::LowPriority);
        emit toAnalysisEngineerOn(m_engineerOn);
        emit toAnalysisCallsOn(settings().value(QStringLiteral("calls")).toBool());
        emit toAnalysisVerbosity(settings().value(QStringLiteral("verbosity")).toString());
    }

    if (m_options.voice) {
        auto *voice = new VoiceWorker;
        voice->moveToThread(&m_voiceThread);
        connect(&m_voiceThread, &QThread::finished, voice, &QObject::deleteLater);
        const QString models = VoiceWorker::findModelsDir();
        connect(&m_voiceThread, &QThread::started, voice, [voice, models] { voice->init(models); });
        connect(voice, &VoiceWorker::status, this, [this](const QVariantMap &s) {
            m_voiceStatus = s;
            emit settingsChanged();
        });
        connect(voice, &VoiceWorker::devices, this, [this](const QStringList &mics) {
            m_microphones = mics;
            emit settingsChanged();
        });
        connect(voice, &VoiceWorker::transcribed, this, &AppController::onTranscribed);
        connect(voice, &VoiceWorker::listenFailed, this, [this](const QString &reason) {
            m_listenNote = reason;
            emit listeningChanged();
        });
        connect(this, &AppController::toVoiceSpeak, voice, &VoiceWorker::speak);
        connect(this, &AppController::toVoiceStop, voice, &VoiceWorker::stopSpeaking);
        connect(this, &AppController::toVoiceEngineerOn, voice, &VoiceWorker::setEngineerOn);
        connect(this, &AppController::toVoicePrepare, voice, &VoiceWorker::prepare);
        connect(this, &AppController::toVoicePause, voice, &VoiceWorker::pauseSpeaking);
        connect(this, &AppController::toVoiceResume, voice, &VoiceWorker::resumeSpeaking);
        // The debrief ends when it has been spoken, replaced by a live call, or stopped by push-to-talk.
        connect(voice, &VoiceWorker::spoke, this, [this](qint64 id, bool) {
            if (id == kDebriefSpeechId)
                setDebriefPlayback(QStringLiteral("idle"));
        });
        connect(this, &AppController::toVoiceListen, voice, &VoiceWorker::startListening);
        connect(this, &AppController::toVoiceStopListening, voice, &VoiceWorker::stopListening);
        if (m_analysis) {
            connect(m_analysis, &AnalysisWorker::speakNow, this, [this](qint64 id, const QString &text) {
                const QVariantMap s = settings();
                emit toVoiceSpeak(id, text, s.value(QStringLiteral("voiceId")).toInt(),
                                  s.value(QStringLiteral("rate")).toDouble(), s.value(QStringLiteral("volume")).toDouble());
            });
            // Calls wait in the queue for a gap between braking zones; build their audio meanwhile.
            connect(m_analysis, &AnalysisWorker::queued, this, [this](const QString &text) {
                const QVariantMap s = settings();
                emit toVoicePrepare(text, s.value(QStringLiteral("voiceId")).toInt(),
                                    s.value(QStringLiteral("rate")).toDouble());
            });
            // Only live calls go back to the speech scheduler, never the debrief.
            connect(voice, &VoiceWorker::spoke, m_analysis, [a = m_analysis.data()](qint64 id, bool spoken) {
                if (id != kDebriefSpeechId)
                    a->spokenDone(id, spoken);
            });
        }
        m_voice = voice;
        m_voiceThread.start(QThread::LowPriority);
        // Queued behind init: Kokoro loads now when the switch is on, not on the first call.
        emit toVoiceEngineerOn(m_engineerOn);
    } else if (m_analysis) {
        // No voice: every item counts as shown, not spoken.
        connect(m_analysis, &AnalysisWorker::speakNow, m_analysis, [a = m_analysis.data()](qint64 id, const QString &) {
            a->spokenDone(id, false);
        }, Qt::QueuedConnection);
    }

    if (m_options.engineer) {
        m_engineer = new EngineerBridge(this);
        const QString workDir = QDir(QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation))
                                    .filePath(QStringLiteral("GenXRace/engineer"));
        QDir().mkpath(workDir);
        // The rules ship inside GenXRace and are written out for Claude Code to read.
        const QString rules = QDir(workDir).filePath(QStringLiteral("coaching-rules.md"));
        QFile src(QStringLiteral(":/genxrace/engineer/coaching-rules.md"));
        if (src.open(QIODevice::ReadOnly)) {
            const QByteArray text = src.readAll();
            QFile dst(rules);
            if (dst.open(QIODevice::WriteOnly | QIODevice::Truncate))
                dst.write(text);
        }
        m_engineer->setWorkDir(workDir);
        m_engineer->setRulesFile(rules);
        m_engineer->setProgram(EngineerBridge::findClaude(
            m_settings ? m_settings->value(QStringLiteral("engineer/claudePath")).toString() : QString()));
        connect(m_engineer, &EngineerBridge::stateChanged, this, &AppController::engineerChanged);
        connect(m_engineer, &EngineerBridge::reply, this, &AppController::onEngineerReply);
        connect(m_engineer, &EngineerBridge::failed, this, [this](const QString &kind, const QString &error, const QVariantMap &) {
            if (kind == QLatin1String("answer"))
                addFeed(QStringLiteral("engineer"), QStringLiteral("answer"), QStringLiteral("no answer"), error,
                        QDateTime::currentMSecsSinceEpoch());
        });
        // Off at start-up means Claude Code is not launched at all.
        m_engineer->setEnabled(m_engineerOn);
    }

    if (m_options.input) {
        m_input = new InputBinder(this);
        if (m_settings)
            m_input->setBinding(InputBinding::parse(m_settings->value(QStringLiteral("ptt/binding")).toString()));
        m_input->setEnabled(m_engineerOn);
        connect(m_input, &InputBinder::pressed, this, &AppController::onPttPressed);
        connect(m_input, &InputBinder::released, this, &AppController::onPttReleased);
        connect(m_input, &InputBinder::captured, this, [this](const QString &binding, const QString &text) {
            m_bindCandidate = binding;
            m_bindCandidateText = text;
            emit bindChanged();
        });
        m_input->start();
    }
}

void AppController::stopServices()
{
    if (m_input)
        m_input->stop();
    if (m_engineer)
        m_engineer->setEnabled(false);
    if (m_telemetry)
        QMetaObject::invokeMethod(m_telemetry, &TelemetryReader::stop, Qt::BlockingQueuedConnection);
    for (QThread *t : {&m_telemetryThread, &m_analysisThread, &m_voiceThread}) {
        if (t->isRunning()) {
            t->quit();
            t->wait(3000);
        }
    }
}

// ---------------------------------------------------------------------------
// Formatting
// ---------------------------------------------------------------------------

QString AppController::formatLap(int ms)
{
    if (ms <= 0)
        return QStringLiteral("-:--.---");
    return QStringLiteral("%1:%2.%3")
        .arg(ms / 60000)
        .arg((ms / 1000) % 60, 2, 10, QLatin1Char('0'))
        .arg(ms % 1000, 3, 10, QLatin1Char('0'));
}

QString AppController::formatDelta(int ms)
{
    const QString s = QString::number(std::abs(ms) / 1000.0, 'f', 3);
    return (ms < 0 ? QStringLiteral("-") : QStringLiteral("+")) + s;
}

static QString sectorText(int ms)
{
    if (ms <= 0)
        return QStringLiteral("--");
    if (ms >= 60000)
        return AppController::formatLap(ms);
    return QString::number(ms / 1000.0, 'f', 3);
}

// ---------------------------------------------------------------------------
// Engineer state
// ---------------------------------------------------------------------------

QString AppController::engineerState() const
{
    if (!m_engineerOn)
        return QStringLiteral("off");
    if (!m_engineer)
        return QStringLiteral("ready");
    return EngineerBridge::stateKey(m_engineer->state());
}

QString AppController::engineerStateText() const
{
    const QString s = engineerState();
    if (s == QLatin1String("off"))
        return QStringLiteral("Engineer off");
    if (s == QLatin1String("starting"))
        return QStringLiteral("Engineer starting");
    if (s == QLatin1String("busy"))
        return QStringLiteral("Engineer thinking");
    if (s == QLatin1String("restarting"))
        return QStringLiteral("Engineer restarting");
    if (s == QLatin1String("needs_login"))
        return QStringLiteral("Needs login");
    if (s == QLatin1String("missing"))
        return QStringLiteral("Claude Code not found");
    return QStringLiteral("Engineer ready");
}

QString AppController::engineerDetail() const
{
    const QString s = engineerState();
    if (s == QLatin1String("off"))
        return QStringLiteral("Off. Claude Code is stopped while the race engineer is off.");
    if (!m_engineer)
        return QStringLiteral("Claude Code is not started in this run.");
    if (!m_engineer->detail().isEmpty())
        return m_engineer->detail();
    if (s == QLatin1String("ready") || s == QLatin1String("busy"))
        return QStringLiteral("Connected, started with GenXRace");
    return engineerStateText();
}

void AppController::setEngineerOn(bool on)
{
    if (on == m_engineerOn)
        return;
    m_engineerOn = on;
    if (m_settings)
        m_settings->setValue(QStringLiteral("engineer/on"), on);
    m_hud.setEngineerOn(on);
    if (m_engineer)
        m_engineer->setEnabled(on);
    if (m_input)
        m_input->setEnabled(on);
    emit toAnalysisEngineerOn(on);
    emit toVoiceEngineerOn(on);
    if (!on) {
        emit toVoiceStop();
        if (m_listening) {
            m_listening = false;
            emit toVoiceStopListening(false);
            emit listeningChanged();
        }
    }
    emit engineerOnChanged();
    emit engineerChanged();
    updateLiveTiles();
    updateHud();
}

void AppController::restartEngineer()
{
    if (!m_engineer)
        return;
    m_engineer->setProgram(EngineerBridge::findClaude(
        m_settings ? m_settings->value(QStringLiteral("engineer/claudePath")).toString() : QString()));
    m_engineer->restart();
}

// ---------------------------------------------------------------------------
// Settings
// ---------------------------------------------------------------------------

QVariantMap AppController::settings() const
{
    auto get = [this](const char *key, const QVariant &def) {
        return m_settings ? m_settings->value(QLatin1String(key), def) : def;
    };
    const InputBinding b = InputBinding::parse(get("ptt/binding", QString()).toString());
    int voiceId = get("voice/id", Speaker::kDefaultVoice).toInt();
    QString voiceName;
    int voiceIndex = 0;
    const auto list = Speaker::voices();
    for (int i = 0; i < list.size(); ++i) {
        if (list.at(i).id == voiceId) {
            voiceIndex = i;
            voiceName = list.at(i).label.section(QLatin1Char(' '), 0, 0);
        }
    }
    return {{QStringLiteral("verbosity"), get("engineer/verbosity", QStringLiteral("normal"))},
            {QStringLiteral("debrief"), get("engineer/debrief", true).toBool()},
            {QStringLiteral("calls"), get("engineer/calls", true).toBool()},
            {QStringLiteral("beep"), get("ptt/beep", true).toBool()},
            {QStringLiteral("mic"), get("ptt/mic", QString())},
            {QStringLiteral("bindingSet"), b.isValid()},
            {QStringLiteral("bindingButton"), b.isValid() ? b.buttonText() : QStringLiteral("No button set")},
            {QStringLiteral("bindingDevice"),
             b.isValid() ? (b.kind == QLatin1String("keyboard") ? QStringLiteral("Keyboard") : b.device)
                         : QStringLiteral("Press Change and then any button")},
            {QStringLiteral("voiceId"), voiceId},
            {QStringLiteral("voiceIndex"), voiceIndex},
            {QStringLiteral("voiceName"), voiceName},
            {QStringLiteral("volume"), get("voice/volume", 0.85).toDouble()},
            {QStringLiteral("rate"), get("voice/rate", 1.0).toDouble()},
            {QStringLiteral("theme"), get("ui/theme", QStringLiteral("light"))},
            {QStringLiteral("hudOn"), get("hud/on", false).toBool()},
            {QStringLiteral("hudLayout"), get("hud/layout", QStringLiteral("stacked"))},
            {QStringLiteral("hudPosition"), get("hud/position", QStringLiteral("topLeft"))},
            {QStringLiteral("hudCaptions"), get("hud/captions", true).toBool()},
            {QStringLiteral("hudTelemetry"), get("hud/telemetry", true).toBool()},
            {QStringLiteral("hudCorner"), get("hud/corner", true).toBool()}};
}

QVariantList AppController::voices() const
{
    QVariantList out;
    for (const Speaker::Voice &v : Speaker::voices())
        out.append(QVariantMap{{QStringLiteral("id"), v.id}, {QStringLiteral("label"), v.label}});
    return out;
}

void AppController::setSetting(const QString &key, const QVariant &value)
{
    if (!m_settings)
        return;
    static const QHash<QString, QString> keys{
        {QStringLiteral("verbosity"), QStringLiteral("engineer/verbosity")},
        {QStringLiteral("debrief"), QStringLiteral("engineer/debrief")},
        {QStringLiteral("calls"), QStringLiteral("engineer/calls")},
        {QStringLiteral("beep"), QStringLiteral("ptt/beep")},
        {QStringLiteral("mic"), QStringLiteral("ptt/mic")},
        {QStringLiteral("voiceId"), QStringLiteral("voice/id")},
        {QStringLiteral("volume"), QStringLiteral("voice/volume")},
        {QStringLiteral("rate"), QStringLiteral("voice/rate")},
        {QStringLiteral("theme"), QStringLiteral("ui/theme")},
        {QStringLiteral("hudOn"), QStringLiteral("hud/on")},
        {QStringLiteral("hudLayout"), QStringLiteral("hud/layout")},
        {QStringLiteral("hudPosition"), QStringLiteral("hud/position")},
        {QStringLiteral("hudCaptions"), QStringLiteral("hud/captions")},
        {QStringLiteral("hudTelemetry"), QStringLiteral("hud/telemetry")},
        {QStringLiteral("hudCorner"), QStringLiteral("hud/corner")},
    };
    const QString iniKey = keys.value(key);
    if (iniKey.isEmpty())
        return;
    m_settings->setValue(iniKey, value);
    if (key == QLatin1String("theme"))
        applyTheme();
    else if (key == QLatin1String("verbosity"))
        emit toAnalysisVerbosity(value.toString());
    else if (key == QLatin1String("calls"))
        emit toAnalysisCallsOn(value.toBool());
    else if (key == QLatin1String("hudOn"))
        m_hudOn = value.toBool();
    emit settingsChanged();
    updateLiveTiles();
    updateHud();
}

void AppController::previewVoice()
{
    const QVariantMap s = settings();
    emit toVoiceSpeak(0, QStringLiteral("La Source: brake ten metres later, then carry the speed to the apex."),
                      s.value(QStringLiteral("voiceId")).toInt(), s.value(QStringLiteral("rate")).toDouble(),
                      s.value(QStringLiteral("volume")).toDouble());
}

void AppController::refreshAcInstall()
{
    const QString configured = m_settings ? m_settings->value(QStringLiteral("ac/installPath")).toString() : QString();
    // The UI tests never look at the real install.
    const QString found = m_options.telemetry ? ContentCatalog::findInstall(configured)
                                              : (ContentCatalog::isInstall(configured) ? configured : QString());
    m_catalog->setInstallDir(found);
    QVariantMap ac;
    ac.insert(QStringLiteral("path"), QDir::toNativeSeparators(found.isEmpty() ? configured : found));
    ac.insert(QStringLiteral("found"), !found.isEmpty());
    if (!found.isEmpty()) {
        const ContentCatalog::Counts c = m_catalog->counts();
        ac.insert(QStringLiteral("cars"), c.cars);
        ac.insert(QStringLiteral("tracks"), c.tracks);
        ac.insert(QStringLiteral("text"),
                  QStringLiteral("%1 cars and %2 tracks found, DLC and mods included").arg(c.cars).arg(c.tracks));
    } else {
        ac.insert(QStringLiteral("text"), QStringLiteral("Assetto Corsa not found. Press Browse and pick its folder."));
    }
    m_acInstall = ac;
    emit settingsChanged();
}

void AppController::setAcFolder(const QUrl &folder)
{
    const QString path = folder.isLocalFile() ? folder.toLocalFile() : folder.toString();
    if (!ContentCatalog::isInstall(path)) {
        emit notice(QStringLiteral("That folder has no content\\cars and content\\tracks. Pick the assettocorsa folder."));
        return;
    }
    if (m_settings)
        m_settings->setValue(QStringLiteral("ac/installPath"), QDir::cleanPath(path));
    refreshAcInstall();
}

void AppController::beginBind()
{
    m_bindCandidate.clear();
    m_bindCandidateText.clear();
    emit bindChanged();
    if (m_input)
        m_input->beginCapture();
}

void AppController::cancelBind()
{
    if (m_input)
        m_input->endCapture();
    m_bindCandidate.clear();
    m_bindCandidateText.clear();
    emit bindChanged();
}

void AppController::acceptBind()
{
    if (m_input) {
        m_input->endCapture();
        if (!m_bindCandidate.isEmpty())
            m_input->setBinding(InputBinding::parse(m_bindCandidate));
    }
    if (m_settings && !m_bindCandidate.isEmpty())
        m_settings->setValue(QStringLiteral("ptt/binding"), m_bindCandidate);
    m_bindCandidate.clear();
    m_bindCandidateText.clear();
    emit bindChanged();
    emit settingsChanged();
    updateLiveTiles();
}

// ---------------------------------------------------------------------------
// Driver profile and goals
// ---------------------------------------------------------------------------

void AppController::loadProfile()
{
    m_driver.clear();
    m_goals.clear();
    if (m_profiles) {
        if (const auto p = m_profiles->profile()) {
            m_driver = {{QStringLiteral("name"), p->displayName},
                        {QStringLiteral("experience"), p->experience},
                        {QStringLiteral("notes"), p->notes}};
        }
        for (const Goal &g : m_profiles->goals()) {
            m_goals.append(QVariantMap{{QStringLiteral("id"), g.id},
                                       {QStringLiteral("focus"), g.focus},
                                       {QStringLiteral("title"), g.title},
                                       {QStringLiteral("status"), g.status}});
        }
    }
    if (m_driver.isEmpty())
        m_driver = {{QStringLiteral("name"), QString()}, {QStringLiteral("experience"), QStringLiteral("club")},
                    {QStringLiteral("notes"), QString()}};
    emit profileChanged();
}

void AppController::saveDriver(const QString &name, const QString &experience, const QString &notes)
{
    if (!m_profiles || readOnly())
        return;
    if (!m_profiles->setProfile(name.trimmed(), experience, notes.trimmed(), QDateTime::currentMSecsSinceEpoch()))
        emit notice(m_profiles->lastError());
    loadProfile();
}

void AppController::addGoal(const QString &focus, const QString &title)
{
    if (!m_profiles || readOnly() || title.trimmed().isEmpty())
        return;
    Goal g;
    g.focus = focus.isEmpty() ? QStringLiteral("other") : focus;
    g.title = title.trimmed();
    g.createdAt = QDateTime::currentMSecsSinceEpoch();
    if (!m_profiles->addGoal(g))
        emit notice(m_profiles->lastError());
    loadProfile();
}

void AppController::setGoalStatus(qint64 goalId, const QString &status)
{
    if (!m_profiles || readOnly())
        return;
    if (!m_profiles->setGoalStatus(goalId, status, QDateTime::currentMSecsSinceEpoch()))
        emit notice(m_profiles->lastError());
    loadProfile();
}

// ---------------------------------------------------------------------------
// Sessions
// ---------------------------------------------------------------------------

QString AppController::databaseSize() const
{
    if (!m_store)
        return QString();
    const double mb = m_store->databaseSizeBytes() / (1024.0 * 1024.0);
    return QStringLiteral("%1 MB").arg(QString::number(mb, 'f', mb < 10 ? 1 : 0));
}

void AppController::setFilterIndex(int index)
{
    if (index == m_filterIndex)
        return;
    m_filterIndex = index;
    refreshSessions();
}

void AppController::refreshSessions()
{
    m_sessions.clear();
    m_trackFilters.clear();
    m_trackFilters.append(QVariantMap{{QStringLiteral("id"), -1}, {QStringLiteral("name"), QStringLiteral("All tracks")}});
    m_sessionCount = 0;
    if (m_store) {
        const QList<LayoutChoice> layouts = m_store->layoutsWithSessions();
        for (const LayoutChoice &l : layouts)
            m_trackFilters.append(QVariantMap{{QStringLiteral("id"), l.id}, {QStringLiteral("name"), l.name}});
        if (m_filterIndex >= m_trackFilters.size())
            m_filterIndex = 0;
        std::optional<qint64> layout;
        if (m_filterIndex > 0)
            layout = m_trackFilters.at(m_filterIndex).toMap().value(QStringLiteral("id")).toLongLong();
        for (const SessionSummary &s : m_store->sessions()) {
            ++m_sessionCount;
            if (layout && s.trackLayoutId != *layout)
                continue;
            const auto detail = m_store->sessionDetail(s.id);
            const QString laps = s.laps == 1 ? QStringLiteral("1 lap") : QStringLiteral("%1 laps").arg(s.laps);
            m_sessions.append(QVariantMap{
                {QStringLiteral("id"), s.id},
                {QStringLiteral("track"), s.trackName},
                {QStringLiteral("sub"), QStringLiteral("%1, %2").arg(s.carName, laps)},
                {QStringLiteral("car"), s.carName},
                {QStringLiteral("carClass"), detail ? detail->carClass : QString()},
                {QStringLiteral("best"), s.bestMs ? formatLap(*s.bestMs) : QStringLiteral("No valid lap")},
                {QStringLiteral("hasBest"), bool(s.bestMs)},
                {QStringLiteral("isPb"), s.holdsPersonalBest},
                {QStringLiteral("date"), dateText(s.startedAt)},
                {QStringLiteral("type"), sessionTypeLabel(s.sessionType)},
                {QStringLiteral("running"), !s.endedAt && m_sessionId && *m_sessionId == s.id},
                {QStringLiteral("dateLong"), QLocale(QLocale::English).toString(QDateTime::fromMSecsSinceEpoch(s.startedAt).date(), QStringLiteral("d MMMM yyyy"))},
            });
        }
    }
    emit sessionsChanged();
}

bool AppController::deleteSession(qint64 sessionId)
{
    if (!m_store || readOnly())
        return false;
    if (m_sessionId && *m_sessionId == sessionId) {
        emit notice(QStringLiteral("This session is still running. End it in Assetto Corsa first."));
        return false;
    }
    if (!m_store->deleteSession(sessionId)) {
        emit notice(m_store->lastError());
        return false;
    }
    refreshSessions();
    if (m_reviewSession == sessionId)
        loadReview(m_sessions.isEmpty() ? 0 : m_sessions.first().toMap().value(QStringLiteral("id")).toLongLong());
    return true;
}

int AppController::deleteAllSessions()
{
    if (!m_store || readOnly())
        return 0;
    if (m_sessionId) {
        emit notice(QStringLiteral("A session is running. End it in Assetto Corsa first."));
        return 0;
    }
    const int n = m_store->deleteAllSessions();
    refreshSessions();
    loadReview(0);
    return std::max(0, n);
}

QUrl AppController::defaultExportFolder() const
{
    return QUrl::fromLocalFile(SessionExporter::defaultFolder());
}

bool AppController::exportSession(qint64 sessionId, const QUrl &folder, bool withSamples)
{
    if (!m_store)
        return false;
    QString error;
    const QString dir = folder.isLocalFile() ? folder.toLocalFile() : folder.toString();
    const QStringList files = SessionExporter(*m_store).exportSession(sessionId, dir, withSamples, &error);
    emit notice(files.isEmpty() ? error
                                : QStringLiteral("Exported %1 files to %2").arg(files.size()).arg(QDir::toNativeSeparators(dir)));
    return !files.isEmpty();
}

bool AppController::exportAll(const QUrl &folder, bool withSamples)
{
    if (!m_store)
        return false;
    QString error;
    const QString dir = folder.isLocalFile() ? folder.toLocalFile() : folder.toString();
    const QStringList files = SessionExporter(*m_store).exportAll(dir, withSamples, &error);
    emit notice(files.isEmpty() ? (error.isEmpty() ? QStringLiteral("Nothing to export") : error)
                                : QStringLiteral("Exported %1 files to %2").arg(files.size()).arg(QDir::toNativeSeparators(dir)));
    return !files.isEmpty();
}

void AppController::saveNotes(qint64 sessionId, const QString &notes)
{
    if (!m_store || readOnly())
        return;
    if (!m_store->setNotes(sessionId, notes))
        emit notice(m_store->lastError());
    if (m_reviewSession == sessionId)
        m_review.insert(QStringLiteral("notes"), notes);
    emit reviewChanged();
}

// ---------------------------------------------------------------------------
// Review
// ---------------------------------------------------------------------------

void AppController::openReview(qint64 sessionId)
{
    loadReview(sessionId);
    emit showPage(1);
}

void AppController::selectReviewLap(int lapNo)
{
    loadReview(m_reviewSession, lapNo);
}

void AppController::loadReview(qint64 sessionId, int lapNo)
{
    // Another session has another debrief; another lap of the same session keeps playing.
    if (sessionId != m_reviewSession)
        stopDebrief();
    m_reviewSession = sessionId;
    QVariantMap r;
    r.insert(QStringLiteral("sessionId"), sessionId);
    const auto d = (m_store && sessionId > 0) ? m_store->sessionDetail(sessionId) : std::nullopt;
    if (!d) {
        r.insert(QStringLiteral("hasSession"), false);
        r.insert(QStringLiteral("subtitle"), QStringLiteral("No session yet. Drive a few laps in Assetto Corsa."));
        m_review = r;
        emit reviewChanged();
        return;
    }
    const SessionSummary &s = d->summary;
    const QList<LapRow> laps = m_store->laps(sessionId);
    const QLocale en(QLocale::English);
    r.insert(QStringLiteral("hasSession"), true);
    r.insert(QStringLiteral("subtitle"),
             QStringLiteral("%1, %2, %3, %4, %5")
                 .arg(s.trackName, s.carName, sessionTypeLabel(s.sessionType).toLower(),
                      laps.size() == 1 ? QStringLiteral("1 lap") : QStringLiteral("%1 laps").arg(laps.size()),
                      en.toString(QDateTime::fromMSecsSinceEpoch(s.startedAt).date(), QStringLiteral("dddd d MMMM"))));
    r.insert(QStringLiteral("notes"), s.notes);
    r.insert(QStringLiteral("trackName"), s.trackName);

    // Tiles
    const LapRow *best = nullptr;
    QList<int> valid;
    for (const LapRow &l : laps) {
        if (!l.valid)
            continue;
        valid.append(l.timeMs);
        if (!best || l.timeMs < best->timeMs)
            best = &l;
    }
    r.insert(QStringLiteral("best"), best ? tile(formatLap(best->timeMs), QStringLiteral("lap %1").arg(best->lapNo),
                                                 QStringLiteral("best"), QStringLiteral("best"))
                                          : tile(QStringLiteral("-:--.---"), QStringLiteral("no valid lap")));
    const auto theo = m_store->theoreticalBest(s.carId, s.trackLayoutId);
    // The session's own best sectors joined.
    int sessionTheo = 0;
    if (!laps.isEmpty()) {
        QList<int> bestSectors;
        for (const LapRow &l : laps) {
            if (!l.valid)
                continue;
            for (int i = 0; i < l.sectorsMs.size(); ++i) {
                if (i >= bestSectors.size())
                    bestSectors.append(l.sectorsMs.at(i));
                else
                    bestSectors[i] = std::min(bestSectors.at(i), l.sectorsMs.at(i));
            }
        }
        for (int v : bestSectors)
            sessionTheo += v;
    }
    if (sessionTheo > 0 && best) {
        r.insert(QStringLiteral("theoretical"),
                 tile(formatLap(sessionTheo),
                      QStringLiteral("%1 s on the table").arg(QString::number((best->timeMs - sessionTheo) / 1000.0, 'f', 3)),
                      QStringLiteral("good")));
    } else {
        r.insert(QStringLiteral("theoretical"), tile(theo ? formatLap(*theo) : QStringLiteral("-:--.---"),
                                                     QStringLiteral("best sectors combined")));
    }
    if (!valid.isEmpty()) {
        double sum = 0;
        for (int v : valid)
            sum += v;
        const int avg = int(std::lround(sum / valid.size()));
        const auto [mn, mx] = std::minmax_element(valid.begin(), valid.end());
        r.insert(QStringLiteral("average"), tile(formatLap(avg), QStringLiteral("valid laps only")));
        r.insert(QStringLiteral("consistency"), tile(QStringLiteral("%1 s").arg(QString::number((*mx - *mn) / 1000.0, 'f', 2)),
                                                     QStringLiteral("spread of valid laps")));
    } else {
        r.insert(QStringLiteral("average"), tile(QStringLiteral("-:--.---"), QStringLiteral("valid laps only")));
        r.insert(QStringLiteral("consistency"), tile(QStringLiteral("--"), QStringLiteral("spread of valid laps")));
    }

    // Lap chart
    QVariantList chart;
    int minMs = 0;
    int maxMs = 0;
    for (const LapRow &l : laps) {
        const bool outIn = !l.valid && (l.invalidReason == QLatin1String("pit_lane") || l.invalidReason == QLatin1String("incomplete"));
        QString kind = QStringLiteral("valid");
        if (best && l.id == best->id)
            kind = QStringLiteral("best");
        else if (outIn)
            kind = QStringLiteral("outin");
        else if (!l.valid)
            kind = QStringLiteral("cut");
        chart.append(QVariantMap{{QStringLiteral("lap"), l.lapNo}, {QStringLiteral("ms"), l.timeMs}, {QStringLiteral("kind"), kind}});
        if (!outIn && l.timeMs > 0) {
            minMs = minMs == 0 ? l.timeMs : std::min(minMs, l.timeMs);
            maxMs = std::max(maxMs, l.timeMs);
        }
    }
    r.insert(QStringLiteral("laps"), chart);
    // Axis: whole half seconds around the laps, at least 3 s tall.
    const double lo = minMs > 0 ? std::floor((minMs - 600) / 500.0) * 0.5 : 0;
    double hi = maxMs > 0 ? std::ceil((maxMs + 300) / 500.0) * 0.5 : 1;
    if (hi - lo < 3)
        hi = lo + 3;
    r.insert(QStringLiteral("chartMinS"), lo);
    r.insert(QStringLiteral("chartMaxS"), hi);

    // The lap to compare with the best: the one asked for, else the last valid lap that is not the
    // best, else the best.
    const LapRow *pick = nullptr;
    for (const LapRow &l : laps) {
        if (l.lapNo == lapNo)
            pick = &l;
    }
    if (!pick) {
        for (auto it = laps.crbegin(); it != laps.crend(); ++it) {
            if (it->valid && (!best || it->id != best->id)) {
                pick = &*it;
                break;
            }
        }
    }
    if (!pick)
        pick = best ? best : (laps.isEmpty() ? nullptr : &laps.last());
    r.insert(QStringLiteral("selectedLap"), pick ? pick->lapNo : -1);

    if (pick) {
        const auto lapSamples = m_store->samples(pick->id);
        const auto bestSamples = best ? m_store->samples(best->id) : std::nullopt;
        const bool same = best && pick->id == best->id;
        r.insert(QStringLiteral("traceTitle"),
                 same ? QStringLiteral("Best lap, lap %1").arg(pick->lapNo)
                      : QStringLiteral("Lap %1 against best lap").arg(pick->lapNo));
        r.insert(QStringLiteral("bestLegend"), best ? QStringLiteral("Best lap, %1").arg(formatLap(best->timeMs)) : QString());
        r.insert(QStringLiteral("lapLegend"),
                 same ? QString() : QStringLiteral("Lap %1, %2").arg(pick->lapNo).arg(formatLap(pick->timeMs)));
        const int points = 700;
        const LapSamples empty;
        const LapSamples &ls = lapSamples ? *lapSamples : empty;
        const LapSamples &bs = bestSamples && !same ? *bestSamples : empty;
        r.insert(QStringLiteral("lapSpeed"), channel(ls, LapSamples::Speed, points));
        r.insert(QStringLiteral("bestSpeed"), channel(bs, LapSamples::Speed, points));
        r.insert(QStringLiteral("lapBrake"), channel(ls, LapSamples::Brake, points, 100));
        r.insert(QStringLiteral("bestBrake"), channel(bs, LapSamples::Brake, points, 100));
        r.insert(QStringLiteral("lapThrottle"), channel(ls, LapSamples::Throttle, points, 100));
        r.insert(QStringLiteral("bestThrottle"), channel(bs, LapSamples::Throttle, points, 100));
        double vmax = 50;
        for (const LapSamples *x : {&ls, &bs}) {
            for (int i = 0; i < x->sampleCount(); ++i)
                vmax = std::max(vmax, double(x->value(LapSamples::Speed, i)));
        }
        r.insert(QStringLiteral("speedMax"), std::ceil(vmax / 50.0) * 50.0);

        // Corner names along the trace, and where the time went.
        const QList<CornerResultRow> rows = m_store->cornerResults(pick->id);
        const QList<CornerResultRow> bestRows = best && !same ? m_store->cornerResults(best->id) : QList<CornerResultRow>();
        QVariantList marks;
        for (const CornerResultRow &row : rows)
            marks.append(QVariantMap{{QStringLiteral("pos"), row.startPos}, {QStringLiteral("name"), row.cornerName}});
        r.insert(QStringLiteral("cornerMarks"), marks);
        QList<CornerResultRow> lost;
        for (const CornerResultRow &row : rows) {
            if (row.result.timeLostMs > 0 && !row.result.cause.isEmpty())
                lost.append(row);
        }
        std::sort(lost.begin(), lost.end(), [](const CornerResultRow &a, const CornerResultRow &b) {
            return a.result.timeLostMs > b.result.timeLostMs;
        });
        QVariantList table;
        for (const CornerResultRow &row : lost.mid(0, 5)) {
            std::optional<CornerResult> bestRes;
            for (const CornerResultRow &b : bestRows) {
                if (b.result.cornerNo == row.result.cornerNo)
                    bestRes = b.result;
            }
            table.append(QVariantMap{{QStringLiteral("corner"), row.cornerName},
                                     {QStringLiteral("lost"), QStringLiteral("%1 s").arg(QString::number(row.result.timeLostMs / 1000.0, 'f', 2))},
                                     {QStringLiteral("cause"), causeLabel(row.result.cause)},
                                     {QStringLiteral("detail"), detailText(row.result, bestRes)}});
        }
        r.insert(QStringLiteral("corners"), table);
        r.insert(QStringLiteral("trackMap"), trackMapFor(sessionId, laps, *pick, ls, rows));
    }

    // Debrief: Claude's last one in the session, else a summary from the numbers.
    QString debrief;
    for (const CallRow &c : m_store->calls(sessionId)) {
        if (c.source == QLatin1String("engineer") && c.kind == QLatin1String("debrief"))
            debrief = c.text;
    }
    r.insert(QStringLiteral("debriefFromClaude"), !debrief.isEmpty());
    if (debrief.isEmpty()) {
        if (best && valid.size() > 1)
            debrief = QStringLiteral("Best lap %1 on lap %2, %3 valid laps. No debrief from Claude was saved for this session.")
                          .arg(formatLap(best->timeMs))
                          .arg(best->lapNo)
                          .arg(valid.size());
        else
            debrief = QStringLiteral("No debrief from Claude was saved for this session.");
    }
    r.insert(QStringLiteral("debrief"), debrief);
    m_review = r;
    emit reviewChanged();
}

QVariantMap AppController::trackMapFor(qint64 sessionId, const QList<LapRow> &laps, const LapRow &pick,
                                       const LapSamples &samples, const QList<CornerResultRow> &rows)
{
    using namespace trackmap;
    QVariantMap map;
    map.insert(QStringLiteral("title"), QStringLiteral("Track map, lap %1").arg(pick.lapNo));

    // The outline is this lap's own line: no Assetto Corsa file is read, so every track works.
    const int n = samples.sampleCount();
    QVariantList outline;
    bool moved = false;
    if (n > 1) {
        const int step = std::max(1, n / 600);
        for (int i = 0; i < n; i += step) {
            const double x = samples.value(LapSamples::PosX, i);
            const double z = samples.value(LapSamples::PosZ, i);
            moved = moved || x != 0 || z != 0;
            outline.append(QVariantMap{{QStringLiteral("x"), x}, {QStringLiteral("z"), z},
                                       {QStringLiteral("pos"), double(i) / (n - 1)}});
        }
    }
    map.insert(QStringLiteral("hasOutline"), moved);
    map.insert(QStringLiteral("outline"), moved ? outline : QVariantList());

    // The AI racing line, when the install has this layout's fast_lane.ai (only ever read).
    // Kept per layout, so picking another lap does not read the file again.
    if (moved && m_catalog && m_store) {
        if (const auto d = m_store->sessionDetail(sessionId)) {
            const QString aiPath = m_catalog->fastLanePath(d->trackId, d->layout);
            const double length = (n - 1) * double(samples.stepM());
            const QString key = aiPath + QLatin1Char('|') + QString::number(length);
            if (key != m_reviewLineKey) {
                m_reviewLineKey = key;
                m_reviewLine = RacingLine();
                m_reviewLineCorners = CornerMap();
                if (!aiPath.isEmpty()) {
                    if (const auto ai = FastLaneAi::readFile(aiPath)) {
                        m_reviewLine = RacingLine::fromAi(*ai, length);
                        m_reviewLineCorners = CornerMap::build(m_catalog->sections(d->trackId, d->layout), ai, length);
                    }
                }
            }
        }
    }
    const bool haveLine = moved && !m_reviewLine.isEmpty();
    const RacingLine racing = haveLine ? m_reviewLine : RacingLine();
    const CornerMap lineCorners = haveLine ? m_reviewLineCorners : CornerMap();
    map.insert(QStringLiteral("reference"), racing.outline());
    QVariantList offLineMarks;
    // One corner against the AI line: where the lap crossed its turn-in, apex and exit, and a
    // close-up of both lines through it.
    auto lineFor = [&](int cornerNo) -> QVariantMap {
        const CoachCorner *corner = nullptr;
        for (const CoachCorner &c : lineCorners.corners()) {
            if (c.cornerNo == cornerNo)
                corner = &c;
        }
        if (!corner || corner->line.isEmpty())
            return {};
        QVariantList rows;
        QVariantList marks;
        bool anyOff = false;
        struct Check
        {
            const char *label;
            const std::optional<LineCheck> &check;
            double badSign; // +1: inside is off, -1: outside is off
        };
        for (const Check &k : {Check{"Turn-in", corner->line.turnIn, 1}, Check{"Apex", corner->line.apex, -1},
                               Check{"Exit", corner->line.exit, 1}}) {
            if (!k.check)
                continue;
            const auto off = RacingLine::offset(samples, *k.check);
            if (!off)
                continue;
            const bool bad = *off * k.badSign > RacingLine::limitM(*k.check);
            const QString value = std::abs(*off) < 0.3
                ? QStringLiteral("On the line")
                : QStringLiteral("%1 m %2").arg(QString::number(std::abs(*off), 'f', 1),
                                                 *off > 0 ? QStringLiteral("inside") : QStringLiteral("outside"));
            rows.append(QVariantMap{{QStringLiteral("label"), QString::fromLatin1(k.label)},
                                    {QStringLiteral("value"), value},
                                    {QStringLiteral("off"), bad}});
            if (bad) {
                anyOff = true;
                const QVariantMap at{{QStringLiteral("x"), k.check->x}, {QStringLiteral("z"), k.check->z}};
                marks.append(at);
                offLineMarks.append(at);
            }
        }
        if (rows.isEmpty())
            return {};
        const double from = (corner->line.turnIn ? corner->line.turnIn->atM : corner->line.apex->atM) - 60;
        const double to = (corner->line.exit ? corner->line.exit->atM : corner->line.apex->atM) + 60;
        QVariantList lap;
        const double step = samples.stepM();
        for (int i = std::max(0, int(from / step)); i <= std::min(n - 1, int(to / step)); ++i)
            lap.append(QVariantMap{{QStringLiteral("x"), samples.value(LapSamples::PosX, i)},
                                   {QStringLiteral("z"), samples.value(LapSamples::PosZ, i)},
                                   {QStringLiteral("pos"), double(i) / std::max(1, n - 1)}});
        return QVariantMap{{QStringLiteral("rows"), rows},
                           {QStringLiteral("off"), anyOff},
                           {QStringLiteral("outline"), lap},
                           {QStringLiteral("reference"), racing.outline(from, to, 150)},
                           {QStringLiteral("marks"), marks}};
    };

    QHash<qint64, const LapRow *> lapById;
    for (const LapRow &l : laps)
        lapById.insert(l.id, &l);

    // Your best time in each corner this session, on valid laps.
    struct Best
    {
        int ms = 0;
        qint64 lapId = 0;
        int lapNo = 0;
    };
    QHash<int, Best> bestCorner;
    for (const CornerTimeRow &t : m_store->cornerTimes(sessionId)) {
        const LapRow *l = lapById.value(t.lapId);
        if (!l || !l->valid)
            continue;
        const auto it = bestCorner.constFind(t.cornerNo);
        if (it == bestCorner.constEnd() || t.timeMs < it->ms)
            bestCorner.insert(t.cornerNo, Best{t.timeMs, t.lapId, l->lapNo});
    }
    // The best lap's metrics for a corner, read once per lap.
    QHash<qint64, QList<CornerResultRow>> resultsByLap;
    resultsByLap.insert(pick.id, rows);
    auto bestResult = [&](qint64 lapId, int cornerNo) -> std::optional<CornerResult> {
        if (!resultsByLap.contains(lapId))
            resultsByLap.insert(lapId, m_store->cornerResults(lapId));
        for (const CornerResultRow &r : resultsByLap.value(lapId)) {
            if (r.result.cornerNo == cornerNo)
                return r.result;
        }
        return std::nullopt;
    };

    // What was said on this lap, by corner.
    const QList<CallRow> allCalls = m_store->calls(sessionId);
    auto callsAt = [&](const QStringList &cornerNames) {
        QVariantList out;
        for (const CallRow &c : allCalls) {
            if (c.lapNo != pick.lapNo || c.cornerName.isEmpty() || !cornerNames.contains(c.cornerName))
                continue;
            const QString who = c.source == QLatin1String("coach") ? QStringLiteral("Coach")
                                : c.source == QLatin1String("driver") ? QStringLiteral("You")
                                                                      : QStringLiteral("Engineer");
            const QString meta = c.kind == QLatin1String("debrief") ? QStringLiteral("lap debrief")
                                                                     : QStringLiteral("lap %1").arg(pick.lapNo);
            out.append(QVariantMap{{QStringLiteral("source"), who},
                                   {QStringLiteral("meta"), meta},
                                   {QStringLiteral("time"), QDateTime::fromMSecsSinceEpoch(c.at).toString(QStringLiteral("HH:mm"))},
                                   {QStringLiteral("text"), c.text}});
        }
        return out;
    };
    auto summary = [&](std::optional<int> ms, const QString &rating, int bestMs, int bestLapNo) {
        if (!ms)
            return QStringLiteral("No time saved for this lap");
        if (rating == QLatin1String("fastest"))
            return QStringLiteral("Lap %1: %2, your best this session").arg(pick.lapNo).arg(seconds(*ms));
        return QStringLiteral("Lap %1: %2, %3 to your best (lap %4)")
            .arg(pick.lapNo)
            .arg(seconds(*ms), delta(*ms - bestMs))
            .arg(bestLapNo);
    };
    auto metric = [](const QString &label, const std::optional<double> &v, const std::optional<double> &best,
                     const QString &unit, int decimals, const QString &bestSuffix) {
        auto fmt = [&](double x) { return QStringLiteral("%1 %2").arg(QString::number(x, 'f', decimals), unit); };
        return QVariantMap{{QStringLiteral("label"), label},
                           {QStringLiteral("value"), v ? fmt(*v) : QStringLiteral("-")},
                           {QStringLiteral("sub"), best ? QStringLiteral("best %1%2").arg(fmt(*best), bestSuffix) : QString()}};
    };

    QVariantList corners;
    for (const CornerResultRow &row : rows) {
        const auto b = bestCorner.constFind(row.result.cornerNo);
        const bool haveBest = b != bestCorner.constEnd();
        const QString rating = rate(row.result.timeMs, haveBest ? std::optional<int>(b->ms) : std::nullopt, pick.valid);
        std::optional<CornerResult> best;
        if (haveBest && b->lapId != pick.id)
            best = bestResult(b->lapId, row.result.cornerNo);
        const CornerResult &c = row.result;
        const QVariantList metrics{
            metric(QStringLiteral("Brake point"), c.brakePointM, best ? best->brakePointM : std::nullopt,
                   QStringLiteral("m"), 0, QString()),
            metric(QStringLiteral("Minimum speed"), c.minSpeedKmh, best ? best->minSpeedKmh : std::nullopt,
                   QStringLiteral("km/h"), 0, QString()),
            metric(QStringLiteral("Full throttle"), c.fullThrottleS, best ? best->fullThrottleS : std::nullopt,
                   QStringLiteral("s"), 1, QStringLiteral(", from the apex"))};
        corners.append(QVariantMap{
            {QStringLiteral("name"), row.cornerName},
            {QStringLiteral("start"), row.startPos},
            {QStringLiteral("end"), row.endPos},
            {QStringLiteral("rating"), rating},
            {QStringLiteral("ratingLabel"), rateLabel(rating)},
            {QStringLiteral("summary"), summary(c.timeMs, rating, haveBest ? b->ms : 0, haveBest ? b->lapNo : 0)},
            {QStringLiteral("delta"), c.timeMs && haveBest ? delta(*c.timeMs - b->ms) : QString()},
            {QStringLiteral("metrics"), metrics},
            {QStringLiteral("line"), lineFor(row.result.cornerNo)},
            {QStringLiteral("calls"), callsAt({row.cornerName})}});
    }
    map.insert(QStringLiteral("corners"), corners);
    map.insert(QStringLiteral("marks"), offLineMarks);

    // Sectors: split where this lap's time reaches each sector's end, rated against your best sector.
    QVariantList sectors;
    const int count = int(pick.sectorsMs.size());
    QList<int> bestSector(count, 0);
    QList<int> bestSectorLap(count, 0);
    for (const LapRow &l : laps) {
        if (!l.valid || l.sectorsMs.size() != count)
            continue;
        for (int i = 0; i < count; ++i) {
            if (bestSector.at(i) == 0 || l.sectorsMs.at(i) < bestSector.at(i)) {
                bestSector[i] = l.sectorsMs.at(i);
                bestSectorLap[i] = l.lapNo;
            }
        }
    }
    double from = 0;
    int elapsed = 0;
    for (int i = 0; i < count; ++i) {
        const int ms = pick.sectorsMs.at(i);
        elapsed += ms;
        const double to = i == count - 1 ? 1.0 : positionAtTime(samples, elapsed);
        const std::optional<int> best = bestSector.at(i) > 0 ? std::optional<int>(bestSector.at(i)) : std::nullopt;
        const QString rating = rate(ms, best, pick.valid);
        QVariantList inside;
        QStringList names;
        for (const QVariant &v : std::as_const(corners)) {
            const QVariantMap c = v.toMap();
            const double start = c.value(QStringLiteral("start")).toDouble();
            if (start < from || start >= to)
                continue;
            names.append(c.value(QStringLiteral("name")).toString());
            const QString label = c.value(QStringLiteral("ratingLabel")).toString();
            const QString d = c.value(QStringLiteral("delta")).toString();
            inside.append(QVariantMap{{QStringLiteral("name"), c.value(QStringLiteral("name"))},
                                      {QStringLiteral("rating"), c.value(QStringLiteral("rating"))},
                                      {QStringLiteral("text"), d.isEmpty() ? label : QStringLiteral("%1, %2").arg(label, d)}});
        }
        sectors.append(QVariantMap{
            {QStringLiteral("name"), QStringLiteral("Sector %1").arg(i + 1)},
            {QStringLiteral("start"), from},
            {QStringLiteral("end"), to},
            {QStringLiteral("rating"), rating},
            {QStringLiteral("ratingLabel"), rateLabel(rating)},
            {QStringLiteral("summary"), summary(ms, rating, best ? *best : 0, bestSectorLap.at(i))},
            {QStringLiteral("corners"), inside},
            {QStringLiteral("calls"), callsAt(names)}});
        from = to;
    }
    map.insert(QStringLiteral("sectors"), sectors);
    return map;
}

void AppController::playDebrief()
{
    if (m_debriefPlayback == QLatin1String("paused")) {
        setDebriefPlayback(QStringLiteral("playing"));
        emit toVoiceResume();
        return;
    }
    if (m_debriefPlayback == QLatin1String("playing"))
        return;
    const QString text = m_review.value(QStringLiteral("debrief")).toString();
    if (text.isEmpty())
        return;
    // Pause shows at once, while the voice is still being made.
    setDebriefPlayback(QStringLiteral("playing"));
    const QVariantMap s = settings();
    emit toVoiceSpeak(kDebriefSpeechId, text, s.value(QStringLiteral("voiceId")).toInt(),
                      s.value(QStringLiteral("rate")).toDouble(), s.value(QStringLiteral("volume")).toDouble());
}

void AppController::pauseDebrief()
{
    if (m_debriefPlayback != QLatin1String("playing"))
        return;
    setDebriefPlayback(QStringLiteral("paused"));
    emit toVoicePause();
}

void AppController::stopDebrief()
{
    if (m_debriefPlayback == QLatin1String("idle"))
        return;
    setDebriefPlayback(QStringLiteral("idle"));
    emit toVoiceStop();
}

void AppController::setDebriefPlayback(const QString &state)
{
    if (state == m_debriefPlayback)
        return;
    m_debriefPlayback = state;
    emit debriefPlaybackChanged();
}

void AppController::askEngineer(const QString &question)
{
    const QString q = question.trimmed();
    if (q.isEmpty())
        return;
    if (!m_engineer || !m_engineerOn) {
        emit notice(QStringLiteral("Turn the race engineer on to ask Claude."));
        return;
    }
    QJsonObject msg{{QStringLiteral("type"), QStringLiteral("question")}, {QStringLiteral("text"), q}};
    if (m_reviewSession > 0 && m_store) {
        SessionExporter exporter(*m_store);
        QJsonObject session = exporter.sessionJson(m_reviewSession);
        // Corners and calls are enough; leave the per-lap tyre detail out to keep it short.
        msg.insert(QStringLiteral("review_of_session"), session);
    }
    msg.insert(QStringLiteral("ask"), QStringLiteral("The driver is reviewing this session off track. Answer in at most four short sentences."));
    addFeed(QStringLiteral("driver"), QStringLiteral("question"), QStringLiteral("typed in Review"), q,
            QDateTime::currentMSecsSinceEpoch());
    m_engineer->send(QStringLiteral("answer"), QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact)),
                     {{QStringLiteral("review"), true}});
}

// ---------------------------------------------------------------------------
// Live
// ---------------------------------------------------------------------------

void AppController::setWindowActive(bool active)
{
    m_windowActive = active;
    if (active) {
        updateLiveTiles();
        emit liveChanged();
    }
}

void AppController::addFeed(const QString &source, const QString &kind, const QString &meta, const QString &text, qint64 at)
{
    QVariantMap item{{QStringLiteral("source"), source},
                     {QStringLiteral("kind"), kind},
                     {QStringLiteral("meta"), meta},
                     {QStringLiteral("text"), text},
                     {QStringLiteral("time"), QDateTime::fromMSecsSinceEpoch(at).toString(QStringLiteral("HH:mm"))}};
    m_feed.prepend(item);
    while (m_feed.size() > 60)
        m_feed.removeLast();
    emit feedChanged();
}

// ---------------------------------------------------------------------------
// HUD
// ---------------------------------------------------------------------------

void AppController::onSpeakNow(qint64 id, const QString &text)
{
    m_hud.speakStarted(id, text);
    updateHud();
}

void AppController::onHudTick()
{
    if (m_hud.tick(QDateTime::currentMSecsSinceEpoch()))
        updateHud();
    else if (m_hud.nextDeadline() > 0)
        m_hudTimer.start(int(std::max<qint64>(50, m_hud.nextDeadline() - QDateTime::currentMSecsSinceEpoch())));
}

void AppController::setHudBest(const LapSamples &samples)
{
    m_hud.setBest(samples);
    const QVector<float> *channels[3] = {&m_hud.bestSpeed(), &m_hud.bestThrottle(), &m_hud.bestBrake()};
    for (int c = 0; c < 3; ++c) {
        m_hudBest[c].clear();
        m_hudBest[c].reserve(channels[c]->size());
        for (float v : *channels[c])
            m_hudBest[c].append(double(v));
    }
}

void AppController::updateHud()
{
    // Timed captions: wake when the next one is due.
    m_hud.tick(QDateTime::currentMSecsSinceEpoch());
    if (const qint64 due = m_hud.nextDeadline(); due > 0)
        m_hudTimer.start(int(std::max<qint64>(50, due - QDateTime::currentMSecsSinceEpoch())));
    else
        m_hudTimer.stop();

    QVariantMap h;
    // As the Live tiles decide it: a session is being recorded, or AC is past its menu with a car.
    const bool inSession = m_sessionId.has_value()
        || (m_acState != QLatin1String("waiting") && m_acState != QLatin1String("menu") && !m_car.carId.isEmpty());
    h.insert(QStringLiteral("hasSession"), inSession);

    // Next corner, named as in sections.ini, and the last call made for it this session.
    const int next = m_hud.nextCorner(double(m_frame.normPos) * m_hud.lengthM());
    if (next >= 0) {
        const HudState::Corner &c = m_hud.corners().at(next);
        h.insert(QStringLiteral("corner"), c.name);
        h.insert(QStringLiteral("lastCall"), m_hud.lastCall(c.cornerNo));
    } else {
        h.insert(QStringLiteral("corner"), QString());
        h.insert(QStringLiteral("lastCall"), QString());
    }

    // Traces: this lap so far against the best lap, as the Review page draws them.
    auto list = [](const QVector<float> &v) {
        QVariantList out;
        out.reserve(v.size());
        for (float x : v)
            out.append(double(x));
        return out;
    };
    h.insert(QStringLiteral("points"), HudState::kPoints);
    h.insert(QStringLiteral("lapSpeed"), list(m_hud.lapSpeed()));
    h.insert(QStringLiteral("lapThrottle"), list(m_hud.lapThrottle()));
    h.insert(QStringLiteral("lapBrake"), list(m_hud.lapBrake()));
    h.insert(QStringLiteral("bestSpeed"), m_hudBest[0]);
    h.insert(QStringLiteral("bestThrottle"), m_hudBest[1]);
    h.insert(QStringLiteral("bestBrake"), m_hudBest[2]);
    h.insert(QStringLiteral("marks"), m_hudMarks);
    float top = 0;
    for (const QVector<float> *v : {&m_hud.bestSpeed(), &m_hud.lapSpeed()}) {
        for (float x : *v)
            top = std::max(top, x);
    }
    h.insert(QStringLiteral("speedMax"), top > 0 ? std::ceil(top / 50.0) * 50.0 : 300.0);
    h.insert(QStringLiteral("speed"), int(std::lround(m_frame.speedKmh)));
    h.insert(QStringLiteral("throttle"), int(std::lround(m_frame.throttle * 100)));
    h.insert(QStringLiteral("brake"), int(std::lround(m_frame.brake * 100)));

    // Captions: empty while the race engineer is off.
    h.insert(QStringLiteral("engineer"), m_hud.engineerLine());
    h.insert(QStringLiteral("driver"), m_hud.driverLine());

    m_hudMap = h;
    emit hudChanged();
}

void AppController::onAcRunning(bool running)
{
    if (!running) {
        m_acState = QStringLiteral("waiting");
        m_acStateText = QStringLiteral("Waiting for Assetto Corsa");
        updateLiveTiles();
    }
}

void AppController::onSessionStarted(const StaticInfo &info, const TelemetryFrame &frame)
{
    m_static = info;
    m_startFrame = frame;
    m_frame = frame;
    m_lapNo = 0;
    m_lapsDone = 0;
    m_lastLapMs = 0;
    m_sessionBestMs = 0;
    m_sessionBestSectors.clear();
    m_currentSectors.clear();
    m_lastSectorIndex = 0;
    m_pendingCalls.clear();
    m_pbSessionLap = 0;
    m_deltaMs.reset();

    // Car, layout and corners from the install. A missing install still records with folder names.
    m_car = m_catalog->car(info.carId);
    m_layout = m_catalog->layout(info.trackId, info.layout);
    if (m_layout.lengthM <= 0)
        m_layout.lengthM = info.trackLengthM;
    QList<CornerInfo> sections = m_catalog->sections(info.trackId, info.layout);
    std::optional<FastLaneAi> ai;
    const QString aiPath = m_catalog->fastLanePath(info.trackId, info.layout);
    if (!aiPath.isEmpty())
        ai = FastLaneAi::readFile(aiPath);
    m_cornerMap = CornerMap::build(sections, ai, info.trackLengthM);
    m_weather = currentWeatherPreset();

    SessionStart st;
    st.car = m_car;
    st.layout = m_layout;
    st.corners = m_cornerMap.infos();
    st.sessionType = sessionTypeKey(frame.sessionType);
    st.startedAt = QDateTime::currentMSecsSinceEpoch();
    st.weather = m_weather;
    st.airTempC = frame.airC;
    st.roadTempC = frame.roadC;
    st.grip = frame.grip;
    st.tyreCompound = frame.compound;
    st.fuelStartL = frame.fuelL;
    st.absSetting = frame.abs;
    st.tcSetting = frame.tc;
    if (st.sessionType == QLatin1String("race")) {
        st.carCount = info.numCars;
        st.positionStart = frame.position;
    }
    st.engineerOn = m_engineerOn;
    m_sessionId.reset();
    m_layoutId = 0;
    m_pb.reset();
    m_theoretical.reset();
    m_pbSectors.clear();
    LapSamples pbSamples;
    if (m_store && !readOnly()) {
        m_sessionId = m_store->startSession(st);
        if (!m_sessionId)
            emit notice(QStringLiteral("The session could not be saved: %1").arg(m_store->lastError()));
        m_layoutId = m_store->layoutId(info.trackId, info.layout).value_or(0);
        m_pb = m_store->personalBest(info.carId, m_layoutId);
        m_theoretical = m_store->theoreticalBest(info.carId, m_layoutId);
        if (m_pb) {
            if (auto s = m_store->samples(m_pb->lapId))
                pbSamples = *s;
        }
        // Personal best sectors, for the sector bar colours.
        m_pbSectors = m_store->bestSectors(info.carId, m_layoutId);
    }

    // The coach and the telemetry thread get the corners and the reference lap.
    CoachProfile profile;
    profile.carClass = m_car.carClass;
    profile.hasAbs = frame.abs > 0;
    profile.hasTc = frame.tc > 0;
    profile.maxRpm = info.maxRpm;
    if (pbSamples.sampleCount() != int(std::floor(info.trackLengthM / LapSamples::kStepM)) + 1)
        pbSamples = LapSamples();
    emit toAnalysisSetup(m_cornerMap, profile, pbSamples);
    // Drift and drag are not coached for lap time.
    const QString type = sessionTypeKey(frame.sessionType);
    const bool coachable = type != QLatin1String("drift") && type != QLatin1String("drag")
        && m_car.carClass != QLatin1String("Drift");
    emit toAnalysisCallsOn(coachable && settings().value(QStringLiteral("calls")).toBool());
    emit toTelemetryReference(pbSamples);
    CoachEngine sizing;
    sizing.setCorners(m_cornerMap);
    QList<double> exits;
    const int count = int(std::floor(info.trackLengthM / LapSamples::kStepM)) + 1;
    for (int i = 0; i < m_cornerMap.corners().size(); ++i)
        exits.append(m_cornerMap.corners().at(i).coached ? sizing.window(i, count).second * double(LapSamples::kStepM) + 5 : 1e12);
    emit toTelemetryCornerExits(exits);

    // HUD: coached corners in lap order, the best lap's traces, and a clean lap.
    {
        const double lengthM = m_cornerMap.trackLengthM() > 0 ? m_cornerMap.trackLengthM() : double(info.trackLengthM);
        QList<HudState::Corner> hudCorners;
        m_hudMarks.clear();
        for (const CoachCorner &c : m_cornerMap.corners()) {
            if (!c.coached)
                continue;
            hudCorners.append({c.cornerNo, c.name, c.startM});
            if (lengthM > 0)
                m_hudMarks.append(c.startM / lengthM);
        }
        m_hud.setCorners(hudCorners, lengthM);
        m_hud.clearCalls();
        m_hud.startLap();
        setHudBest(pbSamples);
    }

    // Claude gets the context with the first message of the session.
    if (m_engineer)
        m_engineer->setContext(contextMessage());

    addFeed(QStringLiteral("coach"), QStringLiteral("call"), QStringLiteral("session start"),
            QStringLiteral("%1 at %2. %3 corners from %4.")
                .arg(m_car.name, m_layout.name)
                .arg(m_cornerMap.corners().size())
                .arg(sections.isEmpty() ? QStringLiteral("the AI line") : QStringLiteral("sections.ini")),
            QDateTime::currentMSecsSinceEpoch());
    refreshSessions();
    updateLiveTiles();
}

QJsonObject AppController::contextMessage() const
{
    QJsonArray corners;
    for (const CoachCorner &c : m_cornerMap.corners())
        corners.append(c.name);
    QJsonObject ctx{
        {QStringLiteral("type"), QStringLiteral("context")},
        {QStringLiteral("car"), QJsonObject{{QStringLiteral("id"), m_car.carId},
                                            {QStringLiteral("name"), m_car.name},
                                            {QStringLiteral("class"), m_car.carClass},
                                            {QStringLiteral("abs"), m_startFrame.abs > 0},
                                            {QStringLiteral("tc"), m_startFrame.tc > 0}}},
        {QStringLiteral("track"), QJsonObject{{QStringLiteral("id"), m_layout.trackId},
                                              {QStringLiteral("layout"), m_layout.layout},
                                              {QStringLiteral("name"), m_layout.name},
                                              {QStringLiteral("length_m"), std::round(m_layout.lengthM)},
                                              {QStringLiteral("corners"), corners}}},
        {QStringLiteral("conditions"), QJsonObject{{QStringLiteral("weather"), m_weather},
                                                   {QStringLiteral("air_c"), std::round(m_startFrame.airC)},
                                                   {QStringLiteral("road_c"), std::round(m_startFrame.roadC)},
                                                   {QStringLiteral("grip"), std::round(m_startFrame.grip * 100) / 100}}},
        {QStringLiteral("session"), QJsonObject{{QStringLiteral("type"), sessionTypeKey(m_startFrame.sessionType)},
                                                {QStringLiteral("time_left_min"), std::round(m_startFrame.sessionTimeLeftMs / 60000.0)}}},
    };
    if (m_store)
        ctx.insert(QStringLiteral("history"), m_store->historyBlock(m_car.carId, m_layoutId));
    return ctx;
}

QJsonObject AppController::tyreJson() const
{
    QJsonObject tyres;
    for (int w = 0; w < 4; ++w) {
        tyres.insert(QLatin1String(kWheels[w]),
                     QJsonObject{{QStringLiteral("core_c"), std::round(m_frame.tyreCoreC[w])},
                                 {QStringLiteral("psi"), std::round(m_frame.psi[w] * 10) / 10},
                                 {QStringLiteral("wear"), std::round(m_frame.wear[w] * 100) / 100}});
    }
    return tyres;
}

void AppController::onSessionEnded(const TelemetryFrame &frame)
{
    if (m_sessionId && m_store) {
        std::optional<int> finish;
        if (sessionTypeKey(m_startFrame.sessionType) == QLatin1String("race") && frame.position > 0)
            finish = frame.position;
        // Calls that never got a lap (made after the last line) are kept on the session.
        for (const QVariantMap &c : std::as_const(m_pendingCalls)) {
            Call call;
            call.cornerNo = c.value(QStringLiteral("cornerNo")).toInt();
            call.at = c.value(QStringLiteral("at")).toLongLong();
            call.source = QStringLiteral("coach");
            call.kind = QStringLiteral("call");
            call.text = c.value(QStringLiteral("text")).toString();
            call.spoken = c.value(QStringLiteral("spoken")).toBool();
            m_store->addCall(*m_sessionId, call);
        }
        m_pendingCalls.clear();
        m_store->endSession(*m_sessionId, QDateTime::currentMSecsSinceEpoch(), finish);
        const qint64 ended = *m_sessionId;
        m_sessionId.reset();
        refreshSessions();
        if (m_lapsDone > 0)
            openReview(ended);
    }
    m_sessionId.reset();
    m_hud.startLap();
    emit toAnalysisClear();
    emit toAnalysisCallsOn(settings().value(QStringLiteral("calls")).toBool());
    updateLiveTiles();
    updateHud();
}

void AppController::onLiveState(const LiveState &state)
{
    m_acState = state.state;
    m_acStateText = state.stateLabel;
    m_frame = state.frame;
    // A new lap starts a new HUD trace; the frame is then added to it.
    if (state.lapNo != m_lapNo)
        m_hud.startLap();
    if (state.frame.status == 2)
        m_hud.addFrame(state.frame.normPos, state.frame.speedKmh, state.frame.throttle, state.frame.brake);
    m_lapNo = state.lapNo;
    m_deltaMs = state.deltaMs;
    // Sector times of the lap being driven, as AC finishes them.
    if (state.frame.status == 2) {
        if (state.frame.sectorIndex == 0 && m_lastSectorIndex != 0)
            m_currentSectors.clear();
        else if (state.frame.sectorIndex == m_lastSectorIndex + 1 && state.frame.lastSectorMs > 0)
            m_currentSectors.append(state.frame.lastSectorMs);
        m_lastSectorIndex = state.frame.sectorIndex;
    }
    if (m_windowActive)
        updateLiveTiles();
    // The HUD has its own path: it is on top of AC while the main window is minimised.
    if (m_hudOn)
        updateHud();
}

void AppController::updateLiveTiles()
{
    QVariantMap l;
    const bool inSession = m_sessionId.has_value() || (m_acState != QLatin1String("waiting") && m_acState != QLatin1String("menu") && !m_car.carId.isEmpty());
    l.insert(QStringLiteral("hasSession"), inSession);
    if (m_acState == QLatin1String("waiting"))
        l.insert(QStringLiteral("subtitle"), QStringLiteral("Start Assetto Corsa and drive. GenXRace picks it up by itself."));
    else if (!inSession)
        l.insert(QStringLiteral("subtitle"), QStringLiteral("Assetto Corsa is in the menu"));
    else
        l.insert(QStringLiteral("subtitle"), QStringLiteral("Lap %1 of your session").arg(std::max(1, m_lapNo)));
    l.insert(QStringLiteral("acTone"), m_acState == QLatin1String("waiting") ? QStringLiteral("ink2") : QStringLiteral("good"));

    // Session strip
    l.insert(QStringLiteral("car"), m_car.name.isEmpty() ? QStringLiteral("No car yet") : m_car.name);
    l.insert(QStringLiteral("carSub"), m_car.carClass.isEmpty() ? QStringLiteral("car") : m_car.carClass);
    l.insert(QStringLiteral("track"), m_layout.name.isEmpty() ? QStringLiteral("No track yet") : m_layout.name);
    l.insert(QStringLiteral("trackSub"), m_layout.lengthM > 0 ? QStringLiteral("%1 m").arg(int(std::lround(m_layout.lengthM)))
                                                               : QStringLiteral("track"));
    l.insert(QStringLiteral("weather"), m_weather.isEmpty() ? QStringLiteral("Unknown") : prettyWeather(m_weather));
    l.insert(QStringLiteral("temps"), inSession ? QStringLiteral("Air %1 °C  Road %2 °C").arg(int(std::lround(m_frame.airC))).arg(int(std::lround(m_frame.roadC)))
                                                : QStringLiteral("Air --  Road --"));
    l.insert(QStringLiteral("grip"), inSession ? QStringLiteral("Grip %1%").arg(int(std::lround(m_frame.grip * 100))) : QStringLiteral("Grip --"));
    QString chip = sessionTypeLabel(sessionTypeKey(m_frame.sessionType));
    if (inSession && m_frame.sessionTimeLeftMs > 0)
        chip += QStringLiteral(", %1 min left").arg(int(m_frame.sessionTimeLeftMs / 60000));
    l.insert(QStringLiteral("sessionChip"), inSession ? chip : QStringLiteral("No session"));

    // Tiles
    if (inSession && m_frame.status == 2 && m_frame.currentTimeMs > 0) {
        QString sub = QStringLiteral("no reference yet");
        QString tone = QStringLiteral("ink2");
        if (m_deltaMs) {
            sub = formatDelta(*m_deltaMs) + QStringLiteral(" to best");
            tone = *m_deltaMs <= 0 ? QStringLiteral("good") : QStringLiteral("warning");
        }
        l.insert(QStringLiteral("current"), tile(formatLap(m_frame.currentTimeMs), sub, tone));
    } else {
        l.insert(QStringLiteral("current"), tile(QStringLiteral("-:--.---"), inSession ? QStringLiteral("waiting for the line") : QString()));
    }
    if (m_lastLapMs > 0) {
        QString sub;
        QString tone = QStringLiteral("ink2");
        if (m_pb) {
            const int d = m_lastLapMs - m_pb->timeMs;
            sub = d == 0 ? QStringLiteral("new personal best") : formatDelta(d) + QStringLiteral(" to best");
            tone = d <= 0 ? QStringLiteral("good") : QStringLiteral("warning");
        }
        l.insert(QStringLiteral("last"), tile(formatLap(m_lastLapMs), sub, tone));
    } else {
        l.insert(QStringLiteral("last"), tile(QStringLiteral("-:--.---"), QString()));
    }
    if (m_pb) {
        const QString sub = m_pbSessionLap > 0 ? QStringLiteral("lap %1").arg(m_pbSessionLap) : QStringLiteral("personal best");
        l.insert(QStringLiteral("best"), tile(formatLap(m_pb->timeMs), sub, QStringLiteral("best"), QStringLiteral("best")));
    } else {
        l.insert(QStringLiteral("best"), tile(QStringLiteral("-:--.---"), inSession ? QStringLiteral("no valid lap yet") : QString()));
    }
    l.insert(QStringLiteral("theoretical"), tile(m_theoretical ? formatLap(*m_theoretical) : QStringLiteral("-:--.---"),
                                                 QStringLiteral("best sectors combined")));

    // Sectors
    QVariantList sectors;
    const int sectorCount = std::max(1, m_static.sectorCount);
    for (int i = 0; i < std::min(sectorCount, 6); ++i) {
        QVariantMap s{{QStringLiteral("label"), QStringLiteral("S%1").arg(i + 1)}};
        if (inSession && i < m_currentSectors.size()) {
            const int t = m_currentSectors.at(i);
            s.insert(QStringLiteral("value"), sectorText(t));
            if (i < m_sessionBestSectors.size() && t <= m_sessionBestSectors.at(i)) {
                s.insert(QStringLiteral("note"), QStringLiteral("Session best"));
                s.insert(QStringLiteral("tone"), QStringLiteral("best"));
            } else if (i < m_pbSectors.size() && t <= m_pbSectors.at(i)) {
                s.insert(QStringLiteral("note"), QStringLiteral("Personal best"));
                s.insert(QStringLiteral("tone"), QStringLiteral("good"));
            } else if (i < m_pbSectors.size()) {
                s.insert(QStringLiteral("note"), formatDelta(t - m_pbSectors.at(i)));
                s.insert(QStringLiteral("tone"), QStringLiteral("warning"));
            } else {
                s.insert(QStringLiteral("note"), QStringLiteral("Done"));
                s.insert(QStringLiteral("tone"), QStringLiteral("good"));
            }
        } else if (inSession && i == m_currentSectors.size() && m_frame.status == 2) {
            s.insert(QStringLiteral("value"), QStringLiteral("running"));
            s.insert(QStringLiteral("note"), QStringLiteral("Live"));
            s.insert(QStringLiteral("tone"), QStringLiteral("grey"));
        } else {
            s.insert(QStringLiteral("value"), QStringLiteral("--"));
            s.insert(QStringLiteral("note"), QString());
            s.insert(QStringLiteral("tone"), QStringLiteral("greySoft"));
        }
        sectors.append(s);
    }
    l.insert(QStringLiteral("sectors"), sectors);

    // Tyres
    const TyreWindow win = tyreWindow(m_car.carClass);
    QVariantList tyres;
    for (int w = 0; w < 4; ++w) {
        QVariantMap t{{QStringLiteral("wheel"), QLatin1String(kWheels[w])}};
        if (inSession && m_frame.tyreCoreC[w] > 0) {
            const double c = m_frame.tyreCoreC[w];
            const double psi = m_frame.psi[w];
            bool ok = c >= win.minC && c <= win.maxC;
            if (win.minPsi > 0 && (psi < win.minPsi - 0.3 || psi > win.maxPsi + 0.3))
                ok = false;
            t.insert(QStringLiteral("temp"), QStringLiteral("%1 °C").arg(int(std::lround(c))));
            t.insert(QStringLiteral("psi"), QStringLiteral("%1 psi").arg(QString::number(psi, 'f', 1)));
            t.insert(QStringLiteral("wear"), QStringLiteral("%1% left").arg(int(std::lround(m_frame.wear[w] * 100))));
            t.insert(QStringLiteral("tone"), ok ? QStringLiteral("good") : QStringLiteral("warning"));
        } else {
            t.insert(QStringLiteral("temp"), QStringLiteral("-- °C"));
            t.insert(QStringLiteral("psi"), QStringLiteral("-- psi"));
            t.insert(QStringLiteral("wear"), QString());
            t.insert(QStringLiteral("tone"), QStringLiteral("greySoft"));
        }
        tyres.append(t);
    }
    l.insert(QStringLiteral("tyres"), tyres);
    l.insert(QStringLiteral("tyreWindow"), m_car.carClass.isEmpty() ? QStringLiteral("Tyre window shows once a car is on track") : win.label);

    // Push-to-talk bar
    const QVariantMap s = settings();
    l.insert(QStringLiteral("pttBound"), s.value(QStringLiteral("bindingSet")).toBool());
    {
        const InputBinding b = InputBinding::parse(m_settings ? m_settings->value(QStringLiteral("ptt/binding")).toString() : QString());
        QString text = QStringLiteral("Set a push-to-talk button in Settings to talk to your engineer");
        if (b.isValid()) {
            // "Hold button 5 to talk", "Hold F to talk"
            const QString what = b.kind == QLatin1String("keyboard") ? b.buttonText().mid(4) : b.buttonText().toLower();
            text = QStringLiteral("Hold %1 to talk to your engineer").arg(what);
        }
        l.insert(QStringLiteral("pttText"), text);
    }
    l.insert(QStringLiteral("pttDevice"), s.value(QStringLiteral("bindingSet")).toBool() ? s.value(QStringLiteral("bindingDevice")).toString() : QString());
    l.insert(QStringLiteral("voiceName"), QStringLiteral("Voice: %1").arg(s.value(QStringLiteral("voiceName")).toString()));
    m_live = l;
    emit liveChanged();
}

void AppController::onCallMade(const QVariantMap &call)
{
    QVariantMap c = call;
    c.insert(QStringLiteral("spoken"), false);
    m_pendingCalls.append(c);
    const qint64 id = c.value(QStringLiteral("id")).toLongLong();
    if (id > 0)
        m_spoken.insert(id, c);
    m_lastCallText = c.value(QStringLiteral("text")).toString();
    m_hud.setLastCall(c.value(QStringLiteral("cornerNo")).toInt(), m_lastCallText);
    addFeed(QStringLiteral("coach"), QStringLiteral("call"),
            QStringLiteral("lap %1, lost %2 s").arg(c.value(QStringLiteral("lapNo")).toInt())
                .arg(QString::number(c.value(QStringLiteral("lostMs")).toInt() / 1000.0, 'f', 2)),
            m_lastCallText, c.value(QStringLiteral("at")).toLongLong());
}

void AppController::onItemDone(qint64 id, bool spoken)
{
    m_hud.speakDone(id, spoken, QDateTime::currentMSecsSinceEpoch());
    updateHud();
    const auto it = m_spoken.find(id);
    if (it == m_spoken.end())
        return;
    const QVariantMap call = it.value();
    m_spoken.erase(it);
    if (!spoken)
        return;
    for (QVariantMap &c : m_pendingCalls) {
        if (c.value(QStringLiteral("id")).toLongLong() == id)
            c.insert(QStringLiteral("spoken"), true);
    }
    // Already written with its lap: mark it spoken in the database.
    if (m_sessionId && m_store)
        m_store->markCallSpoken(*m_sessionId, call.value(QStringLiteral("at")).toLongLong(),
                                call.value(QStringLiteral("text")).toString());
}

void AppController::onLapAnalyzed(const LapRecord &input, const QVariantList &corners, const QVariantList &line)
{
    LapRecord lap = input;
    m_lastLapMs = lap.timeMs;
    ++m_lapsDone;

    // The calls made on this lap go in with it.
    QStringList spokenTexts;
    for (int i = int(m_pendingCalls.size()) - 1; i >= 0; --i) {
        const QVariantMap c = m_pendingCalls.at(i);
        if (c.value(QStringLiteral("lapNo")).toInt() != lap.lapNo)
            continue;
        Call call;
        call.cornerNo = c.value(QStringLiteral("cornerNo")).toInt();
        call.at = c.value(QStringLiteral("at")).toLongLong();
        call.source = QStringLiteral("coach");
        call.kind = QStringLiteral("call");
        call.text = c.value(QStringLiteral("text")).toString();
        call.spoken = c.value(QStringLiteral("spoken")).toBool();
        lap.calls.prepend(call);
        spokenTexts.prepend(call.text);
        m_pendingCalls.removeAt(i);
    }

    if (m_sessionId && m_store) {
        if (!m_store->addLap(*m_sessionId, lap))
            emit notice(QStringLiteral("Lap %1 could not be saved: %2").arg(lap.lapNo).arg(m_store->lastError()));
    }

    // Bests
    if (lap.valid) {
        if (m_sessionBestMs == 0 || lap.timeMs < m_sessionBestMs) {
            m_sessionBestMs = lap.timeMs;
        }
        if (lap.sectorsMs.size() == m_static.sectorCount) {
            for (int i = 0; i < lap.sectorsMs.size(); ++i) {
                if (i >= m_sessionBestSectors.size())
                    m_sessionBestSectors.append(lap.sectorsMs.at(i));
                else
                    m_sessionBestSectors[i] = std::min(m_sessionBestSectors.at(i), lap.sectorsMs.at(i));
            }
        }
        if (!m_pb || lap.timeMs < m_pb->timeMs) {
            m_pbSessionLap = lap.lapNo;
            emit toTelemetryReference(lap.samples);
            setHudBest(lap.samples);
        }
    }
    const std::optional<PersonalBest> previousPb = m_pb;
    if (m_store) {
        m_pb = m_store->personalBest(m_car.carId, m_layoutId);
        m_theoretical = m_store->theoreticalBest(m_car.carId, m_layoutId);
    }

    QString meta = QStringLiteral("lap %1").arg(lap.lapNo);
    if (!lap.valid)
        meta += lap.invalidReason == QLatin1String("tyres_out") ? QStringLiteral(", cut, not counted")
                                                                 : QStringLiteral(", not counted");
    addFeed(QStringLiteral("coach"), QStringLiteral("lap"), meta,
            QStringLiteral("Lap %1: %2%3").arg(lap.lapNo).arg(formatLap(lap.timeMs))
                .arg(previousPb && lap.valid ? QStringLiteral(", %1 to your best").arg(formatDelta(lap.timeMs - previousPb->timeMs))
                                             : QString()),
            lap.completedAt);

    // Claude's debrief after each valid lap.
    if (m_engineer && m_engineerOn && lap.valid && settings().value(QStringLiteral("debrief")).toBool()) {
        QJsonArray sectors;
        for (int ms : lap.sectorsMs)
            sectors.append(ms);
        QJsonArray cornersJson;
        for (const QVariant &v : corners)
            cornersJson.append(QJsonObject::fromVariantMap(v.toMap()));
        QJsonArray lineJson;
        for (const QVariant &v : line)
            lineJson.append(QJsonObject::fromVariantMap(v.toMap()));
        QJsonArray calls;
        for (const QString &t : spokenTexts)
            calls.append(t);
        QJsonObject summary{{QStringLiteral("type"), QStringLiteral("lap")},
                            {QStringLiteral("lap"), lap.lapNo},
                            {QStringLiteral("time_ms"), lap.timeMs},
                            {QStringLiteral("best_ms"), m_sessionBestMs},
                            {QStringLiteral("sectors_ms"), sectors},
                            {QStringLiteral("corners"), cornersJson},
                            {QStringLiteral("tyres"), tyreJson()},
                            {QStringLiteral("calls_spoken"), calls},
                            {QStringLiteral("ask"), QStringLiteral("Short spoken debrief, 2 sentences max, one priority for next lap.")}};
        if (!lineJson.isEmpty())
            summary.insert(QStringLiteral("off_line"), lineJson);
        if (lap.fuelUsedL)
            summary.insert(QStringLiteral("fuel_used_l"), std::round(*lap.fuelUsedL * 100) / 100);
        if (previousPb) {
            summary.insert(QStringLiteral("pb_ms"), previousPb->timeMs);
            summary.insert(QStringLiteral("delta_pb_ms"), lap.timeMs - previousPb->timeMs);
        }
        m_engineer->send(QStringLiteral("debrief"), QString::fromUtf8(QJsonDocument(summary).toJson(QJsonDocument::Compact)),
                         {{QStringLiteral("lapNo"), lap.lapNo}});
    }
    refreshSessions();
    if (m_reviewSession == (m_sessionId ? *m_sessionId : -1))
        loadReview(m_reviewSession);
    updateLiveTiles();
}

void AppController::onEngineerReply(const QString &kind, const QString &text, const QVariantMap &meta)
{
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const bool fromReview = meta.value(QStringLiteral("review")).toBool();
    addFeed(QStringLiteral("engineer"), kind,
            kind == QLatin1String("debrief") ? QStringLiteral("lap %1 debrief").arg(meta.value(QStringLiteral("lapNo")).toInt())
                                             : QStringLiteral("answer"),
            text, now);
    if (fromReview) {
        m_review.insert(QStringLiteral("debrief"), text);
        m_review.insert(QStringLiteral("debriefFromClaude"), true);
        emit reviewChanged();
        return;
    }
    if (m_sessionId && m_store) {
        Call call;
        call.at = now;
        call.source = QStringLiteral("engineer");
        call.kind = kind;
        call.text = text;
        m_store->addCall(*m_sessionId, call);
    }
    emit toAnalysisSay(text, QStringLiteral("engineer"), kind, kind == QLatin1String("answer"), m_lapNo);
}

void AppController::onPttPressed()
{
    if (!m_engineerOn)
        return;
    m_listening = true;
    m_listenNote.clear();
    emit listeningChanged();
    const QVariantMap s = settings();
    emit toVoiceListen(s.value(QStringLiteral("mic")).toString(), s.value(QStringLiteral("beep")).toBool());
}

void AppController::onPttReleased()
{
    if (!m_listening)
        return;
    m_listening = false;
    m_listenNote = QStringLiteral("Transcribing");
    emit listeningChanged();
    emit toVoiceStopListening(settings().value(QStringLiteral("beep")).toBool());
}

void AppController::onTranscribed(const QString &text)
{
    m_listenNote.clear();
    emit listeningChanged();
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    addFeed(QStringLiteral("driver"), QStringLiteral("question"), QString(), text, now);
    m_hud.questionHeard(text, now);
    updateHud();
    if (m_sessionId && m_store) {
        Call call;
        call.at = now;
        call.source = QStringLiteral("driver");
        call.kind = QStringLiteral("question");
        call.text = text;
        m_store->addCall(*m_sessionId, call);
    }
    if (!m_engineer || !m_engineerOn)
        return;
    QJsonObject snapshot{{QStringLiteral("lap"), m_lapNo},
                         {QStringLiteral("position_m"), std::round(m_frame.normPos * m_layout.lengthM)},
                         {QStringLiteral("speed_kmh"), std::round(m_frame.speedKmh)},
                         {QStringLiteral("tyres"), tyreJson()}};
    if (!m_lastCallText.isEmpty())
        snapshot.insert(QStringLiteral("last_call"), m_lastCallText);
    if (m_lastLapMs > 0)
        snapshot.insert(QStringLiteral("last_lap_ms"), m_lastLapMs);
    if (m_pb)
        snapshot.insert(QStringLiteral("pb_ms"), m_pb->timeMs);
    if (m_frame.position > 0)
        snapshot.insert(QStringLiteral("race_position"), m_frame.position);
    QJsonObject msg{{QStringLiteral("type"), QStringLiteral("question")},
                    {QStringLiteral("text"), text},
                    {QStringLiteral("snapshot"), snapshot},
                    {QStringLiteral("ask"), QStringLiteral("Answer in one to three short spoken sentences.")}};
    m_engineer->send(QStringLiteral("answer"), QString::fromUtf8(QJsonDocument(msg).toJson(QJsonDocument::Compact)));
}

} // namespace genxrace
