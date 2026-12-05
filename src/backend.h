#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>
#include <QVariantList>

#include "elevator.h"

// Runs the Elevator against the wall clock (scaled for slow motion) while
// anything is happening, and shows its state to QML. The clock stops once the
// machine is at rest, so an idle window does no work.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(int floors READ floors CONSTANT)
    Q_PROPERTY(double floorHeight READ floorHeight CONSTANT)
    Q_PROPERTY(double slowdownDistance READ slowdownDistance CONSTANT)
    Q_PROPERTY(double levelingZone READ levelingZone CONSTANT)
    Q_PROPERTY(double contractSpeed READ contractSpeed CONSTANT)

    Q_PROPERTY(double time READ time NOTIFY frame)
    Q_PROPERTY(double position READ position NOTIFY frame)
    Q_PROPERTY(double speed READ speed NOTIFY frame)
    Q_PROPERTY(double generatorVoltage READ generatorVoltage NOTIFY frame)
    Q_PROPERTY(double mgSpeed READ mgSpeed NOTIFY frame)
    Q_PROPERTY(double door READ door NOTIFY frame)
    Q_PROPERTY(double advancerCarriage READ advancerCarriage NOTIFY frame)
    Q_PROPERTY(int advancerFloor READ advancerFloor NOTIFY frame)
    Q_PROPERTY(int indicatorFloor READ indicatorFloor NOTIFY frame)
    Q_PROPERTY(int lantern READ lantern NOTIFY frame)

    // What each relay is never changes; whether its coil is energised and its
    // armature picked up does, and those are kept apart so QML's delegates
    // are made once and only rebind.
    Q_PROPERTY(QVariantList relays READ relays CONSTANT)
    Q_PROPERTY(QVariantList carCallRelays READ carCallRelays CONSTANT)
    Q_PROPERTY(QVariantList hallUpRelays READ hallUpRelays CONSTANT)
    Q_PROPERTY(QVariantList hallDownRelays READ hallDownRelays CONSTANT)
    Q_PROPERTY(QVariantList relayPicked READ relayPicked NOTIFY relaysChanged)
    Q_PROPERTY(QVariantList relayCoil READ relayCoil NOTIFY relaysChanged)
    Q_PROPERTY(QVariantList log READ log NOTIFY logChanged)
    Q_PROPERTY(bool stopSwitch READ stopSwitch NOTIFY controlsChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY controlsChanged)
    Q_PROPERTY(double timeScale READ timeScale NOTIFY controlsChanged)
    Q_PROPERTY(bool clockRunning READ clockRunning NOTIFY controlsChanged)

public:
    explicit Backend(QObject *parent = nullptr);

    int floors() const { return Elevator::Floors; }
    double floorHeight() const { return Elevator::FloorHeight; }
    double slowdownDistance() const { return Elevator::SlowdownDistance; }
    double levelingZone() const { return Elevator::LevelingZone; }
    double contractSpeed() const { return Elevator::ContractSpeed; }

    double time() const { return m_elevator.time(); }
    double position() const { return m_elevator.position(); }
    double speed() const { return m_elevator.speed(); }
    double generatorVoltage() const { return m_elevator.generatorVoltage(); }
    double mgSpeed() const { return m_elevator.mgSpeed(); }
    double door() const { return m_elevator.door(); }
    double advancerCarriage() const { return m_elevator.advancerCarriage(); }
    int advancerFloor() const { return m_elevator.advancerFloor(); }
    int indicatorFloor() const;
    int lantern() const { return m_elevator.lantern(); }

    QVariantList relays() const { return m_relays; }
    QVariantList carCallRelays() const { return m_carCallRelays; }
    QVariantList hallUpRelays() const { return m_hallUpRelays; }
    QVariantList hallDownRelays() const { return m_hallDownRelays; }
    QVariantList relayPicked() const { return m_picked; }
    QVariantList relayCoil() const { return m_coil; }
    QVariantList log() const { return m_log; }
    bool stopSwitch() const { return m_elevator.stopSwitch(); }
    bool paused() const { return m_paused; }
    double timeScale() const { return m_timeScale; }
    bool clockRunning() const { return m_timer.isActive(); }

    Q_INVOKABLE void carCall(int floor);
    Q_INVOKABLE void hallCall(int floor, int direction);
    Q_INVOKABLE void doorOpen();
    Q_INVOKABLE void doorClose();
    Q_INVOKABLE void toggleStopSwitch();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void slower();
    Q_INVOKABLE void faster();
    Q_INVOKABLE void reset();
    // A few hall and car calls at random, like a building at a busy hour.
    Q_INVOKABLE void traffic();

    // Runs the machine for this many simulated seconds at once, for tests.
    void advance(double seconds);
    const Elevator &elevator() const { return m_elevator; }

signals:
    void frame();
    void relaysChanged();
    void logChanged();
    void controlsChanged();

private:
    void tick();
    void wake();
    void publish();

    Elevator m_elevator;
    QTimer m_timer;
    QElapsedTimer m_clock;
    QVariantList m_relays;
    QVariantList m_carCallRelays;
    QVariantList m_hallUpRelays;
    QVariantList m_hallDownRelays;
    QVariantList m_picked;
    QVariantList m_coil;
    QVariantList m_log;
    bool m_paused = false;
    double m_timeScale = 1.0;
};
