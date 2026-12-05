#pragma once

#include <array>
#include <string>
#include <vector>

// A relay-logic, selective-collective passenger elevator of the 1940s to
// 1960s, modelled on the Otis and Westinghouse controllers of that era: a
// Ward-Leonard motor-generator drive, latching call relays, and a mechanical
// floor selector in the machine room whose advancer carriage runs ahead of the
// car to the next floor it could still stop at.
//
// Every coil is a boolean rung computed from relay contacts and a few switches
// in the hoistway. A relay follows its coil only after its pickup or dropout
// time, so the controller sequences itself the way the real one did: nothing
// below reads a coil, only what a relay's contacts already show.
class Elevator {
public:
    static constexpr int Floors = 8;
    static constexpr double FloorHeight = 3.66;      // 12 ft
    static constexpr double ContractSpeed = 1.78;    // 350 ft/min
    static constexpr double SlowdownDistance = 2.4; // set on the selector's floor bars
    static constexpr double LevelingZone = 0.30;     // length of the inductor vanes
    static constexpr double DeadZone = 0.006;        // the leveling inductors' band
    static constexpr double StopLead = 0.0115;       // where the stopping vane sits
    static constexpr double MgShutdownTime = 45.0;   // the MG set's idle timer

    enum RelayId {
        // Safety and power
        SAF, GS, DL, MG, GR,
        // Direction and drive
        UP, DP, U, D, BK, A1, A2, A3,
        // Selector and stopping
        AM, ST, SD, LU, LD,
        // Doors
        DO, DT, DC,
        FixedRelays
    };
    enum Group { Safety, Drive, Selector, Doors, Calls };

    struct Relay {
        std::string name;
        Group group;
        double pickup;
        double dropout;
        bool coil = false;
        bool picked = false;
        double timer = 0;
        int floor = -1;
    };
    struct Event {
        double time;
        int relay;
        bool picked;
    };

    Elevator();
    void reset();

    // Advances the machine by dt seconds, in steps of at most a millisecond.
    void advance(double dt);

    void registerCarCall(int floor);
    void registerHallCall(int floor, int direction);
    void pressDoorOpen();
    void pressDoorClose();
    void setStopSwitch(bool run);

    const std::vector<Relay> &relays() const { return m_relays; }
    bool picked(int relay) const { return m_relays[relay].picked; }
    int carCallRelay(int floor) const { return m_carCall[floor]; }
    int hallUpRelay(int floor) const { return m_hallUp[floor]; }   // -1 at the top
    int hallDownRelay(int floor) const { return m_hallDown[floor]; } // -1 at the bottom
    bool carCall(int floor) const { return isCalled(m_carCall[floor]); }
    bool hallUp(int floor) const { return isCalled(m_hallUp[floor]); }
    bool hallDown(int floor) const { return isCalled(m_hallDown[floor]); }

    double time() const { return m_time; }
    double position() const { return m_position; }
    double speed() const { return m_speed; }
    double generatorField() const { return m_field; }
    double generatorVoltage() const { return m_field * m_mgSpeed; }
    double mgSpeed() const { return m_mgSpeed; }
    bool brakeLifted() const { return picked(BK); }
    double door() const { return m_door; }
    double advancerCarriage() const { return m_carriage; }
    int advancerFloor() const { return m_advancer; }
    int lantern() const { return m_lantern; }
    bool stopSwitch() const { return m_stopSwitch; }
    bool anyCall() const;
    int nearestFloor() const;
    // Nothing moves, no relay is timing, and no call waits: the clock can stop.
    bool quiescent() const;

    // Relay changes since the last call.
    std::vector<Event> takeEvents();

private:
    void step(double dt);
    void physics(double dt);
    void answerAtFloor();
    void evaluateCoils(double dt);
    bool isCalled(int relay) const { return relay >= 0 && m_relays[relay].picked; }
    bool callAt(int floor) const;
    bool callsBeyond(double position, int direction) const;
    bool stopNeeded(int floor, int direction) const;
    bool passedSlowdown(int floor, int direction) const;
    int direction() const;

    std::vector<Relay> m_relays;
    std::array<int, Floors> m_carCall{};
    std::array<int, Floors> m_hallUp{};
    std::array<int, Floors> m_hallDown{};
    // The latch each call button sets and its release coil clears.
    std::vector<bool> m_latched;
    std::vector<Event> m_events;

    double m_time = 0;
    double m_position = 0;
    double m_speed = 0;
    double m_field = 0;
    double m_mgSpeed = 0;
    double m_door = 0;
    double m_carriage = 0;
    int m_advancer = 0;
    int m_lantern = 0;
    double m_idle = 0;
    double m_dwell = 3.0;
    bool m_stopSwitch = true;
    bool m_openRequest = false;
    bool m_closeRequest = false;
    bool m_landing = false;
    bool m_overtravel = false;
};
