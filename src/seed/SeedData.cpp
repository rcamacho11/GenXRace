#include "seed/SeedData.h"

#include "store/Database.h"
#include "store/LapSamples.h"
#include "store/ProfileStore.h"
#include "store/SessionStore.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QStringList>
#include <QTimeZone>

#include <algorithm>
#include <cmath>
#include <limits>

namespace genxrace {

namespace {

constexpr double kPi = 3.14159265358979323846;

// ---------------------------------------------------------------------------
// Deterministic random numbers. SplitMix64, so every compiler and run gives the same values
// (std:: distributions are not the same across standard libraries).
// ---------------------------------------------------------------------------
class Random
{
public:
    explicit Random(quint64 seed)
        : m_state(seed)
    {
    }
    quint64 next()
    {
        quint64 z = (m_state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }
    // 0 to 1
    double unit() { return double(next() >> 11) / double(1ull << 53); }

private:
    quint64 m_state;
};

// ---------------------------------------------------------------------------
// Reading the fixture files
// ---------------------------------------------------------------------------

// AC's JSON is not strict: ui_car.json can hold raw line breaks and tabs inside strings (the
// Abarth 500 EsseEsse does). Turn control characters inside strings into spaces, then parse.
// Plan step 2 (AcJson in ContentCatalog) does this for the whole install.
QJsonObject readAcJson(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        *error = QStringLiteral("Cannot read %1").arg(path);
        return {};
    }
    QByteArray text = f.readAll();
    bool inString = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const char c = text.at(i);
        if (inString) {
            if (c == '\\') {
                ++i;
            } else if (c == '"') {
                inString = false;
            } else if (static_cast<unsigned char>(c) < 0x20) {
                text[i] = ' ';
            }
        } else if (c == '"') {
            inString = true;
        }
    }
    QJsonParseError parseError;
    const QJsonDocument doc = QJsonDocument::fromJson(text, &parseError);
    if (!doc.isObject()) {
        *error = QStringLiteral("%1: %2").arg(path, parseError.errorString());
        return {};
    }
    return doc.object();
}

// sections.ini: [SECTION_n] with IN, OUT and TEXT. Names are kept exactly as written; an empty
// TEXT becomes "Turn n" (docs/database.md, corners.name).
QList<CornerInfo> readSections(const QString &path, QString *error)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        *error = QStringLiteral("Cannot read %1").arg(path);
        return {};
    }
    static const QRegularExpression header(QStringLiteral("^\\[SECTION_(\\d+)\\]$"));
    QMap<int, CornerInfo> byNo;
    int current = -1;
    const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
    for (QString line : lines) {
        line = line.trimmed();
        const auto m = header.match(line);
        if (m.hasMatch()) {
            current = m.captured(1).toInt();
            byNo[current].cornerNo = current;
            continue;
        }
        const qsizetype eq = line.indexOf(QLatin1Char('='));
        if (current < 0 || eq < 0)
            continue;
        const QString key = line.left(eq).trimmed().toUpper();
        const QString value = line.mid(eq + 1).trimmed();
        CornerInfo &c = byNo[current];
        if (key == QLatin1String("IN"))
            c.startPos = value.toDouble();
        else if (key == QLatin1String("OUT"))
            c.endPos = value.toDouble();
        else if (key == QLatin1String("TEXT"))
            c.name = value;
    }
    QList<CornerInfo> corners;
    for (CornerInfo c : byNo) {
        if (c.name.isEmpty())
            c.name = QStringLiteral("Turn %1").arg(c.cornerNo + 1);
        c.source = QStringLiteral("sections_ini");
        corners.append(c);
    }
    if (corners.isEmpty())
        *error = QStringLiteral("No sections in %1").arg(path);
    return corners;
}

struct Track
{
    LayoutInfo info;
    QList<CornerInfo> corners;
};

bool loadTrack(const QString &fixtures, const QString &trackId, const QString &layout, Track *track,
               QString *error)
{
    const QString base = fixtures + QStringLiteral("/tracks/") + trackId;
    const QString ui = layout.isEmpty() ? base + QStringLiteral("/ui/ui_track.json")
                                        : base + QStringLiteral("/ui/%1/ui_track.json").arg(layout);
    const QString sections = layout.isEmpty() ? base + QStringLiteral("/data/sections.ini")
                                              : base + QStringLiteral("/%1/data/sections.ini").arg(layout);
    const QJsonObject json = readAcJson(ui, error);
    if (json.isEmpty())
        return false;
    track->info.trackId = trackId;
    track->info.layout = layout;
    track->info.name = json.value(QStringLiteral("name")).toString();
    track->info.lengthM = json.value(QStringLiteral("length")).toVariant().toString().toDouble();
    track->info.country = json.value(QStringLiteral("country")).toString();
    if (track->info.name.isEmpty() || track->info.lengthM <= 0) {
        *error = QStringLiteral("%1 has no name or length").arg(ui);
        return false;
    }
    track->corners = readSections(sections, error);
    return !track->corners.isEmpty();
}

