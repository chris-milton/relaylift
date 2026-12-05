#pragma once

#include <algorithm>
#include <array>
#include <memory>
#include <random>
#include <string>
#include <vector>

// Relay-logic, selective-collective passenger elevators of the 1940s to 1960s.
//
// A Group is the hoistway: its landings, the hall call relays they share, the
// supervisory relays that dispatch a second car, and one or two Elevators.
// Each Elevator is one car and its controller, built from a Profile: the drive
// (a Ward-Leonard motor-generator set with stepped field control, one with a
// regulated pattern, or a two-speed AC motor), and the floor selector (Otis's
// tape-driven selector with its advancer, Westinghouse's self-synchronous
// selector with a lost-motion advance carriage and stop pawls, or plain
// hoistway cams and floor relays).
//
// Every coil is a boolean rung computed from relay contacts and the switches
// in the hoistway, and a relay follows its coil only after its pickup or
// dropout time, so the controller sequences itself the way the real one did.
// The car hangs on ropes that stretch with the load and the length of rope
// paid out, and more so as they wear; the load changes how fast the motor
// runs and how hard the brake stops it.

constexpr int MaxFloors = 10;
constexpr double Gravity = 9.81;
constexpr double PassengerMass = 75.0;

enum class DriveKind { WardLeonard, Pattern, AcTwoSpeed };
enum class SelectorKind { TapeAdvancer, SelsynPawl, HoistwayCams };

struct Profile {
    std::string id;
    DriveKind drive;
    SelectorKind selector;
    int floors;
    double floorHeight;
    double contractSpeed;    // m/s
    double slowdownDistance; // m, as set on the selector or the cams
    double levelingZone;     // m, the length of the leveling vanes; 0 without
    double stopLead;         // m, how far short of the sill the stop is made
    double capacity;         // kg
    double carMass;          // kg
    double overbalance;      // the counterweight is the car plus this of capacity
    double droop;            // speed lost per unit of unbalance, of contract speed
    double brake;            // m/s², the brake's retardation with a balanced load
    bool relevel;
};

const std::vector<Profile> &profiles();

enum RelayGroup { Safety, Drive, Selector, Doors, Calls, Supervisory };

struct Relay {
    std::string name;
    RelayGroup group;
    double pickup;
    double dropout;
    int floor = -1;
    bool coil = false;
    bool picked = false;
    double timer = 0;
};

struct RelayEvent {
    double time;
    int bank; // 0 for the group, 1 + n for car n
    int relay;
    bool picked;
};

// A panel of relays, timed together.
class RelayBank {
public:
    int add(const std::string &name, RelayGroup group, double pickup, double dropout, int floor = -1);
    void clear() { m_relays.clear(); }
    void settle();
    void update(double dt, double time, int bank, std::vector<RelayEvent> &events);
    bool picked(int relay) const { return relay >= 0 && m_relays[relay].picked; }
    void coil(int relay, bool energised) {
        if (relay >= 0)
            m_relays[relay].coil = energised;
    }
    bool coilOn(int relay) const { return relay >= 0 && m_relays[relay].coil; }
    bool moving() const;
    const std::vector<Relay> &relays() const { return m_relays; }
    std::vector<Relay> &relays() { return m_relays; }

private:
    std::vector<Relay> m_relays;
};

class Group;

class Elevator {
public:
    enum Role {
        SAF, GS, DL, OL, LW, MG, GR,
        UP, DP, U, D, BK, A1, A2, A3, FW, SW,
        AM, ST, SD, UPL, DPL, LU, LD, RL,
        DO, DT, DC,
        RoleCount
    };

    Elevator(const Profile &profile, Group &group, int index);

    const Profile &profile() const { return m_profile; }
    const RelayBank &bank() const { return m_bank; }
    int role(Role r) const { return m_role[r]; }
    bool picked(Role r) const { return m_bank.picked(m_role[r]); }
    bool has(Role r) const { return m_role[r] >= 0; }
    int carCallRelay(int floor) const { return m_carCall[floor]; }
    int floorRelay(int floor) const { return m_floorRelay[floor]; }
    bool carCall(int floor) const { return m_bank.picked(m_carCall[floor]); }

    void registerCarCall(int floor);
    void pressDoorOpen();
    void pressDoorClose();
    void setStopSwitch(bool run) { m_stopSwitch = run; }
    void setExtraLoad(double kg) { m_extraLoad = std::max(0.0, kg); }
    void setRopeWear(double wear) { m_ropeWear = std::clamp(wear, 0.0, 1.0); }

    double position() const { return m_sheave - m_stretch; }
    double speed() const { return m_speed; } // of the ropes at the sheave
    double carSpeed() const { return m_speed - m_stretchRate; }
    double generatorField() const { return m_field; }
    double generatorVoltage() const { return m_field * m_mgSpeed; }
    double mgSpeed() const { return m_mgSpeed; }
    double door() const { return m_door; }
    double carriage() const { return m_carriage; } // metres, the advance carriage
    int advancerFloor() const { return m_advancer; }
    bool pawlEngaged() const { return m_engaged; }
    int lantern() const { return m_lantern; }
    bool stopSwitch() const { return m_stopSwitch; }
    double extraLoad() const { return m_extraLoad; }
    double ropeWear() const { return m_ropeWear; }
    int passengers() const { return int(m_riders.size()); }
    double load() const { return m_extraLoad + passengers() * PassengerMass; }
    // Positive when the car side is the heavier, in capacities.
    double unbalance() const { return load() / m_profile.capacity - m_profile.overbalance; }
    double stretch() const { return m_stretch; }
    bool homeCall() const { return m_homeCall; }
    int direction() const { return picked(U) ? 1 : picked(D) ? -1 : 0; }
    bool normalRun() const { return direction() != 0 && !m_relevelRun; }
    bool idle() const;
    int nearestFloor() const;
    bool anyCarCall() const;
    bool quiescent() const;

