#pragma once

#include "app/DataPaths.h"
#include "app/HudState.h"
#include "coach/CoachEngine.h"
#include "coach/CornerMap.h"
#include "coach/RacingLine.h"
#include "store/SessionStore.h"
#include "telemetry/TelemetryFrame.h"
#include "telemetry/TelemetryReader.h"
#include "voice/InputBinder.h"

#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QPointer>
#include <QSettings>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>
#include <QtQml/qqmlregistration.h>

#include <memory>

class QQmlEngine;
class QJSEngine;

namespace genxrace {

class AnalysisWorker;
class ContentCatalog;
class Database;
class EngineerBridge;
class ProfileStore;
class SessionStore;
class VoiceWorker;

// Everything the screens show and do, as one QML singleton "App". All logic stays in C++; QML
// only binds to these properties and calls these methods (docs/frontend.md).
class AppController : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(App)
    QML_SINGLETON

    Q_PROPERTY(QString profileName READ profileName CONSTANT)
    Q_PROPERTY(bool readOnly READ readOnly CONSTANT)
    Q_PROPERTY(QString databaseError READ databaseError CONSTANT)

    Q_PROPERTY(QString acState READ acState NOTIFY liveChanged)
    Q_PROPERTY(QString acStateText READ acStateText NOTIFY liveChanged)
    Q_PROPERTY(bool engineerOn READ engineerOn WRITE setEngineerOn NOTIFY engineerOnChanged)
    Q_PROPERTY(QString engineerState READ engineerState NOTIFY engineerChanged)
    Q_PROPERTY(QString engineerStateText READ engineerStateText NOTIFY engineerChanged)
    Q_PROPERTY(QString engineerDetail READ engineerDetail NOTIFY engineerChanged)

    Q_PROPERTY(QVariantMap live READ live NOTIFY liveChanged)
    Q_PROPERTY(QVariantList feed READ feed NOTIFY feedChanged)
    Q_PROPERTY(bool listening READ listening NOTIFY listeningChanged)
    Q_PROPERTY(QString listenNote READ listenNote NOTIFY listeningChanged)
    // The HUD window over AC (issue #13): next corner, traces, captions. Updated while the HUD is
    // on, whether or not the main window is showing.
    Q_PROPERTY(QVariantMap hud READ hud NOTIFY hudChanged)

    Q_PROPERTY(QVariantList sessions READ sessions NOTIFY sessionsChanged)
    Q_PROPERTY(QVariantList trackFilters READ trackFilters NOTIFY sessionsChanged)
    Q_PROPERTY(int filterIndex READ filterIndex WRITE setFilterIndex NOTIFY sessionsChanged)
    Q_PROPERTY(int sessionCount READ sessionCount NOTIFY sessionsChanged)
    Q_PROPERTY(QString databaseSize READ databaseSize NOTIFY sessionsChanged)

    Q_PROPERTY(QVariantMap review READ review NOTIFY reviewChanged)
    // The Review debrief read aloud: "idle", "playing" or "paused".
    Q_PROPERTY(QString debriefPlayback READ debriefPlayback NOTIFY debriefPlaybackChanged)

    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)
    Q_PROPERTY(QVariantList voices READ voices CONSTANT)
    Q_PROPERTY(QStringList microphones READ microphones NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap voiceStatus READ voiceStatus NOTIFY settingsChanged)
    Q_PROPERTY(QVariantMap acInstall READ acInstall NOTIFY settingsChanged)
    Q_PROPERTY(QString bindCandidate READ bindCandidate NOTIFY bindChanged)

    Q_PROPERTY(QVariantMap driver READ driver NOTIFY profileChanged)
    Q_PROPERTY(QVariantList goals READ goals NOTIFY profileChanged)