// How a car behaves in the generator. Classes come from here because tag-based class detection
// is ContentCatalog's job (plan step 2).
struct CarModel
{
    CarInfo info;
    double vMaxKmh;
    double brakeMs2;
    double accelMs2;
    double cornerFactor;
    double fuelPerKm;
    QString compound;
};

bool loadCar(const QString &fixtures, const QString &carId, const QString &carClass, CarModel *car,
             QString *error)
{
    const QJsonObject json = readAcJson(fixtures + QStringLiteral("/cars/%1/ui/ui_car.json").arg(carId), error);
    if (json.isEmpty())
        return false;
    car->info.carId = carId;
    car->info.name = json.value(QStringLiteral("name")).toString();
    car->info.brand = json.value(QStringLiteral("brand")).toString();
    car->info.carClass = carClass;
    if (car->info.name.isEmpty()) {
        *error = QStringLiteral("%1 has no name").arg(carId);
        return false;
    }
    return true;
}

// ---------------------------------------------------------------------------
// The lap generator
// ---------------------------------------------------------------------------

const QStringList kCauses = {QStringLiteral("brake_point"), QStringLiteral("release"), QStringLiteral("min_speed"),
                             QStringLiteral("throttle"),    QStringLiteral("coast"),   QStringLiteral("lockup"),
                             QStringLiteral("wheelspin")};

// One action per cause, said after the corner name (docs/ui-ux.md: corner first, one action).
QString actionFor(const QString &cause)
{
    if (cause == QLatin1String("brake_point"))
        return QStringLiteral("brake later");
    if (cause == QLatin1String("release"))
        return QStringLiteral("release the brake more slowly");
    if (cause == QLatin1String("min_speed"))
        return QStringLiteral("carry more speed to the apex");
    if (cause == QLatin1String("throttle"))
        return QStringLiteral("throttle earlier");
    if (cause == QLatin1String("coast"))
        return QStringLiteral("less coasting");
    if (cause == QLatin1String("lockup"))
        return QStringLiteral("ease the brake, fronts locking");
    return QStringLiteral("smoother on the throttle");
}

struct CornerError
{
    double brakeEarlyM = 0;
    double coastM = 0;
    double minSpeedLoss = 0; // fraction of apex speed
    double releaseLoss = 0;  // fraction of apex speed, from letting off the brake too fast
    double throttleLateM = 0;
    bool lockup = false;
    bool wheelspin = false;
};

struct ModelCorner
{
    int cornerNo;
    QString name;
    double apexM;
    double vMinMs;
};

struct GeneratedLap
{
    LapSamples samples;
    QVector<double> timeAtSample; // seconds
    double totalS = 0;
};

class Generator
{
public:
    Generator(const Track &track, const CarModel &car)
        : m_car(car)
        , m_length(track.info.lengthM)
        , m_count(int(std::floor(m_length / LapSamples::kStepM)) + 1)
    {
        for (const CornerInfo &c : track.corners) {
            if (c.name.contains(QLatin1String("Straight"), Qt::CaseInsensitive) || c.endPos <= c.startPos)
                continue;
            const double sectionM = (c.endPos - c.startPos) * m_length;
            // Short sections are tight corners. Rough, but it gives club lap times.
            const double vMinKmh = std::min(car.vMaxKmh - 15, (62.0 + 0.14 * sectionM) * car.cornerFactor);
            m_corners.append({c.cornerNo, c.name, (c.startPos + c.endPos) / 2 * m_length, vMinKmh / 3.6});
        }
        m_ideal = generate({});
    }

    const QList<ModelCorner> &corners() const { return m_corners; }
    const GeneratedLap &ideal() const { return m_ideal; }
    int sampleCount() const { return m_count; }
    double positionM(int i) const { return std::min(m_length, i * double(LapSamples::kStepM)); }