    // Driven by the Group.
    void step(double dt, double time, std::vector<RelayEvent> &events);
    void setHomeCall(bool on) { m_homeCall = on; }

private:
    void physics(double dt);
    void answerAtFloor();
    void evaluateCoils(double dt);
    void passengersAtFloor(double dt);
    bool callAt(int floor, bool forIdle) const;
    bool callsBeyond(double position, int direction, bool forIdle) const;
    bool stopNeeded(int floor, int direction) const;
    bool passedSlowdown(int floor, int direction) const;
    double staticStretch(double carPosition, double acceleration) const;
    double topPosition() const { return (m_profile.floors - 1) * m_profile.floorHeight; }

    Profile m_profile;
    Group &m_group;
    int m_index;
    RelayBank m_bank;
    std::array<int, RoleCount> m_role{};
    std::array<int, MaxFloors> m_carCall{};
    std::array<int, MaxFloors> m_floorRelay{};
    std::vector<bool> m_latched;

    double m_sheave = 0;
    double m_speed = 0;
    double m_accel = 0;
    double m_stretch = 0;
    double m_stretchRate = 0;
    double m_field = 0;
    double m_pattern = 0;
    double m_mgSpeed = 0;
    double m_door = 0;
    double m_carriage = 0;
    int m_advancer = 0;
    bool m_engaged = false;
    int m_lantern = 0;
    double m_idle = 0;
    double m_dwell = 3.0;
    bool m_stopSwitch = true;
    bool m_openRequest = false;
    bool m_closeRequest = false;
    bool m_landing = false;
    bool m_overtravel = false;
    bool m_relevelRun = false;
    bool m_homeCall = false;
    double m_extraLoad = 0;
    double m_ropeWear = 0;
    // Riders, by the floor each is going to.
    std::vector<int> m_riders;
    // Who steps in or out at this stop, one at a time.
    int m_alighting = 0;
    int m_boarding = 0;
    int m_boardDirection = 0;
    double m_boardingClock = 0;
    double m_overloadClock = 0;
    bool m_doorsWereOpen = false;
    bool m_wasRunning = false;
};

class Group {
public:
    Group();
    void configure(int profile, int cars);
    void reset();
    void advance(double dt);

    const Profile &profile() const { return profiles()[m_profileIndex]; }
    int profileIndex() const { return m_profileIndex; }
    int carCount() const { return int(m_cars.size()); }
    Elevator &car(int n) { return *m_cars[n]; }
    const Elevator &car(int n) const { return *m_cars[n]; }
    const RelayBank &bank() const { return m_bank; }
    int hallUpRelay(int floor) const { return m_hallUp[floor]; }
    int hallDownRelay(int floor) const { return m_hallDown[floor]; }

    void registerHallCall(int floor, int direction);
    bool hallUp(int floor) const { return m_bank.picked(m_hallUp[floor]); }
    bool hallDown(int floor) const { return m_bank.picked(m_hallDown[floor]); }
    bool hallCall(int floor, int direction) const { return direction > 0 ? hallUp(floor) : hallDown(floor); }
    // Registered, or latched and about to pick up.
    bool hallPending(int floor, int direction) const;
    void cancelHallCall(int floor, int direction);
    // Whether this idle car should take this hall call into its direction
    // preference: one car answers each, and a car parked at the lobby leaves
    // them to the free car.
    bool eligible(int car, int floor, int direction) const;
    bool anyHallCall() const;
    bool parked(int car) const;

    void setPassengers(bool on) { m_passengers = on; }
    bool passengers() const { return m_passengers; }
    int waiting(int floor, int direction) const { return m_waiting[floor][direction > 0 ? 0 : 1]; }
    int takeWaiting(int floor, int direction);
    void returnWaiting(int floor, int direction);
    int randomDestination(int floor, int direction);
    int random(int below);

    double time() const { return m_time; }
    bool quiescent() const;
    std::vector<RelayEvent> takeEvents();

private:
    void supervise(double dt);
    void spawnPassengers();

    int m_profileIndex = 0;
    int m_carCount = 1;
    std::vector<std::unique_ptr<Elevator>> m_cars;
    RelayBank m_bank;
    std::array<int, MaxFloors> m_hallUp{};
    std::array<int, MaxFloors> m_hallDown{};
    std::array<int, 2> m_park{-1, -1};
    int m_hallTimer = -1;
    std::vector<bool> m_latched;
    std::vector<RelayEvent> m_events;
    std::array<std::array<int, 2>, MaxFloors> m_waiting{};
    std::array<double, 2> m_idleClock{};
    bool m_passengers = false;
    double m_time = 0;
    double m_nextArrival = 0;
    std::mt19937 m_random;
};
