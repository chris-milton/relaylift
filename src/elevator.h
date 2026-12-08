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
// selector with a lost-motion advance carriage and stop pawls, plain
// hoistway cams and floor relays, or a stepping switch on the controller,
// notched a floor at a time by vanes in the hoistway that switches on the car
// top read, with a relay for everything else).
//
// Every coil is a boolean rung computed from relay contacts and the switches
// in the hoistway, and a relay follows its coil only after its pickup or
// dropout time, so the controller sequences itself the way the real one did.
// The car hangs on ropes that stretch with the load and the length of rope
// paid out, and more so as they wear. The hoist motor has only so much
// torque, the brake only so much grip, and the fuses, the motor's overload
// relay and the overspeed governor are there for when a load asks for more:
// they trip, and stay tripped until someone resets them by hand. Brakes,
// gears, sheave grooves and relays wear, and with breakdowns on, parts fail
// now and then as they did in service, more often the more worn the machine.

class Group;

constexpr int MaxFloors = 20;
constexpr int MinFloors = 2;
constexpr double Gravity = 9.81;
constexpr double PassengerMass = 75.0;

enum class DriveKind { WardLeonard, Pattern, AcTwoSpeed };
enum class SelectorKind { TapeAdvancer, SelsynPawl, HoistwayCams, RelayLogic };

// How the car gets up to speed and slows: acceleration and deceleration in
// m/s², and jerk, how fast either builds up, in m/s³. A pattern drive is set
// to them directly; a stepped Ward-Leonard drive by its accelerating
// dashpots, its slowdown contacts and its generator field's time constant; a
// two-speed AC motor by its starting and braking reactors and its cams, with
// no say in the jerk, since its windings are thrown across the line.
struct Ride {
    double acceleration;
    double deceleration;
    double jerk;
    bool operator==(const Ride &o) const {
        return acceleration == o.acceleration && deceleration == o.deceleration && jerk == o.jerk;
    }
    bool operator!=(const Ride &o) const { return !(*this == o); }
};
constexpr double MinRate = 0.3, MaxRate = 1.5;   // m/s², either way
constexpr double MinJerk = 0.5, MaxJerk = 4.0;   // m/s³

struct Profile {
    std::string id;
    DriveKind drive;
    SelectorKind selector;
    int floors;
    double floorHeight;
    double contractSpeed;    // m/s, as the machine left the factory
    double slowdownDistance; // m, as set on the selector or the cams for it
    double levelingZone;     // m, the length of the leveling vanes; 0 without
    double stopLead;         // m, how far short of the sill the stop is made
    double capacity;         // kg
    double carMass;          // kg
    double overbalance;      // the counterweight is the car plus this of capacity
    double droop;            // speed lost per unit of unbalance, of contract speed
    double brake;            // the brake's grip, in full-load torques
    bool relevel;
    double minSpeed; // m/s, the range the controller can be adjusted over
    double maxSpeed;
    double torque;   // the most the drive gives, in rated torques
    Ride ride;       // as the adjuster left it
};

const std::vector<Profile> &profiles();

// Floors: the all-relay controller's relays kept for each landing (its
// floor, stop and lantern relays), shown beside the hoistway rather than on
// the panel. Stepper: its stepping selector's notching magnets, and the
// terminal reset and homing relays that put it right, shown with the
// stepping switch.
enum RelayGroup { Safety, Drive, Selector, Doors, Calls, Supervisory, Dispatch, Floors, Stepper };

struct Relay {
    std::string name;
    RelayGroup group;
    double pickup;
    double dropout;
    int floor = -1;
    int car = -1;      // a dispatcher relay's car
    int direction = 0; // a hall call or dispatcher relay's direction
    // Held in (1) or wedged out (-1) by hand, whatever its coil does.
    int forced = 0;
    // Its coil burnt out: energised or not, the armature stays out (though
    // a hand can still push it in).
    bool burnt = false;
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
    bool heldIn(int relay) const { return relay >= 0 && m_relays[relay].forced > 0; }
    void force(int relay, int how) {
        if (relay >= 0 && relay < int(m_relays.size()))
            m_relays[relay].forced = how > 0 ? 1 : how < 0 ? -1 : 0;
    }
    void release() {
        for (auto &relay : m_relays)
            relay.forced = 0;
    }
    void coil(int relay, bool energised) {
        if (relay >= 0)
            m_relays[relay].coil = energised;
    }
    bool coilOn(int relay) const { return relay >= 0 && m_relays[relay].coil; }
    // Worn armatures and pitted contacts: every relay slower to pick up and
    // drop out by this factor.
    void setSluggish(double factor) { m_sluggish = factor; }
    bool moving() const;
    // Whether this relay's armature is where its coil, or a hand, puts it.
    bool settled(int relay) const;
    const std::vector<Relay> &relays() const { return m_relays; }
    std::vector<Relay> &relays() { return m_relays; }

private:
    std::vector<Relay> m_relays;
    double m_sluggish = 1;
};