    // Speed envelope of one corner at lap distance d, apex taken on this lap and its neighbours.
    double envelope(const ModelCorner &c, const CornerError &e, double d, int *phase) const
    {
        const double vMin = c.vMinMs * (1.0 - e.minSpeedLoss - e.releaseLoss);
        const double accel = m_car.accelMs2 * (e.wheelspin ? 0.75 : 1.0);
        double best = std::numeric_limits<double>::max();
        for (double apex : {c.apexM - m_length, c.apexM, c.apexM + m_length}) {
            double v;
            int p;
            if (d <= apex) {
                const double dist = apex - d - e.brakeEarlyM - e.coastM;
                v = dist <= 0 ? vMin : std::sqrt(vMin * vMin + 2 * m_car.brakeMs2 * dist);
                p = dist <= 0 ? (apex - d <= e.coastM + e.brakeEarlyM && apex - d > e.brakeEarlyM ? 3 : 2) : 1;
            } else {
                // Acceleration falls off with speed (drag): v^2 = V^2 - (V^2 - vMin^2) e^(-2 a x / V^2).
                const double dist = d - apex - e.throttleLateM;
                const double top = m_car.vMaxKmh / 3.6;
                v = dist <= 0 ? vMin
                              : std::sqrt(top * top - (top * top - vMin * vMin) * std::exp(-2 * accel * dist / (top * top)));
                p = dist <= 0 ? 2 : 4;
            }
            if (v < best) {
                best = v;
                *phase = p;
            }
        }
        return best;
    }

    GeneratedLap generate(const QMap<int, CornerError> &errors, double shortcut = 1.0) const
    {
        GeneratedLap lap;
        lap.samples = LapSamples(m_count);
        lap.timeAtSample.resize(m_count);
        const double vMax = m_car.vMaxKmh / 3.6;
        const double radius = m_length / (2 * kPi);

        QVector<double> speed(m_count);
        QVector<int> phase(m_count, 0);    // 0 flat out, 1 braking, 2 at apex speed, 3 coasting, 4 accelerating
        QVector<int> binding(m_count, -1); // index into m_corners
        for (int i = 0; i < m_count; ++i) {
            const double d = positionM(i);
            double v = vMax;
            for (int c = 0; c < m_corners.size(); ++c) {
                int p = 0;
                const double env = envelope(m_corners.at(c), errors.value(m_corners.at(c).cornerNo), d, &p);
                if (env < v) {
                    v = env;
                    phase[i] = p;
                    binding[i] = c;
                }
            }
            speed[i] = v;
        }

        double t = 0;
        for (int i = 0; i < m_count; ++i) {
            if (i > 0) {
                const double ds = positionM(i) - positionM(i - 1);
                t += ds / ((speed[i] + speed[i - 1]) / 2) * shortcut;
            }
            lap.timeAtSample[i] = t;

            const double kmh = speed[i] * 3.6;
            const CornerError e = binding[i] >= 0 ? errors.value(m_corners.at(binding[i]).cornerNo) : CornerError();
            double throttle = 1.0;
            double brake = 0.0;
            switch (phase[i]) {
            case 1: { // braking: hard at first, trailing off towards the apex
                throttle = 0;
                const double toApex = std::abs(m_corners.at(binding[i]).apexM - positionM(i));
                brake = std::clamp(0.35 + toApex / 120.0, 0.35, e.lockup ? 1.0 : 0.92);
                if (e.releaseLoss > 0)
                    brake = std::min(brake, 0.2 + toApex / 200.0);
                break;
            }
            case 2:
                throttle = 0.25;
                break;
            case 3:
                throttle = 0;
                break;
            case 4:
                throttle = e.wheelspin ? 0.8 : 1.0;
                break;
            default:
                break;
            }
            const int gear = std::clamp(1 + int(kmh / (m_car.vMaxKmh / 6.0)), 1, 6);
            const double gearLow = (gear - 1) * m_car.vMaxKmh / 6.0;
            const double rpm = 4500 + 3500 * std::clamp((kmh - gearLow) / (m_car.vMaxKmh / 6.0), 0.0, 1.0);
            const double angle = 2 * kPi * positionM(i) / m_length;
            const double wobble = 1 + 0.08 * std::sin(3 * angle) + 0.04 * std::cos(5 * angle);
            const double steer = binding[i] >= 0 && phase[i] != 0
                ? (binding[i] % 2 == 0 ? 1 : -1) * std::clamp(900.0 / std::max(kmh, 40.0), 2.0, 90.0)
                : 0.0;

            LapSamples &s = lap.samples;
            s.set(LapSamples::Speed, i, float(kmh));
            s.set(LapSamples::Throttle, i, float(throttle));
            s.set(LapSamples::Brake, i, float(brake));
            s.set(LapSamples::Steering, i, float(steer));
            s.set(LapSamples::Gear, i, float(gear));
            s.set(LapSamples::Rpm, i, float(rpm));
            for (int w = 0; w < 4; ++w) {
                const double warm = std::min(1.0, positionM(i) / 2000.0);
                s.set(LapSamples::TyreTempFL + w, i, float(78 + 8 * warm + (w < 2 ? 3 : 0) + 4 * brake));
                s.set(LapSamples::PsiFL + w, i, float(26.2 + 1.2 * warm + (w < 2 ? 0.2 : 0)));
                double slip = 0.02 + 0.03 * std::abs(steer) / 90.0;
                if (e.lockup && phase[i] == 1 && w < 2)
                    slip = 0.6;
                if (e.wheelspin && phase[i] == 4 && w >= 2 && kmh < 140)
                    slip = 0.5;
                s.set(LapSamples::SlipFL + w, i, float(slip));
            }
            s.set(LapSamples::PosX, i, float(radius * wobble * std::cos(angle)));
            s.set(LapSamples::PosZ, i, float(radius * wobble * std::sin(angle)));
            s.set(LapSamples::LapTimeMs, i, float(t * 1000));
        }
        lap.totalS = t;
        return lap;
    }

