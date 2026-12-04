#pragma once

#include <QByteArray>
#include <QMetaType>
#include <QVector>

#include <optional>

namespace genxrace {

// A whole lap every 5 m, as stored in lap_samples (docs/database.md, "Lap samples format 1"):
// sampleCount floats per channel, one channel after another, little-endian float32, qCompress.
class LapSamples
{
public:
    static constexpr int kFormat = 1;
    static constexpr int kChannels = 21;
    static constexpr float kStepM = 5.0f;

    enum Channel {
        Speed = 0,      // km/h
        Throttle = 1,   // 0 to 1
        Brake = 2,      // 0 to 1
        Steering = 3,   // degrees
        Gear = 4,       // 0 = neutral, -1 = reverse
        Rpm = 5,
        TyreTempFL = 6, // degrees C, FL FR RL RR
        PsiFL = 10,     // psi, FL FR RL RR
        SlipFL = 14,    // AC units, FL FR RL RR
        PosX = 18,      // metres
        PosZ = 19,      // metres
        LapTimeMs = 20  // ms at this point, as float
    };

    LapSamples() = default;
    explicit LapSamples(int sampleCount, float stepM = kStepM);

    int sampleCount() const { return m_count; }
    float stepM() const { return m_step; }
    bool isEmpty() const { return m_count == 0; }

    float value(int channel, int index) const { return m_data.at(channel * m_count + index); }
    void set(int channel, int index, float v) { m_data[channel * m_count + index] = v; }

    QByteArray encode() const;
    static std::optional<LapSamples> decode(int format, float stepM, int sampleCount,
                                            const QByteArray &blob);

    bool operator==(const LapSamples &other) const;

private:
    int m_count = 0;
    float m_step = kStepM;
    QVector<float> m_data;
};

} // namespace genxrace

Q_DECLARE_METATYPE(genxrace::LapSamples)