class Elevator {
public:
    enum Role {
        SAF, OL, GOV, INS, GS, DL, MG, GR,
        UP, DP, U, D, BK, A1, A2, A3, FW, SW,
        AM, ST, SD, UPL, DPL, LU, LD, RL,
        DO, DT, DC,
        // The all-relay controller's own: the phase relay and the MG set's
        // wye-delta starter; the run, brake holding and high-speed relays
        // and two more accelerating contactors; the car-top notching
        // switches' relays, a relay for each slowdown step, the calls above
        // and below relays, the terminal slowdown switches and the door
        // zone; the stepping switch's up and down notching magnets, the
        // terminal reset switches' relays and the homing relay; the door
        // open limit and the door's light ray.
        PH, MGY, MGD,
        RUN, BKX, HS, A4, A5,
        UV, DV, SV4, SV3, SV2, SV1, CA, CB, UTS, DTS, DZ,
        SNU, SND, UTR, DTR, HR,
        DOL, PE,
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
    // The all-relay controller's stop and lantern relays for each landing,
    // up and down; -1 on the other machines, and where a terminal has none.
    int stopRelay(int floor, int direction) const { return direction > 0 ? m_upStop[floor] : m_downStop[floor]; }
    int lanternRelay(int floor, int direction) const { return direction > 0 ? m_upLantern[floor] : m_downLantern[floor]; }
    bool carCall(int floor) const { return m_bank.picked(m_carCall[floor]); }
    RelayBank &bank() { return m_bank; }

    void registerCarCall(int floor);
    void pressDoorOpen();
    void pressDoorClose();
    void setStopSwitch(bool run) { m_stopSwitch = run; }
    void setExtraLoad(double kg) { m_extraLoad = std::max(0.0, kg); }
    void setRopeWear(double wear) { m_ropeWear = std::clamp(wear, 0.0, 1.0); }
    // The brake's linings, worn thin and glazed: they grip less, hold less
    // standing, and the wider air gap lets the brake set late.
    void setBrakeWear(double wear) { m_brakeWear = std::clamp(wear, 0.0, 1.0); }
    // Everything else, with the years: backlash in the worm gear, worn
    // relay armatures, worn sheave grooves, and parts nearer to failing.
    void setWear(double wear);
    double brakeWear() const { return m_brakeWear; }
    double wear() const { return m_wear; }

    // Breakdowns, with them turned on in the Group: any number at once, each
    // part failing in its own time. The fuses and governor show their own;
    // these need the mechanic.
    bool doorLockFault() const { return m_lockFault; }
    // The coils burnt out, in the order they went.
    const std::vector<int> &burntRelays() const { return m_burnt; }
    bool brakeDragging() const { return m_brakeDrag; }
    // The all-relay car's stepper standing other than where the car is, by
    // this many landings (above it if positive). The controller can't tell:
    // every notching vane is alike.
    int stepperError() const { return m_stepError; }
    bool brokenDown() const { return m_lockFault || !m_burnt.empty() || m_brakeDrag || m_stepError != 0; }
    enum class Fault { DoorLock, BurntCoil, BrakeDrag, Fuse, GovernorSwitch, StepperSlip };
    // One failure, as breakdowns make them (and the tests do). A burnt coil
    // takes the relay to fail, or picks one; a slipping stepper misses its
    // next notch, or with 1 for the relay, takes it twice.
    void fail(Fault fault, int relay = -1);
    // The mechanic's visit, for everything that has failed; or for one
    // thing (a burnt coil by its relay).
    bool repair();
    bool repair(Fault fault, int relay = -1);
    // The controller readjusted for another rated speed, selector and all;
    // it takes effect the next time the car stands.
    void setRatedSpeed(double v) { m_nextSpeed = std::clamp(v, m_profile.minSpeed, m_profile.maxSpeed); }
    double ratedSpeed() const { return m_speedRated; }
    // Readjusted acceleration, deceleration and jerk, also taking effect the
    // next time the car stands.
    void setRide(Ride ride);
    const Ride &ride() const { return m_ride; }
    double slowdownDistance() const;
    double stopLead() const;
    double atFloorTolerance() const;