    // The metrics CoachEngine will work out, for one corner of a generated lap.
    CornerResult measure(const GeneratedLap &lap, const ModelCorner &c, const CornerError &e,
                         const QString &cause) const
    {
        CornerResult r;
        r.cornerNo = c.cornerNo;
        r.cause = cause;
        r.lockup = e.lockup;
        r.wheelspin = e.wheelspin;

        const int apex = std::clamp(int(std::lround(c.apexM / LapSamples::kStepM)), 0, m_count - 1);
        const int from = std::max(0, apex - 60);
        const int to = std::min(m_count - 1, apex + 60);
        auto window = [&](const GeneratedLap &l) { return l.timeAtSample[to] - l.timeAtSample[from]; };
        r.timeLostMs = int(std::lround((window(lap) - window(m_ideal)) * 1000));
        r.timeMs = int(std::lround(window(lap) * 1000));

        const LapSamples &s = lap.samples;
        double minSpeed = std::numeric_limits<double>::max();
        double peak = 0;
        for (int i = from; i <= to; ++i) {
            const double v = s.value(LapSamples::Speed, i);
            if (v < minSpeed) {
                minSpeed = v;
                r.minSpeedAtM = positionM(i);
            }
            peak = std::max(peak, double(s.value(LapSamples::Brake, i)));
            if (!r.brakePointM && i < apex && s.value(LapSamples::Brake, i) > 0.1f)
                r.brakePointM = positionM(i);
            if (!r.throttlePointM && i > apex && s.value(LapSamples::Throttle, i) >= 0.5f)
                r.throttlePointM = positionM(i);
            if (!r.fullThrottleS && i > apex && s.value(LapSamples::Throttle, i) >= 0.99f)
                r.fullThrottleS = lap.timeAtSample[i] - lap.timeAtSample[apex];
        }
        r.minSpeedKmh = minSpeed;
        if (peak > 0)
            r.peakBrake = peak;
        if (e.coastM > 0)
            r.coastS = e.coastM / std::max(1.0, c.vMinMs);
        return r;
    }

private:
    const CarModel &m_car;
    double m_length;
    int m_count;
    QList<ModelCorner> m_corners;
    GeneratedLap m_ideal;
};

// ---------------------------------------------------------------------------
// The data set
// ---------------------------------------------------------------------------

qint64 utcMs(int year, int month, int day, int hour, int minute)
{
    return QDateTime(QDate(year, month, day), QTime(hour, minute), QTimeZone::UTC).toMSecsSinceEpoch();
}

QString lapTimeText(int ms)
{
    return QStringLiteral("%1:%2.%3")
        .arg(ms / 60000)
        .arg((ms / 1000) % 60, 2, 10, QLatin1Char('0'))
        .arg((ms % 1000) / 100);
}

struct SessionPlan
{
    QString carId;
    QString trackId;
    QString layout;
    QString type;
    qint64 startedAt;
    int laps;
    double skill;          // 1 = a club driver's usual mistakes, lower is cleaner
    bool engineerOn = true;
    bool crashed = false;  // no end time, last lap incomplete
    bool tiedBest = false; // two clean laps with the same time
    bool fasterInvalid = false;
    bool pitLaps = false;  // out lap and in lap through the pit lane
    std::optional<int> carCount;
    std::optional<int> positionStart;
    std::optional<int> positionFinish;
    QString notes;
};

} // namespace

QString SeedData::defaultFixturesDir()
{
    return QStringLiteral(":/genxrace/fixtures/ac");
}