public:
    // How the app runs. The real app turns every service on; the UI tests use only the database.
    struct Options
    {
        DataPaths paths;
        bool telemetry = false;
        bool engineer = false;
        bool voice = false;
        bool input = false;
        bool applyTheme = false;
    };
    static void configure(const Options &options);
    static AppController *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);

    explicit AppController(const Options &options, QObject *parent = nullptr);
    ~AppController() override;

    QString profileName() const { return m_options.paths.profile(); }
    bool readOnly() const;
    QString databaseError() const { return m_dbError; }

    QString acState() const { return m_acState; }
    QString acStateText() const { return m_acStateText; }
    bool engineerOn() const { return m_engineerOn; }
    void setEngineerOn(bool on);
    QString engineerState() const;
    QString engineerStateText() const;
    QString engineerDetail() const;

    QVariantMap live() const { return m_live; }
    QVariantList feed() const { return m_feed; }
    bool listening() const { return m_listening; }
    QString listenNote() const { return m_listenNote; }
    QVariantMap hud() const { return m_hudMap; }

    QVariantList sessions() const { return m_sessions; }
    QVariantList trackFilters() const { return m_trackFilters; }
    int filterIndex() const { return m_filterIndex; }
    void setFilterIndex(int index);
    int sessionCount() const { return m_sessionCount; }
    QString databaseSize() const;

    QVariantMap review() const { return m_review; }

    QVariantMap settings() const;
    QVariantList voices() const;
    QStringList microphones() const { return m_microphones; }
    QVariantMap voiceStatus() const { return m_voiceStatus; }
    QVariantMap acInstall() const { return m_acInstall; }
    QString bindCandidate() const { return m_bindCandidateText; }

    QVariantMap driver() const { return m_driver; }
    QVariantList goals() const { return m_goals; }

    Q_INVOKABLE void setSetting(const QString &key, const QVariant &value);
    Q_INVOKABLE void restartEngineer();
    Q_INVOKABLE void openReview(qint64 sessionId);
    Q_INVOKABLE void selectReviewLap(int lapNo);
    Q_INVOKABLE bool deleteSession(qint64 sessionId);
    Q_INVOKABLE int deleteAllSessions();
    Q_INVOKABLE bool exportSession(qint64 sessionId, const QUrl &folder, bool withSamples);
    Q_INVOKABLE bool exportAll(const QUrl &folder, bool withSamples);
    Q_INVOKABLE QUrl defaultExportFolder() const;
    Q_INVOKABLE void saveNotes(qint64 sessionId, const QString &notes);
    Q_INVOKABLE void saveDriver(const QString &name, const QString &experience, const QString &notes);
    Q_INVOKABLE void addGoal(const QString &focus, const QString &title);
    Q_INVOKABLE void setGoalStatus(qint64 goalId, const QString &status);
    Q_INVOKABLE void previewVoice();
    Q_INVOKABLE void setAcFolder(const QUrl &folder);
    Q_INVOKABLE void beginBind();
    Q_INVOKABLE void cancelBind();
    Q_INVOKABLE void acceptBind();
    Q_INVOKABLE void askEngineer(const QString &question);
    // Play aloud: from the start, or from where it was paused. Pause holds the place; stop forgets it.
    Q_INVOKABLE void playDebrief();
    Q_INVOKABLE void pauseDebrief();
    Q_INVOKABLE void stopDebrief();
    QString debriefPlayback() const { return m_debriefPlayback; }
    // The debrief speaks under its own id; live calls use positive ids from SpeechScheduler.
    static constexpr qint64 kDebriefSpeechId = -1;
    Q_INVOKABLE void setWindowActive(bool active);
    Q_INVOKABLE void refreshSessions();

    static QString formatLap(int ms);
    static QString formatDelta(int ms);

signals:
    void liveChanged();
    void feedChanged();
    void hudChanged();
    void listeningChanged();
    void engineerOnChanged();
    void engineerChanged();
    void sessionsChanged();
    void reviewChanged();
    void debriefPlaybackChanged();
    void settingsChanged();
    void bindChanged();
    void profileChanged();
    void showPage(int index);
    void notice(const QString &text);

    // To the worker threads.
    void toTelemetryReference(const genxrace::LapSamples &reference);
    void toTelemetryCornerExits(const QList<double> &exitM);
    void toAnalysisSetup(const genxrace::CornerMap &map, const genxrace::CoachProfile &profile,
                         const genxrace::LapSamples &reference);
    void toAnalysisEngineerOn(bool on);
    void toAnalysisCallsOn(bool on);
    void toAnalysisVerbosity(const QString &verbosity);
    void toAnalysisSay(const QString &text, const QString &source, const QString &kind, bool answer, int lapNo);
    void toAnalysisClear();
    void toVoiceSpeak(qint64 id, const QString &text, int voiceId, double rate, double volume);
    void toVoiceStop();
    void toVoiceEngineerOn(bool on);
    void toVoicePrepare(const QString &text, int voiceId, double rate);
    void toVoicePause();
    void toVoiceResume();
    void toVoiceListen(const QString &mic, bool beep);
    void toVoiceStopListening(bool beep);