    // Inspection operation from the car top: automatic operation off, and
    // the car moved at inspection speed only while a button is held.
    void setInspection(bool on);
    void setInspectionRun(int direction) { m_inspectionRun = direction; }
    bool inspection() const { return m_inspection; }
    int inspectionRun() const { return m_inspectionRun; }
    double inspectionSpeed() const { return std::min(0.25, 0.5 * m_speedRated); }

    // What protects the machine, and the hand resets each needs.
    bool fusesBlown() const { return m_fusesBlown; }
    double fuseHeat() const { return m_fuseHeat; }
    double motorHeat() const { return m_motorHeat; }
    bool overloadTripped() const { return m_overloadTripped; }
    bool governorTripped() const { return m_governorTripped; }
    bool safetiesSet() const { return m_safetiesSet; }
    bool safetySwitchOpen() const { return m_safetySwitchOpen; }
    bool finalLimit() const;
    double motorCurrent() const { return m_current; }
    // The car's acceleration, smoothed over a few hundredths of a second.
    double acceleration() const { return m_accel; }
    double brakeSlip() const { return m_brakeSlip; }
    bool replaceFuses();
    bool resetOverload();
    bool resetGovernor();
    bool resetSafetySwitch();

    double position() const { return m_sheave - m_stretch; }
    double speed() const { return m_speed; } // of the ropes at the sheave
    double carSpeed() const { return m_speed - m_stretchRate; }
    double generatorField() const { return m_field; }
    double generatorVoltage() const { return m_field * m_mgSpeed; }
    double mgSpeed() const { return m_mgSpeed; }
    double door() const { return m_door; }
    double carriage() const { return m_carriage; } // metres, the advance carriage
    // The floor the selector stands at: the advancer's, the floor relays',
    // or the stepping switch's position.
    int advancerFloor() const { return m_advancer; }
    // The landing the all-relay car's notching vanes have it bound for: where
    // it stops, if a stop is taken now, whatever the stepper says.
    int approachFloor() const { return m_approach; }
    // The all-relay car's stepper, being reset at a terminal landing, or the
    // car making a run down to the bottom landing to have it reset.
    bool stepperResetting() const { return resetDue(); }
    bool homing() const { return picked(HR); }
    // The all-relay car's notching vanes: each reaches this far further from
    // its landing than the slowdown distance, where the car-top switch meets
    // it, and this far nearer, where it leaves it.
    double notchingLead() const { return std::max(0.5, 0.25 * m_speedRated); }
    double notchingTail() const { return std::max(0.15, 0.12 * m_speedRated); }
    // The floor a stop was made for, until the car is level there; -1 when none.
    int landingFloor() const { return m_landingFloor; }
    // The floor the car position indicator lights. It is wired through the
    // selector's moving carriage, so it steps from floor to floor as the
    // carriage passes each one and never skips.
    int indicatorFloor() const;
    bool pawlEngaged() const { return m_engaged; }
    int lantern() const { return m_lantern; }
    bool stopSwitch() const { return m_stopSwitch; }
    double extraLoad() const { return m_extraLoad; }
    double ropeWear() const { return m_ropeWear; }
    int passengers() const { return int(m_riders.size()); }
    // Whether another rider would squeeze in.
    // Standing at this landing and able to answer a call there: pressing the
    // hall button now would only open its doors again. The all-relay car
    // stands wherever its stepper says it does.
    bool standingInService(int floor) const;
    bool roomAboard() const { return load() + PassengerMass <= 1.1 * m_profile.capacity; }
    double load() const { return m_extraLoad + passengers() * PassengerMass; }
    // Positive when the car side is the heavier, in capacities.
    double unbalance() const { return load() / m_profile.capacity - m_profile.overbalance; }
    double stretch() const { return m_stretch; }
    bool homeCall() const { return m_homeCall; }
    int direction() const { return picked(U) ? 1 : picked(D) ? -1 : 0; }
    bool normalRun() const { return direction() != 0 && !m_relevelRun && !m_inspection; }
    // In service for the dispatcher: on automatic operation with the safety
    // string made up.
    bool inService() const;
    // Standing at a terminal landing with the stepper anywhere else: its
    // reset switch drives it home, and the car waits.
    bool resetDue() const;
    // Where the controller has the car, which is all the dispatcher has to
    // go by: on the all-relay car, wherever its stepper says.
    double reportedPosition() const;
    int reportedFloor() const;
    // The way the car is set to go: its preference, or the way it is running.
    int preference() const;
    bool idle() const;
    int nearestFloor() const;
    bool anyCarCall() const;
    bool quiescent() const;
    // The car's direction preference and its calls, for the dispatcher.
    double farthestCall(int direction) const;
    int stopsAhead(int direction) const;