bool SeedData::write(Database &db, QString *error, const QString &fixtures)
{
    QString scratch;
    if (!error)
        error = &scratch;

    SessionStore sessions(db);
    ProfileStore profiles(db);
    if (!sessions.sessions().isEmpty()) {
        *error = QStringLiteral("The database already has sessions; seed an empty one");
        return false;
    }

    // Cars and tracks, from the fixture copies of the real files.
    QMap<QString, CarModel> cars;
    const struct
    {
        const char *id;
        const char *carClass;
        double vMax, brake, accel, corner, fuel;
        const char *compound;
    } carTable[] = {
        {"ks_ferrari_488_gt3", "GT3", 275, 16, 6.0, 1.00, 0.45, "Slick Medium"},
        {"ks_porsche_cayman_gt4_clubsport", "GT4", 250, 13, 5.0, 0.90, 0.40, "Slick Hard"},
        {"ks_mazda_mx5_cup", "Race", 205, 11, 3.8, 0.85, 0.25, "Semislick"},
        {"abarth500", "Street", 205, 9, 3.0, 0.78, 0.22, "Street"},
    };
    for (const auto &c : carTable) {
        CarModel car{{}, c.vMax, c.brake, c.accel, c.corner, c.fuel, QString::fromLatin1(c.compound)};
        if (!loadCar(fixtures, QString::fromLatin1(c.id), QString::fromLatin1(c.carClass), &car, error))
            return false;
        cars.insert(car.info.carId, car);
    }
    QMap<QString, Track> tracks;
    for (const auto &[id, layout] : {std::pair<const char *, const char *>{"spa", ""},
                                     {"ks_brands_hatch", "gp"},
                                     {"ks_brands_hatch", "indy"}}) {
        Track t;
        if (!loadTrack(fixtures, QString::fromLatin1(id), QString::fromLatin1(layout), &t, error))
            return false;
        tracks.insert(t.info.trackId + QLatin1Char('/') + t.info.layout, t);
    }

    // The driver.
    const qint64 profileAt = utcMs(2026, 10, 28, 18, 0);
    if (!profiles.setProfile(QStringLiteral("Dev Driver"), QStringLiteral("club"),
                             QStringLiteral("I left-foot brake. New to GT3, coming from MX5 Cup."), profileAt)) {
        *error = profiles.lastError();
        return false;
    }

    // Four weeks of driving, oldest first.
    const QList<SessionPlan> plan = {
        {"ks_ferrari_488_gt3", "spa", "", "practice", utcMs(2026, 10, 31, 19, 0), 8, 1.0, true, false, false, false, false,
         {}, {}, {}, QStringLiteral("First run in the 488 at Spa. Braking far too early for La Source.")},
        {"ks_ferrari_488_gt3", "spa", "", "qualify", utcMs(2026, 11, 3, 19, 30), 5, 0.7, true, false, true},
        {"ks_porsche_cayman_gt4_clubsport", "ks_brands_hatch", "gp", "practice", utcMs(2026, 11, 7, 18, 0), 10, 0.9},
        {"ks_mazda_mx5_cup", "ks_brands_hatch", "indy", "race", utcMs(2026, 11, 10, 20, 0), 12, 0.8, true, false, false,
         false, false, 16, 9, 5},
        {"ks_ferrari_488_gt3", "spa", "", "race", utcMs(2026, 11, 14, 19, 0), 8, 0.6, true, false, false, true, false,
         20, 4, 2},
        {"abarth500", "ks_brands_hatch", "indy", "hotlap", utcMs(2026, 11, 18, 17, 45), 6, 0.9, false},
        {"ks_porsche_cayman_gt4_clubsport", "ks_brands_hatch", "gp", "practice", utcMs(2026, 11, 21, 18, 30), 4, 0.8,
         true, true},
        {"ks_ferrari_488_gt3", "spa", "", "practice", utcMs(2026, 11, 25, 19, 15), 10, 0.55, true, false, false, false,
         true, {}, {}, {}, QStringLiteral("Tyre pressures 0.4 psi lower on the fronts. Better in Double Gauche.")},
        {"ks_ferrari_488_gt3", "ks_brands_hatch", "gp", "hotlap", utcMs(2026, 11, 27, 20, 0), 6, 0.5},
    };

    int lapCounter = 0;
    for (int si = 0; si < plan.size(); ++si) {
        const SessionPlan &p = plan.at(si);
        const CarModel &car = cars[p.carId];
        const Track &track = tracks[p.trackId + QLatin1Char('/') + p.layout];
        Generator gen(track, car);
        Random rnd(1000 + quint64(si));

        SessionStart start;
        start.car = car.info;
        start.layout = track.info;
        start.corners = track.corners;
        start.sessionType = p.type;
        start.startedAt = p.startedAt;
        start.weather = si % 3 == 2 ? QStringLiteral("4_mid_clear") : QStringLiteral("3_clear");
        start.airTempC = 18 + si % 5;
        start.roadTempC = 24 + (si % 5) * 2;
        start.grip = 0.96 + 0.01 * (si % 4);
        start.tyreCompound = car.compound;
        start.fuelStartL = std::ceil(car.fuelPerKm * track.info.lengthM / 1000.0 * (p.laps + 2));
        start.absSetting = car.info.carClass == QLatin1String("Street") ? 1.0 : 0.5;
        start.tcSetting = car.info.carClass == QLatin1String("Street") ? 1.0 : 0.4;
        start.carCount = p.carCount;
        start.positionStart = p.positionStart;
        start.engineerOn = p.engineerOn;
        start.notes = p.notes;
        const auto sessionId = sessions.startSession(start);
        if (!sessionId) {
            *error = sessions.lastError();
            return false;
        }

        if (p.engineerOn && p.pitLaps) {
            // A question asked in the pits, before the first lap.
            const Call question{std::nullopt, p.startedAt + 30000, QStringLiteral("driver"), QStringLiteral("question"),
                                QStringLiteral("How were the front tyres last time?"), true};
            const Call answer{std::nullopt, p.startedAt + 34000, QStringLiteral("engineer"), QStringLiteral("answer"),
                              QStringLiteral("Fronts ran hot, 97 degrees peak. Try 0.4 psi less."), true};
            if (!sessions.addCall(*sessionId, question) || !sessions.addCall(*sessionId, answer)) {
                *error = sessions.lastError();
                return false;
            }
        }

        qint64 clock = p.startedAt + 60000;
        QMap<int, CornerError> tiedErrors;
        for (int lapNo = 1; lapNo <= p.laps; ++lapNo, ++lapCounter) {
            const bool outLap = p.pitLaps && lapNo == 1;
            const bool inLap = p.pitLaps && lapNo == p.laps;
            const bool incomplete = p.crashed && lapNo == p.laps;
            const bool cut = p.fasterInvalid && lapNo == 3;
            const bool tied = p.tiedBest && (lapNo == 2 || lapNo == 4);

            // Mistakes: random, smaller as the driver improves, and one planned cause per lap so
            // every cause appears in the data set.
            QMap<int, CornerError> errors;
            const double skill = p.skill * (1.0 - 0.04 * lapNo) * (outLap || inLap ? 1.6 : 1.0);
            for (const ModelCorner &c : gen.corners()) {
                CornerError e;
                e.brakeEarlyM = rnd.unit() * 10 * skill;
                e.minSpeedLoss = rnd.unit() * 0.035 * skill;
                e.throttleLateM = rnd.unit() * 12 * skill;
                errors.insert(c.cornerNo, e);
            }
            const int focusIndex = lapCounter % int(gen.corners().size());
            const QString focusCause = kCauses.at(lapCounter % kCauses.size());
            CornerError &focus = errors[gen.corners().at(focusIndex).cornerNo];
            if (focusCause == QLatin1String("brake_point"))
                focus.brakeEarlyM += 25 * p.skill;
            else if (focusCause == QLatin1String("release"))
                focus.releaseLoss = 0.06 * p.skill;
            else if (focusCause == QLatin1String("min_speed"))
                focus.minSpeedLoss += 0.07 * p.skill;
            else if (focusCause == QLatin1String("throttle"))
                focus.throttleLateM += 30 * p.skill;
            else if (focusCause == QLatin1String("coast"))
                focus.coastM = 30 * p.skill;
            else if (focusCause == QLatin1String("lockup")) {
                focus.lockup = true;
                focus.brakeEarlyM += 8 * p.skill;
                focus.minSpeedLoss += 0.03 * p.skill;
            } else {
                focus.wheelspin = true;
                focus.throttleLateM += 6 * p.skill;
            }

            if (tied) {
                // Two clean laps, identical mistakes, identical time: ties go to the earlier lap.
                if (tiedErrors.isEmpty()) {
                    for (auto it = errors.begin(); it != errors.end(); ++it) {
                        it->brakeEarlyM *= 0.1;
                        it->minSpeedLoss *= 0.1;
                        it->throttleLateM *= 0.1;
                        it->releaseLoss *= 0.1;
                        it->coastM *= 0.1;
                    }
                    tiedErrors = errors;
                } else {
                    errors = tiedErrors;
                }
            }
            if (cut)
                errors.clear(); // a clean lap with a cut chicane: faster than any valid lap

            const GeneratedLap generated = gen.generate(errors, cut ? 0.985 : 1.0);

            LapRecord lap;
            lap.lapNo = lapNo;
            lap.timeMs = int(std::lround(generated.totalS * 1000));
            if (incomplete)
                lap.timeMs = int(std::lround(generated.totalS * 1000 * 0.55));
            lap.valid = !(outLap || inLap || incomplete || cut);
            lap.invalidReason = incomplete ? QStringLiteral("incomplete")
                : (outLap || inLap)        ? QStringLiteral("pit_lane")
                : cut                      ? QStringLiteral("tyres_out")
                                           : QString();
            lap.fuelUsedL = std::round(car.fuelPerKm * track.info.lengthM / 1000.0 * 100) / 100;
            clock += lap.timeMs;
            lap.completedAt = clock;

            const int n = gen.sampleCount();
            const int s1 = int(generated.timeAtSample[n / 3] * 1000);
            const int s2 = int(generated.timeAtSample[2 * n / 3] * 1000) - s1;
            lap.sectorsMs = {s1, s2, int(std::lround(generated.totalS * 1000)) - s1 - s2};
            if (incomplete)
                lap.sectorsMs = {s1};

            const QStringList wheels = {QStringLiteral("FL"), QStringLiteral("FR"), QStringLiteral("RL"),
                                        QStringLiteral("RR")};
            for (int w = 0; w < 4; ++w) {
                const double warm = std::min(1.0, lapNo / 3.0);
                const double core = 74 + 12 * warm + (w < 2 ? 4 : 0) + (car.info.carClass == QLatin1String("GT3") ? 3 : 0);
                lap.tyres.append({wheels.at(w), core, core + 9, core + 2, core, core - 2,
                                  26.0 + 1.6 * warm + (w < 2 ? 0.2 : 0), 1.0 - 0.0025 * lapNo});
            }

            if (!incomplete)
                lap.samples = generated.samples;

            // Corner results for every corner the generator models, the planned one with its cause.
            const ModelCorner *worst = nullptr;
            int worstLoss = std::numeric_limits<int>::min();
            if (!incomplete) {
                for (int ci = 0; ci < gen.corners().size(); ++ci) {
                    const ModelCorner &c = gen.corners().at(ci);
                    const CornerError e = errors.value(c.cornerNo);
                    QString cause;
                    if (ci == focusIndex && !cut) {
                        cause = focusCause;
                    } else if (e.brakeEarlyM > 0 || e.throttleLateM > 0 || e.minSpeedLoss > 0) {
                        const double b = e.brakeEarlyM / 10, m = e.minSpeedLoss / 0.035, t = e.throttleLateM / 12;
                        cause = b >= m && b >= t ? QStringLiteral("brake_point")
                            : m >= t             ? QStringLiteral("min_speed")
                                                 : QStringLiteral("throttle");
                    }
                    CornerResult r = gen.measure(generated, c, e, cause);
                    if (r.timeLostMs < 15)
                        r.cause.clear(); // too small to talk about
                    if (r.timeLostMs > worstLoss) {
                        worstLoss = r.timeLostMs;
                        worst = &c;
                    }
                    lap.corners.append(r);
                }
            }

            // What was said: the coach's call for the worst corner, a debrief every 4 laps, and
            // a question with its answer once in some sessions. Nothing when the engineer is off.
            if (p.engineerOn && worst && worstLoss > 0) {
                QString cause;
                for (const CornerResult &r : lap.corners) {
                    if (r.cornerNo == worst->cornerNo)
                        cause = r.cause;
                }
                if (!cause.isEmpty()) {
                    lap.calls.append({worst->cornerNo, clock - 20000, QStringLiteral("coach"), QStringLiteral("call"),
                                      worst->name + QStringLiteral(", ") + actionFor(cause), lapNo % 5 != 0});
                }
                if (lapNo % 4 == 0) {
                    lap.calls.append({std::nullopt, clock + 3000, QStringLiteral("engineer"), QStringLiteral("debrief"),
                                      QStringLiteral("Lap %1, %2. Most time lost at %3, %4 tenths.")
                                          .arg(lapNo)
                                          .arg(lapTimeText(lap.timeMs), worst->name)
                                          .arg(std::max(1, worstLoss / 100)),
                                      true});
                }
                if ((si == 0 || si == 4) && lapNo == 3) {
                    lap.calls.append({std::nullopt, clock + 8000, QStringLiteral("driver"), QStringLiteral("question"),
                                      QStringLiteral("Where am I losing the most time?"), true});
                    lap.calls.append({worst->cornerNo, clock + 11000, QStringLiteral("engineer"), QStringLiteral("answer"),
                                      QStringLiteral("%1, about %2 tenths a lap. %3.")
                                          .arg(worst->name)
                                          .arg(std::max(1, worstLoss / 100))
                                          .arg(actionFor(cause.isEmpty() ? QStringLiteral("brake_point") : cause)),
                                      true});
                }
            }

            if (!sessions.addLap(*sessionId, lap)) {
                *error = sessions.lastError();
                return false;
            }
        }
        if (!p.crashed && !sessions.endSession(*sessionId, clock + 90000, p.positionFinish)) {
            *error = sessions.lastError();
            return false;
        }
    }

    // Goals: active, done and dropped, one tied to La Source and one to a car on a layout.
    const auto spa = sessions.layoutId(QStringLiteral("spa"), QString());
    const auto gp = sessions.layoutId(QStringLiteral("ks_brands_hatch"), QStringLiteral("gp"));
    if (!spa || !gp) {
        *error = QStringLiteral("Seeded layouts are missing");
        return false;
    }
    const auto laSource = sessions.cornerId(*spa, 0);
    const QList<Goal> goals = {
        {0, QStringLiteral("braking"), QStringLiteral("Trail braking into slow corners"),
         QStringLiteral("Keep some brake on to the apex at La Source."), QStringLiteral("ks_ferrari_488_gt3"), spa,
         laSource, QStringLiteral("active"), utcMs(2026, 10, 31, 21, 0), std::nullopt},
        {0, QStringLiteral("consistency"), QStringLiteral("Five laps within half a second"), QString(), QString(),
         std::nullopt, std::nullopt, QStringLiteral("active"), utcMs(2026, 11, 3, 21, 0), std::nullopt},
        {0, QStringLiteral("exit"), QStringLiteral("Earlier throttle out of Druids Bend"), QString(),
         QStringLiteral("ks_porsche_cayman_gt4_clubsport"), gp, std::nullopt, QStringLiteral("active"),
         utcMs(2026, 11, 7, 20, 0), std::nullopt},
        {0, QStringLiteral("tyres"), QStringLiteral("Keep the fronts under 95 degrees"), QString(), QString(),
         std::nullopt, std::nullopt, QStringLiteral("done"), utcMs(2026, 11, 14, 21, 0), utcMs(2026, 11, 25, 21, 0)},
        {0, QStringLiteral("racecraft"), QStringLiteral("Clean starts"), QString(), QString(), std::nullopt,
         std::nullopt, QStringLiteral("dropped"), utcMs(2026, 11, 10, 22, 0), utcMs(2026, 11, 21, 21, 0)},
    };
    for (const Goal &g : goals) {
        if (!profiles.addGoal(g)) {
            *error = profiles.lastError();
            return false;
        }
    }
    return true;
}

