#include "sound.h"

#include <QAudioFormat>
#include <QAudioSink>
#include <QMediaDevices>
#include <algorithm>
#include <cmath>

namespace {

constexpr int Rate = 22050;

} // namespace

Sound::Sound(QObject *parent) : QObject(parent) {
    QAudioFormat format;
    format.setSampleRate(Rate);
    format.setChannelCount(1);
    format.setSampleFormat(QAudioFormat::Int16);
    const auto device = QMediaDevices::defaultAudioOutput();
    if (device.isNull() || !device.isFormatSupported(format))
        return;
    m_sink = new QAudioSink(device, format, this);
    // About 80 ms ahead: short enough that a relay sounds with its picture.
    m_sink->setBufferSize(Rate * 2 * 8 / 100);
    m_device = m_sink->start();
    m_timer.setInterval(15);
    connect(&m_timer, &QTimer::timeout, this, &Sound::pump);
}

Sound::~Sound() {
    if (m_sink)
        m_sink->stop();
}

void Sound::setLevels(double mg, double hoist, double door) {
    m_mg = std::clamp(mg, 0.0, 1.0);
    m_hoist = std::clamp(hoist, 0.0, 1.2);
    m_door = std::clamp(door, 0.0, 1.0);
    if (m_mg > 0 || m_hoist > 0 || m_door > 0)
        wake();
}

void Sound::click(double weight, bool pickup) {
    std::uniform_real_distribution<double> jitter(0.85, 1.15);
    // A small relay rings high and short; a contactor thumps low and long.
    const double tone = (2400 - 1900 * weight) * jitter(m_random);
    const double decay = (0.006 + 0.03 * weight) * jitter(m_random);
    const double strength = (pickup ? 1.0 : 0.65) * (0.35 + 0.65 * weight);
    m_strikes.push_back({0, strength, tone, decay, 0.6 - 0.3 * weight});
    wake();
}

void Sound::brake(bool set) {
    m_strikes.push_back({0, set ? 1.4 : 0.8, set ? 70.0 : 110.0, set ? 0.09 : 0.05, 0.5});
    wake();
}

void Sound::gong(int strokes) {
    // A struck bell: the fundamental, and its inharmonic partial above,
    // each stroke a moment after the last.
    for (int i = 0; i < strokes; ++i) {
        const double delay = -0.45 * i;
        m_strikes.push_back({delay, 0.55, 784.0, 0.55, 0.0});
        m_strikes.push_back({delay, 0.22, 784.0 * 2.76, 0.18, 0.05});
    }
    wake();
}

void Sound::bang() {
    m_strikes.push_back({0, 2.2, 55.0, 0.12, 1.0});
    m_strikes.push_back({0, 1.0, 900.0, 0.02, 1.0});
    wake();
}

void Sound::wake() {
    if (m_sink && !m_timer.isActive())
        m_timer.start();
}

void Sound::pump() {
    if (!m_device)
        return;
    const qsizetype bytes = m_sink->bytesFree();
    const int frames = int(bytes / 2);
    if (frames <= 0)
        return;
    std::vector<qint16> buffer(frames);
    std::uniform_real_distribution<double> white(-1.0, 1.0);
    const double dt = 1.0 / Rate;
    for (int i = 0; i < frames; ++i) {
        // Levels glide, so a contactor's change doesn't click by itself.
        m_mgShown += (m_mg - m_mgShown) * 0.0004;
        m_hoistShown += (m_hoist - m_hoistShown) * 0.0006;
        m_doorShown += (m_door - m_doorShown) * 0.001;
        double sample = 0;

        // The MG set: mains hum at 120 Hz with its harmonics, and the
        // commutator's whine rising with the set's speed.
        if (m_mgShown > 1e-4) {
            m_phase[0] += 2 * M_PI * 120 * dt;
            m_phase[1] += 2 * M_PI * (90 + 520 * m_mgShown) * dt;
            m_phase[2] += 2 * M_PI * 19.2 * m_mgShown * dt;
            const double wobble = 0.8 + 0.2 * std::sin(m_phase[2]);
            sample += m_mgShown * 0.10 * wobble * (std::sin(m_phase[0]) + 0.35 * std::sin(2 * m_phase[0]));
            sample += m_mgShown * m_mgShown * 0.035 * std::sin(m_phase[1]);
        }
        // The hoist motor: a growl that rises with the car's speed.
        if (m_hoistShown > 1e-4) {
            m_noise += (white(m_random) - m_noise) * 0.05;
            m_phase[3] += 2 * M_PI * (35 + 90 * m_hoistShown) * dt;
            sample += m_hoistShown * (0.07 * std::sin(m_phase[3]) + 0.05 * m_noise);
        }
        // The door operator's small motor.
        if (m_doorShown > 1e-4) {
            m_phase[4] += 2 * M_PI * 230 * dt;
            m_phase[5] += 2 * M_PI * 460 * dt;
            sample += m_doorShown * 0.03 * (std::sin(m_phase[4]) + 0.4 * std::sin(m_phase[5]));
        }
        // Armatures striking their pole faces.
        for (auto &strike : m_strikes) {
            // A strike still to come.
            if (strike.age < 0) {
                strike.age += dt;
                continue;
            }
            const double envelope = strike.weight * std::exp(-strike.age / strike.decay);
            const double noiseEnvelope = std::exp(-strike.age / 0.003);
            sample += envelope * 0.35 * std::sin(2 * M_PI * strike.tone * strike.age)
                      + strike.noise * noiseEnvelope * strike.weight * 0.3 * white(m_random);
            strike.age += dt;
        }
        buffer[i] = qint16(std::clamp(sample, -1.0, 1.0) * 30000);
    }
    m_strikes.erase(std::remove_if(m_strikes.begin(), m_strikes.end(),
                                   [](const Strike &s) { return s.age > s.decay * 8 && s.age > 0.02; }),
                    m_strikes.end());
    m_device->write(reinterpret_cast<const char *>(buffer.data()), qint64(buffer.size()) * 2);
    // Once everything has died away there is nothing to make.
    if (m_strikes.empty() && m_mg <= 0 && m_hoist <= 0 && m_door <= 0 && m_mgShown < 1e-3 && m_hoistShown < 1e-3
        && m_doorShown < 1e-3)
        m_timer.stop();
}