    // Driven by the Group.
    void step(double dt, double time, std::vector<RelayEvent> &events);
    void setHomeCall(bool on) { m_homeCall = on; }

private:
    void physics(double dt);
    void answerAtFloor();
    void evaluateCoils(double dt);
    void protection(double dt);
    double movingMass() const;
    double gravityForce() const;
    void passengersAtFloor(double dt);
    void breakDown(double rate);
    // The chance of a breakdown as a run starts, the more worn the likelier.
    double breakdownRate() const { return 0.02 * (0.25 + 3 * m_wear); }
    void blowFuses();
    bool chance(double probability);
    bool hallCallFor(int floor, int direction) const;
    bool callAt(int floor) const;
    bool callsBeyond(double position, int direction) const;
    bool stopNeeded(int floor, int direction) const;
public:
    // Whether this car is already bound to answer this hall call: its
    // selector has caught the floor for a stop (or the car stands level
    // there), and it will leave the call's way, or has nothing to go on to.
    bool willAnswer(int floor, int direction) const;
private:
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
    std::array<int, MaxFloors> m_upStop{}, m_downStop{}, m_upLantern{}, m_downLantern{};
    std::vector<bool> m_latched;
    // The stepping switch's notching magnets, as last seen: each notches it a
    // floor as its armature pulls in.
    bool m_upMagnet = false;
    bool m_downMagnet = false;
    double m_runClock = 0; // seconds since a direction switch picked up
    // The all-relay car's notches still to make on this run, each for the
    // landing its vane (or, starting, the vane already behind the car)
    // belongs to; whether each is for a vane, rather than for the start.
    struct Notch {
        int landing;
        bool vane;
    };
    std::vector<Notch> m_notches;
    enum class LastNotch { None, Start, Vane };
    LastNotch m_lastNotch = LastNotch::None;
    int m_notchVane = -1;      // the landing of the vane last notched for
    int m_approach = 0;        // the landing a stop taken now would be made at
    bool m_notchRun = false;   // a run the stepper notches on, as last seen
    bool m_startWindow = false; // started short of the landing the stepper last notched for
    bool m_upVane = false;     // notched for the up vane the switch is on
    bool m_downVane = false;
    int m_stepError = 0;
    int m_slipNext = 0;        // the next notch missed (-1) or taken twice (1)
    bool m_homingWanted = false;
    bool m_inspectionMoved = false;
    int m_landingStep = -1;    // the stepper's floor for the stop being made
    int m_doorFloor = -1;      // the floor the doors last opened to answer, as the controller has it

    double m_sheave = 0;
    double m_speed = 0;
    double m_accel = 0;
    double m_stretch = 0;
    double m_stretchRate = 0;
    double m_field = 0;
    double m_pattern = 0;
    double m_patternRate = 0; // m/s², the pattern's own acceleration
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
    int m_seekFloor = -1;     // a correction run to a floor, after standing off one
    double m_offFloor = 0;
    int m_arrival = 0;        // the way the car came in to this stop
    int m_landingFloor = -1;  // the floor a stop was made for, until the car is level there
    double m_speedRated = 0;
    double m_nextSpeed = 0;
    Ride m_ride{};
    Ride m_nextRide{};
    double patternCurve(double gap, double *slope) const;
    double fieldTimeConstant() const;
    bool m_inspection = false;
    int m_inspectionRun = 0;
    bool m_fusesBlown = false;
    double m_fuseHeat = 0;
    double m_motorHeat = 0;
    bool m_overloadTripped = false;
    bool m_governorTripped = false;
    bool m_safetiesSet = false;
    double m_safetiesAt = 0;
    bool m_safetySwitchOpen = false;
    double m_current = 0;
    double m_brakeSlip = 0;
    double m_extraLoad = 0;
    double m_ropeWear = 0;
    double m_brakeWear = 0;
    double m_wear = 0;
    double m_brakeReleased = 10; // seconds since the brake contactor dropped
    double m_settle = 0;        // backlash still to be taken up, m
    bool m_settleArmed = false; // the last run was a normal one, under power
    bool m_lockFault = false;
    double m_lockWait = 0;      // doors shut, wanting to run, lock not made
    double m_outOfZone = 0;     // a door open request, the car crept out of reach
    std::vector<int> m_burnt;
    bool m_brakeDrag = false;
    bool m_wasNormalRun = false;
    // Riders, by the floor each is going to.
    std::vector<int> m_riders;
    // Who steps in or out at this stop, one at a time.
    int m_alighting = 0;
    int m_boarding = 0;
    int m_boardDirection = 0;
    double m_boardingClock = 0;
    bool m_doorsWereOpen = false;
    bool m_wasRunning = false;
    bool m_slowing = false;
};

class Group {
public:
    Group();
    void configure(int profile, int cars);
    void reset();
    void advance(double dt);