private:
    void openDatabase();
    void startServices();
    void stopServices();
    void loadProfile();
    void loadReview(qint64 sessionId, int lapNo = -1);
    // The Review track map for the selected lap: outline, corners and sectors, each rated.
    QVariantMap trackMapFor(qint64 sessionId, const QList<LapRow> &laps, const LapRow &pick,
                            const LapSamples &samples, const QList<CornerResultRow> &rows);
    void setDebriefPlayback(const QString &state);
    void refreshAcInstall();
    void applyTheme();
    void addFeed(const QString &source, const QString &kind, const QString &meta, const QString &text, qint64 at);

    void onAcRunning(bool running);
    void onSessionStarted(const StaticInfo &info, const TelemetryFrame &frame);
    void onSessionEnded(const TelemetryFrame &frame);
    void onLiveState(const LiveState &state);
    void onLapAnalyzed(const LapRecord &lap, const QVariantList &corners, const QVariantList &line);
    void onCallMade(const QVariantMap &call);
    void onItemDone(qint64 id, bool spoken);
    void onEngineerReply(const QString &kind, const QString &text, const QVariantMap &meta);
    void onPttPressed();
    void onPttReleased();
    void onTranscribed(const QString &text);
    void updateLiveTiles();
    void updateHud();
    void onSpeakNow(qint64 id, const QString &text);
    void onHudTick();
    QJsonObject contextMessage() const;
    QJsonObject tyreJson() const;

    Options m_options;
    std::unique_ptr<Database> m_db;
    std::unique_ptr<SessionStore> m_store;
    std::unique_ptr<ProfileStore> m_profiles;
    std::unique_ptr<ContentCatalog> m_catalog;
    std::unique_ptr<QSettings> m_settings;
    QString m_dbError;

    QThread m_telemetryThread;
    QThread m_analysisThread;
    QThread m_voiceThread;
    QPointer<TelemetryReader> m_telemetry;
    QPointer<AnalysisWorker> m_analysis;
    QPointer<VoiceWorker> m_voice;
    QString m_debriefPlayback = QStringLiteral("idle");
    EngineerBridge *m_engineer = nullptr;
    InputBinder *m_input = nullptr;

    bool m_windowActive = true;
    bool m_engineerOn = true;
    QString m_acState = QStringLiteral("waiting");
    QString m_acStateText = QStringLiteral("Waiting for Assetto Corsa");
    QVariantMap m_live;
    QVariantList m_feed;
    bool m_listening = false;
    QString m_listenNote;

    // The session being driven.
    std::optional<qint64> m_sessionId;
    StaticInfo m_static;
    // The AI racing line for the Review map, kept for the layout last shown.
    QString m_reviewLineKey;
    RacingLine m_reviewLine;
    CornerMap m_reviewLineCorners;
    CarInfo m_car;
    LayoutInfo m_layout;
    qint64 m_layoutId = 0;
    CornerMap m_cornerMap;
    QString m_weather;
    TelemetryFrame m_frame;
    TelemetryFrame m_startFrame;
    int m_lapNo = 0;
    std::optional<int> m_deltaMs;
    std::optional<PersonalBest> m_pb;
    qint64 m_pbSessionLap = 0; // lap number of a personal best set in this session
    std::optional<int> m_theoretical;
    int m_sessionBestMs = 0;
    QList<int> m_sessionBestSectors;
    QList<int> m_pbSectors;
    QList<int> m_currentSectors;
    int m_lastSectorIndex = 0;
    int m_lastLapMs = 0;
    int m_lapsDone = 0;
    QList<QVariantMap> m_pendingCalls; // coach calls not yet written with their lap
    QHash<qint64, QVariantMap> m_spoken; // speech id -> call
    QString m_lastCallText;

    // HUD
    HudState m_hud;
    QVariantMap m_hudMap;
    bool m_hudOn = false;
    QTimer m_hudTimer; // lets timed captions go
    QVariantList m_hudBest[3]; // speed, throttle, brake, as QML takes them; rebuilt when the best lap changes
    QVariantList m_hudMarks;   // corner starts, lap position 0 to 1
    void setHudBest(const LapSamples &samples);

    QVariantList m_sessions;
    QVariantList m_trackFilters;
    int m_filterIndex = 0;
    int m_sessionCount = 0;
    QVariantMap m_review;
    qint64 m_reviewSession = 0;

    QStringList m_microphones;
    QVariantMap m_voiceStatus;
    QVariantMap m_acInstall;
    QString m_bindCandidate;
    QString m_bindCandidateText;
    QVariantMap m_driver;
    QVariantList m_goals;
    qint64 m_nextLocalId = -1;
};

} // namespace genxrace
