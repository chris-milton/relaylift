#pragma once

#include <array>
#include <deque>
#include <random>
#include <string>

#include "elevator.h"

// The terminal version's controls: what the window's Backend does for its
// buttons and keys, without Qt. It owns the Group, keeps the load and wear
// the window keeps for each car, logs every relay as it picks up and drops
// out, and knows when the clock has anything to run.
class Machine {
public:
    // One relay's move: car is -1 for the group's own panel (the hall calls
    // and the dispatcher).
    struct LogEntry {
        double time;
        int car;
        std::string relay;
        bool picked;
    };
    static constexpr std::size_t LogLength = 200;

    Machine();

    const Group &group() const { return m_group; }
    Group &group() { return m_group; }
    int carCount() const { return m_group.carCount(); }
    int floors() const { return m_group.profile().floors; }
    int selected() const { return m_selected; }
    const Elevator &car() const { return m_group.car(m_selected); }
    Elevator &car() { return m_group.car(m_selected); }
    // A panel of relays: bank 0 is the group's, 1 + n car n's.
    const RelayBank &bank(int bank) const { return bank == 0 ? m_group.bank() : m_group.car(bank - 1).bank(); }
    int bankCount() const { return 1 + m_group.carCount(); }
    const std::deque<LogEntry> &log() const { return m_log; }

    // The clock: running while anything moves and not paused.
    bool running() const { return m_running; }
    bool paused() const { return m_paused; }
    double timeScale() const { return m_timeScale; }
    // One frame of real time, this many seconds after the last: runs the
    // machine on by as much (at the time scale), while it runs.
    void tick(double seconds);
    // Simulated seconds at once, running or not: for --seconds and the tests.
    void advance(double seconds);
    void togglePause();
    void slower();
    void faster();

    // The buttons and switches, on the selected car.
    void carCall(int floor);
    void hallCall(int floor, int direction);
    void doorOpen();
    void doorClose();
    void toggleStopSwitch();
    void toggleInspection();
    // The car-top UP (1) or DOWN (-1) button held, or neither (0).
    void inspectionRun(int direction);
    // A few hall and car calls at random, like a building at a busy hour.
    void traffic();
    void togglePassengers();

    // The machine as installed. Each of these starts its relays again.
    void reset();
    void setProfile(int index);
    void nextProfile();
    void setFloors(int floors);
    void setCarCount(int cars);
    void selectCar(int car);

    // Load and wear, for the selected car.
    double extraLoad() const { return m_extraLoad[m_selected]; }
    double ropeWear() const { return m_ropeWear[m_selected]; }
    double brakeWear() const { return m_brakeWear[m_selected]; }
    double wear() const { return m_wear[m_selected]; }
    void setExtraLoad(double kg);
    void setRopeWear(double wear);
    void setBrakeWear(double wear);
    void setWear(double wear);
    void toggleBreakdowns();
    // The mechanic, for whatever has failed on the selected car.
    void repair();

    // The adjuster's settings, taking effect the next time the car stands.
    void setRatedSpeed(double metersPerSecond);
    void setAcceleration(double rate);
    void setDeceleration(double rate);
    void setJerk(double jerk);

    // The machine room's hand resets, on the selected car.
    void replaceFuses();
    void resetOverload();
    void resetGovernor();
    void resetSafetySwitch();

    // A hand on a relay's armature: hold it in (1), wedge it out (-1), or
    // let it go (0).
    void forceRelay(int bank, int relay, int how);
    void releaseRelays();
    bool anyForced() const;

private:
    void wake();
    void rebuild();
    // The relays' moves since the last look, into the log.
    void collect();

    Group m_group;
    int m_selected = 0;
    std::array<double, 2> m_extraLoad{}, m_ropeWear{}, m_brakeWear{}, m_wear{};
    double m_timeScale = 1.0;
    bool m_paused = false;
    bool m_running = false;
    std::deque<LogEntry> m_log;
    std::mt19937 m_random{std::random_device{}()};
};
