#pragma once

#include <QObject>
#include <QTimer>
#include <random>
#include <vector>

class QAudioSink;
class QIODevice;

// The machine room, synthesised: the hum of the motor-generator set, the
// growl of the hoist motor, the whir of the door operator, and the clack of
// every relay and contactor as it picks up and drops out. Nothing is
// recorded; each sound is made from noise and damped tones as it is played.
class Sound : public QObject {
    Q_OBJECT

public:
    explicit Sound(QObject *parent = nullptr);
    ~Sound() override;

    // How hard each running machine is working, 0 to 1.
    void setLevels(double mg, double hoist, double door);
    // A relay's armature striking: weight 0 for a small relay, 1 for a
    // heavy contactor; a pickup strikes harder than a dropout.
    void click(double weight, bool pickup);
    // The brake shoes setting on the drum, or lifting off it.
    void brake(bool set);
    // The hall gong: one stroke for up, two for down.
    void gong(int strokes);
    // A fuse link blowing.
    void bang();
    bool working() const { return m_sink != nullptr; }

private:
    struct Strike {
        double age;
        double weight;
        double tone;
        double decay;
        double noise;
    };
    void pump();
    void wake();

    QAudioSink *m_sink = nullptr;
    QIODevice *m_device = nullptr;
    QTimer m_timer;
    std::vector<Strike> m_strikes;
    std::mt19937 m_random{7};
    double m_mg = 0, m_hoist = 0, m_door = 0;
    double m_mgShown = 0, m_hoistShown = 0, m_doorShown = 0;
    double m_phase[6] = {};
    double m_noise = 0;
};