    // The machine as built, with the number of floors it is installed for.
    const Profile &profile() const { return m_profile; }
    void setFloors(int floors);
    int profileIndex() const { return m_profileIndex; }
    int carCount() const { return int(m_cars.size()); }
    Elevator &car(int n) { return *m_cars[n]; }
    const Elevator &car(int n) const { return *m_cars[n]; }
    const RelayBank &bank() const { return m_bank; }
    RelayBank &bank() { return m_bank; }
    void setRatedSpeed(double v);
    double ratedSpeed() const { return m_speed; }
    void setRide(Ride ride);
    const Ride &ride() const { return m_ride; }
    int hallUpRelay(int floor) const { return m_hallUp[floor]; }
    int hallDownRelay(int floor) const { return m_hallDown[floor]; }

    void registerHallCall(int floor, int direction);
    bool hallUp(int floor) const { return m_bank.picked(m_hallUp[floor]); }
    bool hallDown(int floor) const { return m_bank.picked(m_hallDown[floor]); }
    bool hallCall(int floor, int direction) const { return direction > 0 ? hallUp(floor) : hallDown(floor); }
    // Registered, or latched and about to pick up.
    bool hallPending(int floor, int direction) const;
    void cancelHallCall(int floor, int direction);
    // Whether the dispatcher has given this hall call to this car, by its
    // assignment relay; a lone car takes every call.
    bool assigned(int car, int floor, int direction) const;
    // Whether a car other than this one is already bound to answer this
    // call; with coming, only a car still on its way to it.
    bool answeredByOther(int car, int floor, int direction, bool coming = false) const;
    int assignRelay(int car, int floor, int direction) const;
    int serviceRelay(int car) const { return car < 2 ? m_service[car] : -1; }
    int parkRelay(int car) const { return car < 2 ? m_park[car] : -1; }
    int hallTimerRelay() const { return m_hallTimer; }
    bool anyHallCall() const;
    bool parked(int car) const;

    void setPassengers(bool on) { m_passengers = on; }
    // Parts failing in service now and then.
    void setBreakdowns(bool on) { m_breakdowns = on; }
    bool breakdowns() const { return m_breakdowns; }
    bool passengers() const { return m_passengers; }
    int waiting(int floor, int direction) const { return m_waiting[floor][direction > 0 ? 0 : 1]; }
    int takeWaiting(int floor, int direction);
    void returnWaiting(int floor, int direction);
    // Those waiting here saw their call answered by a car that isn't there;
    // they press again once it has gone.
    void deferWaiting(int floor, int direction);
    // Those turned away press the hall button again once no car in service
    // stands at their floor.
    void pressDeferred();
    int randomDestination(int floor, int direction);
    int random(int below);

    double time() const { return m_time; }
    bool quiescent() const;
    std::vector<RelayEvent> takeEvents();

private:
    void supervise(double dt);
    void dispatch();
    double cost(int car, int floor, int direction) const;
    void spawnPassengers();

    int m_profileIndex = -1;
    Profile m_profile{};
    int m_carCount = 1;
    std::vector<std::unique_ptr<Elevator>> m_cars;
    RelayBank m_bank;
    std::array<int, MaxFloors> m_hallUp{};
    std::array<int, MaxFloors> m_hallDown{};
    std::array<int, 2> m_park{-1, -1};
    std::array<int, 2> m_service{-1, -1};
    // The assignment relays, by car, floor and direction (0 up, 1 down), and
    // the car each hall call is given to.
    std::array<std::array<std::array<int, 2>, MaxFloors>, 2> m_assign{};
    std::array<std::array<int, 2>, MaxFloors> m_given{};
    bool m_timedOut = false;
    double m_speed = 0;
    Ride m_ride{};
    int m_hallTimer = -1;
    std::vector<bool> m_latched;
    std::vector<RelayEvent> m_events;
    std::array<std::array<int, 2>, MaxFloors> m_waiting{};
    // People a full car turned away, waiting without having pressed again.
    std::array<std::array<bool, 2>, MaxFloors> m_unpressed{};
    std::array<double, 2> m_idleClock{};
    bool m_passengers = false;
    bool m_breakdowns = false;
    double m_time = 0;
    double m_nextArrival = 0;
    std::mt19937 m_random;
};