SeedCounts SeedData::counts(const Database &db)
{
    auto count = [&](const char *sql) {
        QSqlQuery q(db.connection());
        return q.exec(QString::fromLatin1(sql)) && q.next() ? q.value(0).toInt() : -1;
    };
    SeedCounts c;
    c.sessions = count("SELECT count(*) FROM sessions");
    c.laps = count("SELECT count(*) FROM laps");
    c.invalidLaps = count("SELECT count(*) FROM laps WHERE valid = 0");
    c.samples = count("SELECT count(*) FROM lap_samples");
    c.cornerResults = count("SELECT count(*) FROM corner_results");
    c.calls = count("SELECT count(*) FROM calls");
    c.goals = count("SELECT count(*) FROM goals");
    return c;
}

QByteArray SeedData::checksum(const Database &db)
{
    QCryptographicHash hash(QCryptographicHash::Sha256);
    QSqlQuery tables(db.connection());
    tables.exec(QStringLiteral("SELECT name FROM sqlite_schema WHERE type = 'table' AND name NOT LIKE 'sqlite_%' "
                               "ORDER BY name"));
    while (tables.next()) {
        const QString table = tables.value(0).toString();
        QSqlQuery columns(db.connection());
        columns.exec(QStringLiteral("SELECT count(*) FROM pragma_table_info('%1')").arg(table));
        const int n = columns.next() ? columns.value(0).toInt() : 0;
        QStringList order;
        for (int i = 1; i <= n; ++i)
            order << QString::number(i);

        QSqlQuery rows(db.connection());
        rows.exec(QStringLiteral("SELECT * FROM %1 ORDER BY %2").arg(table, order.join(QLatin1Char(','))));
        hash.addData(table.toUtf8());
        while (rows.next()) {
            for (int i = 0; i < n; ++i) {
                const QVariant v = rows.value(i);
                hash.addData(v.isNull() ? QByteArrayLiteral("\x01NULL") : v.toByteArray());
                hash.addData(QByteArrayLiteral("\x1f"));
            }
            hash.addData(QByteArrayLiteral("\x1e"));
        }
    }
    return hash.result().toHex();
}

} // namespace genxrace
