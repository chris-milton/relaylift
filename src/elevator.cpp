#include "elevator.h"

#include <cmath>

namespace {

constexpr double DeadZone = 0.006;          // the leveling inductors' band
constexpr double RelevelThreshold = 0.010;  // how far off the sill before releveling
constexpr double PatternFloor = 0.234;      // m, where the slowdown pattern meets leveling
constexpr double RopeCompliance = 2.6e-8;   // m of stretch per newton per metre of rope
constexpr double MachineInertia = 800.0;    // kg, the sheave, motor armature and drum, at the ropes
constexpr double FinalLimit = 0.15;         // m past a terminal landing
constexpr double Buffer = 0.30;             // m past a terminal landing, where the car lands on the buffer
constexpr double BrakeHold = 2.0;          // standing, the bedded-in shoes hold this many times what they stop
// The governor trips at 125 % of rated speed, but never below 175 ft/min, as
// the elevator codes have it for slow cars; its switch opens a little before.
constexpr double GovernorJaws = 1.25;
constexpr double GovernorMinimum = 0.89; // m/s
double governorTrip(double rated) { return std::max(GovernorJaws * rated, GovernorMinimum); }
double governorSwitch(double rated) { return std::max(1.15 * rated, 0.92 * GovernorMinimum); }

double sign(double v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

} // namespace

// The machines. Speeds and distances are those of their era: Otis's
// tape-driven selector with a stepped Ward-Leonard drive at 350 ft/min;
// Westinghouse's self-synchronous selector of the early 1960s (Savage, US
// patent 3,160,232) on a regulated generator at 500 ft/min; and the plain
// two-speed AC car of a small building at 150 ft/min, slowed and stopped by
// cams in the hoistway, with no leveling but what the slow winding gives; and
// an all-relay controller at 400 ft/min, after the stepping selectors of the
// late 1960s (as in Senn, US patent 3,592,296): a stepping switch on the
// controller, notched a floor at a time by vanes in the hoistway that are all
// alike, and reset at the terminal landings, on a stepped Ward-Leonard drive
// like the Otis's.
// Each can be adjusted for another rated speed over the range its drive
// allows; the selector's slowdown distances go with it.
const std::vector<Profile> &profiles() {
    static const std::vector<Profile> list = {
        {"otis", DriveKind::WardLeonard, SelectorKind::TapeAdvancer, 8, 3.66, 1.78, 2.40, 0.30, 0.0115, 1360,
         1600, 0.45, 0.03, 2.0, true, 0.51, 2.54, 3.6, {0.6, 1.0, 3.7}},
        {"westinghouse", DriveKind::Pattern, SelectorKind::SelsynPawl, 10, 3.66, 2.54, 3.60, 0.30, 0.0170, 1590,
         1900, 0.45, 0.01, 2.0, true, 1.02, 3.56, 3.6, {1.0, 1.0, 1.5}},
        {"ac", DriveKind::AcTwoSpeed, SelectorKind::HoistwayCams, 6, 3.05, 0.76, 0.90, 0.0, 0.040, 1135, 1300,
         0.40, 0.06, 1.9, false, 0.25, 1.02, 2.8, {0.8, 0.8, 1.5}},
        {"relay", DriveKind::WardLeonard, SelectorKind::RelayLogic, 12, 3.66, 2.03, 2.40, 0.30, 0.0115, 1360,
         1600, 0.45, 0.03, 2.0, true, 0.51, 2.54, 3.6, {0.6, 1.0, 3.7}},
    };
    return list;
}

// RelayBank

int RelayBank::add(const std::string &name, RelayGroup group, double pickup, double dropout, int floor) {
    Relay relay{name, group, pickup, dropout};
    relay.floor = floor;
    m_relays.push_back(relay);
    return int(m_relays.size()) - 1;
}

void RelayBank::settle() {
    for (auto &relay : m_relays) {
        relay.picked = relay.coil;
        relay.timer = 0;
    }
}

bool RelayBank::moving() const {
    for (std::size_t i = 0; i < m_relays.size(); ++i)
        if (!settled(int(i)))
            return true;
    return false;
}

bool RelayBank::settled(int relay) const {
    if (relay < 0)
        return true;
    const Relay &r = m_relays[relay];
    return (r.forced ? r.forced > 0 : r.coil && !r.burnt) == r.picked;
}

void RelayBank::update(double dt, double time, int bank, std::vector<RelayEvent> &events) {
    for (std::size_t i = 0; i < m_relays.size(); ++i) {
        Relay &relay = m_relays[i];
        // A hand on the armature moves it at once and holds it there.
        if (relay.forced) {
            relay.timer = 0;
            if (relay.picked != (relay.forced > 0)) {
                relay.picked = relay.forced > 0;
                events.push_back({time, bank, int(i), relay.picked});
            }
            continue;
        }
        const bool energised = relay.coil && !relay.burnt;
        if (energised == relay.picked) {
            relay.timer = 0;
            continue;
        }
        relay.timer += dt;
        if (relay.timer >= (energised ? relay.pickup : relay.dropout) * m_sluggish) {
            relay.picked = energised;
            relay.timer = 0;
            events.push_back({time, bank, int(i), relay.picked});
        }
    }
}

// Elevator

Elevator::Elevator(const Profile &profile, Group &group, int index)
    : m_profile(profile), m_group(group), m_index(index) {
    m_role.fill(-1);
    m_carCall.fill(-1);
    m_floorRelay.fill(-1);
    m_upStop.fill(-1);
    m_downStop.fill(-1);
    m_upLantern.fill(-1);
    m_downLantern.fill(-1);
    const Profile &p = m_profile;
    const bool relays = p.selector == SelectorKind::RelayLogic;
    m_speedRated = m_nextSpeed = p.contractSpeed;
    m_ride = m_nextRide = p.ride;

    // Pickup and dropout times are those of the parts: a light relay closes in
    // a few tens of milliseconds, a heavy contactor slower, and the dashpot
    // timers much slower.
    auto add = [this](Role role, const char *name, RelayGroup group, double pickup, double dropout) {
        m_role[role] = m_bank.add(name, group, pickup, dropout);
    };
    // The phase relay proves the three-phase line is there, and the right
    // way round, before anything else may run.
    if (relays)
        add(PH, "PH", Safety, 0.05, 0.02);
    add(SAF, "SAF", Safety, 0.03, 0.02);
    add(OL, "OL", Safety, 0.05, 0.02);
    add(GOV, "GOV", Safety, 0.03, 0.02);
    add(INS, "INS", Safety, 0.05, 0.05);
    add(GS, "GS", Safety, 0.03, 0.02);
    add(DL, "DL", Safety, 0.25, 0.02);
    if (p.drive != DriveKind::AcTwoSpeed) {
        add(MG, "MG", Safety, 0.12, 0.10);
        // The all-relay controller starts its MG set wye-delta: started on
        // the wye contactor, and after a timed transfer, run on delta.
        if (relays) {
            add(MGY, "MGY", Safety, 0.08, 0.05);
            add(MGD, "MGD", Safety, 2.00, 0.05);
        }
        add(GR, "GR", Safety, 0.05, 0.05);
    }
    add(UP, "UP", Drive, 0.04, 0.04);
    add(DP, "DP", Drive, 0.04, 0.04);
    add(U, "U", Drive, 0.08, 0.05);
    add(D, "D", Drive, 0.08, 0.05);
    if (relays)
        add(RUN, "RUN", Drive, 0.03, 0.03);
    add(BK, "BK", Drive, 0.18, 0.06);
    if (relays) {
        // The brake coil lifts on full voltage; once it has, the holding
        // relay cuts it to a holding voltage so it runs cool.
        add(BKX, "BKX", Drive, 0.50, 0.03);
        add(HS, "HS", Drive, 0.04, 0.04);
    }
    if (p.drive == DriveKind::WardLeonard) {
        add(A1, "1A", Drive, 0.60, 0.07);
        add(A2, "2A", Drive, 0.70, 0.07);
        add(A3, "3A", Drive, 0.80, 0.07);
        if (relays) {
            add(A4, "4A", Drive, 0.80, 0.07);
            add(A5, "5A", Drive, 0.80, 0.07);
        }
    }
    if (p.drive == DriveKind::AcTwoSpeed) {
        add(FW, "F", Drive, 0.06, 0.02);
        add(SW, "S", Drive, 0.03, 0.04);
    }
    switch (p.selector) {
    case SelectorKind::TapeAdvancer:
        add(AM, "AM", Selector, 0.03, 0.03);
        add(ST, "ST", Selector, 0.04, 0.05);
        add(SD, "SD", Selector, 0.04, 0.05);
        break;
    case SelectorKind::SelsynPawl:
        add(AM, "AM", Selector, 0.03, 0.03);
        add(UPL, "UPL", Selector, 0.04, 0.05);
        add(DPL, "DPL", Selector, 0.04, 0.05);
        break;
    case SelectorKind::HoistwayCams:
        add(SD, "SD", Selector, 0.04, 0.05);
        break;
    case SelectorKind::RelayLogic:
        add(UV, "UV", Selector, 0.02, 0.02);
        add(DV, "DV", Selector, 0.02, 0.02);
        add(ST, "ST", Selector, 0.04, 0.05);
        add(SD, "SD", Selector, 0.04, 0.05);
        add(SV4, "SV4", Selector, 0.03, 0.03);
        add(SV3, "SV3", Selector, 0.03, 0.03);
        add(SV2, "SV2", Selector, 0.03, 0.03);
        add(SV1, "SV1", Selector, 0.03, 0.03);
        add(CA, "CA", Selector, 0.03, 0.04);
        add(CB, "CB", Selector, 0.03, 0.04);
        add(UTS, "UTS", Selector, 0.03, 0.02);
        add(DTS, "DTS", Selector, 0.03, 0.02);
        add(DZ, "DZ", Selector, 0.03, 0.02);
        // The stepping switch's two notching magnets, each notching it a
        // floor as its armature pulls in; the relays of the reset switches
        // at the top and bottom landings, which drive it home there; and
        // the homing relay, which sends the car to the bottom landing to
        // have it reset.
        add(SNU, "SNU", Stepper, 0.03, 0.03);
        add(SND, "SND", Stepper, 0.03, 0.03);
        add(UTR, "UTR", Stepper, 0.03, 0.02);
        add(DTR, "DTR", Stepper, 0.03, 0.02);
        add(HR, "HR", Stepper, 0.05, 0.05);
        break;
    }
    if (p.levelingZone > 0) {
        add(LU, "LU", Selector, 0.03, 0.02);
        add(LD, "LD", Selector, 0.03, 0.02);
    }
    // The releveling relay waits for the ropes to settle before it acts, or
    // the car would hunt up and down as people step on and off.
    if (p.relevel)
        add(RL, "RL", Selector, 0.60, 0.05);
    add(DO, "DO", Doors, 0.06, 0.04);
    add(DT, "DT", Doors, 3.00, 0.03);
    add(DC, "DC", Doors, 0.06, 0.04);
    if (relays) {
        add(DOL, "DOL", Doors, 0.03, 0.03);
        // The light ray across the doorway holds the doors while anyone is
        // crossing it, and a moment after.
        add(PE, "PE", Doors, 0.02, 0.30);
    }
    for (int f = 0; f < p.floors; ++f)
        m_carCall[f] = m_bank.add(std::to_string(f + 1) + "C", Calls, 0.025, 0.035, f);
    if (p.selector == SelectorKind::HoistwayCams)
        for (int f = 0; f < p.floors; ++f)
            m_floorRelay[f] = m_bank.add(std::to_string(f + 1) + "FL", Selector, 0.03, 0.03, f);
    if (relays) {
        // For every landing: its floor relay, its up and down stop relays,
        // and the relays that light its hall lanterns for this car.
        for (int f = 0; f < p.floors; ++f) {
            const std::string n = std::to_string(f + 1);
            m_floorRelay[f] = m_bank.add(n + "FL", Floors, 0.03, 0.03, f);
            if (f < p.floors - 1)
                m_upStop[f] = m_bank.add(n + "US", Floors, 0.03, 0.04, f);
            if (f > 0)
                m_downStop[f] = m_bank.add(n + "DS", Floors, 0.03, 0.04, f);
            if (f < p.floors - 1)
                m_upLantern[f] = m_bank.add(n + "UL", Floors, 0.04, 0.04, f);
            if (f > 0)
                m_downLantern[f] = m_bank.add(n + "DL", Floors, 0.04, 0.04, f);
            for (int relay : {m_upStop[f], m_upLantern[f]})
                if (relay >= 0)
                    m_bank.relays()[relay].direction = 1;
            for (int relay : {m_downStop[f], m_downLantern[f]})
                if (relay >= 0)
                    m_bank.relays()[relay].direction = -1;
        }
    }
    m_latched.assign(m_bank.relays().size(), false);

    // The car hangs at the bottom landing with its ropes stretched by its weight.
    m_stretch = staticStretch(0, 0);
    m_sheave = m_stretch;

    // The safety string and the gate are made up at rest: settle them so the
    // log starts quiet rather than with their pickup.
    for (int i = 0; i < 3; ++i) {
        evaluateCoils(0);
        m_bank.settle();
    }
}

// The selector's floor bars (or the hoistway cams) are set for the rated
// speed: a stepped Ward-Leonard drive slows over a distance in proportion to
// its speed; a pattern drive at a steady deceleration, so over the square of
// it; and a two-speed car crawls in on its slow winding from a distance in
// proportion to its speed.
// A gentler deceleration needs the slowdown begun further out.
double Elevator::slowdownDistance() const {
    const Profile &p = m_profile;
    const double v = m_speedRated;
    const double gentler = p.ride.deceleration / m_ride.deceleration;
    switch (p.drive) {
    case DriveKind::WardLeonard: {
        // The field comes down in steps, each rounded by its time constant,
        // and the motor follows it a moment later: the car covers the
        // distance those lags take at full speed, then brakes at about the
        // deceleration set. The last step, to the crawl, comes halfway
        // through, so that half must hold the lags' distance too: a soft
        // field needs a long slowdown.
        const double lag = v * (fieldTimeConstant() + 0.25);
        return std::max({2.2 * lag, lag + 0.42 * v * v / m_ride.deceleration, p.levelingZone + 0.3});
    }
    case DriveKind::Pattern: {
        // Where the slowdown curve reaches full speed, plus what the pattern
        // anticipates: the lag of the field and motor, and the time the
        // deceleration takes to build up at the set jerk.
        const double d = m_ride.deceleration;
        const double floorSpeed = std::min(v, 0.10 * p.contractSpeed);
        const double round = d * d / (2 * m_ride.jerk);
        const double g0 = PatternFloor + floorSpeed * d / m_ride.jerk + d * d * d / (6 * m_ride.jerk * m_ride.jerk);
        double g;
        if (v <= floorSpeed)
            g = PatternFloor;
        else if (v <= floorSpeed + round)
            g = PatternFloor + (v - floorSpeed) / round * (g0 - PatternFloor);
        else
            g = g0 + (v * v - (floorSpeed + round) * (floorSpeed + round)) / (2 * d);
        return g + 0.3 * v + v * d / (2 * m_ride.jerk);
    }
    case DriveKind::AcTwoSpeed:
        return std::max(0.25, p.slowdownDistance * v / p.contractSpeed * gentler);
    }
    return p.slowdownDistance;
}

// The speed the pattern allows at a gap from the stop, and how fast that
// allowance changes with the gap. At a steady deceleration the curve is a
// square root; at its foot it rounds into the leveling speed over the time
// the jerk takes to bring the deceleration back off.
double Elevator::patternCurve(double gap, double *slope) const {
    const Profile &p = m_profile;
    const double d = m_ride.deceleration;
    const double j = m_ride.jerk;
    const double floorSpeed = std::min(m_speedRated, 0.10 * p.contractSpeed);
    const double round = d * d / (2 * j);
    const double g0 = PatternFloor + floorSpeed * d / j + d * d * d / (6 * j * j);
    if (gap <= PatternFloor) {
        *slope = 0;
        return floorSpeed;
    }
    if (gap < g0) {
        *slope = round / (g0 - PatternFloor);
        return floorSpeed + round * (gap - PatternFloor) / (g0 - PatternFloor);
    }
    const double c = std::sqrt((floorSpeed + round) * (floorSpeed + round) + 2 * d * (gap - g0));
    *slope = d / c;
    return c;
}

// The generator field's time constant, set by its discharge resistor: it
// rounds every step of the field, so it sets the stepped drive's jerk.
double Elevator::fieldTimeConstant() const { return 1.31 / m_ride.jerk; }

void Elevator::setRide(Ride ride) {
    m_nextRide = {std::clamp(ride.acceleration, MinRate, MaxRate), std::clamp(ride.deceleration, MinRate, MaxRate),
                  std::clamp(ride.jerk, MinJerk, MaxJerk)};
}

// How far short of the sill the stop is made. Leveling runs at the same few
// feet a minute whatever the rated speed; a two-speed car stops from a quarter
// of its rated speed, so the faster it is set, the earlier the brake must set.
// How near the sill counts as at the floor. A car that levels is brought
// within a couple of centimetres; a two-speed car stops within a few.
double Elevator::atFloorTolerance() const { return m_profile.levelingZone > 0 ? 0.02 : 0.08; }

double Elevator::stopLead() const {
    const Profile &p = m_profile;
    if (p.drive != DriveKind::AcTwoSpeed)
        return p.stopLead;
    auto travel = [](double slow) { return slow * 0.1 + slow * slow / 3.2; };
    return p.stopLead * travel(m_speedRated / 4) / travel(p.contractSpeed / 4);
}

void Elevator::registerCarCall(int floor) {
    // On inspection the car buttons are cut out.
    if (floor >= 0 && floor < m_profile.floors && !m_inspection && !m_fusesBlown)
        m_latched[m_carCall[floor]] = true;
}

void Elevator::pressDoorOpen() {
    // The open button only works with the car standing at a landing.
    const double tolerance = atFloorTolerance();
    if (!normalRun() && !picked(INS) && std::abs(m_speed) < 0.1
        && std::abs(position() - nearestFloor() * m_profile.floorHeight) < tolerance) {
        m_openRequest = true;
        m_closeRequest = false;
    }
}

void Elevator::pressDoorClose() {
    if (m_door > 0 && !m_openRequest)
        m_closeRequest = true;
}

void Elevator::setInspection(bool on) {
    m_inspection = on;
    m_landingFloor = -1;
    m_inspectionRun = 0;
    if (on) {
        // Taken off automatic operation: its car calls are dropped, it stops
        // going home, and the doors close.
        for (int f = 0; f < m_profile.floors; ++f)
            m_latched[m_carCall[f]] = false;
        m_homeCall = false;
        m_seekFloor = -1;
        m_openRequest = false;
    }
}

bool Elevator::finalLimit() const {
    return position() < -FinalLimit || position() > topPosition() + FinalLimit;
}

// Fuses are replaced, not reset, and only with the power off the line.
void Elevator::setWear(double wear) {
    m_wear = std::clamp(wear, 0.0, 1.0);
    m_bank.setSluggish(1 + 0.5 * m_wear);
}

bool Elevator::chance(double probability) {
    return m_group.random(1000000) < probability * 1e6;
}

// Something gives as a run starts, each part in its own time and roughly in
// the proportions the service records of these machines show: relay coils
// burning out, a brake not lifting clear, old fuse links letting go on a
// starting surge, and the governor switch shaken open. Any of them may go
// on top of whatever has gone already.
void Elevator::breakDown(double rate) {
    if (chance(0.45 * rate))
        fail(Fault::BurntCoil);
    if (!m_brakeDrag && chance(0.20 * rate))
        fail(Fault::BrakeDrag);
    if (chance(0.20 * rate))
        fail(Fault::Fuse);
    if (chance(0.15 * rate))
        fail(Fault::GovernorSwitch);
}

void Elevator::fail(Fault fault, int relay) {
    switch (fault) {
    case Fault::DoorLock:
        m_lockFault = true;
        break;
    case Fault::BurntCoil: {
        if (relay < 0) {
            std::vector<int> coils;
            for (Role role : {A2, A3, A4, A5, GR, AM, LU, LD, HS, SNU, SND})
                if (has(role))
                    coils.push_back(m_role[role]);
            coils.push_back(m_carCall[m_group.random(m_profile.floors)]);
            relay = coils[m_group.random(int(coils.size()))];
        }
        if (relay < 0 || m_bank.relays()[relay].burnt)
            break;
        m_burnt.push_back(relay);
        m_bank.relays()[relay].burnt = true;
        break;
    }
    case Fault::BrakeDrag:
        m_brakeDrag = true;
        break;
    case Fault::Fuse:
        // An old fuse link, fatigued by years of starting surges, lets go.
        if (!m_fusesBlown)
            blowFuses();
        break;
    case Fault::GovernorSwitch:
        // Vibration shakes the governor's switch open.
        m_governorTripped = true;
        break;
    case Fault::StepperSlip:
        // The stepper's pawl, worn, slips off a tooth of its ratchet; or the
        // notching circuit chatters and the magnet pulls in twice.
        if (m_profile.selector == SelectorKind::RelayLogic)
            m_slipNext = relay > 0 ? 1 : -1;
        break;
    }
}

// The mechanic's visit: the lock contact cleaned, new coils, the brake
// adjusted, and the stepper set by hand to the landing the car is at (or
// bound for). Fuses and the governor have their own resets.
bool Elevator::repair() {
    if (!brokenDown())
        return false;
    repair(Fault::DoorLock);
    repair(Fault::BrakeDrag);
    repair(Fault::StepperSlip);
    while (!m_burnt.empty())
        repair(Fault::BurntCoil, m_burnt.front());
    return true;
}

bool Elevator::repair(Fault fault, int relay) {
    switch (fault) {
    case Fault::DoorLock:
        if (!m_lockFault)
            return false;
        m_lockFault = false;
        return true;
    case Fault::BurntCoil: {
        const auto it = std::find(m_burnt.begin(), m_burnt.end(), relay);
        if (it == m_burnt.end())
            return false;
        m_bank.relays()[relay].burnt = false;
        m_burnt.erase(it);
        return true;
    }
    case Fault::BrakeDrag:
        if (!m_brakeDrag)
            return false;
        m_brakeDrag = false;
        return true;
    case Fault::StepperSlip:
        if (m_stepError == 0)
            return false;
        m_advancer = std::clamp(m_advancer - m_stepError, 0, m_profile.floors - 1);
        m_stepError = 0;
        m_slipNext = 0;
        return true;
    case Fault::Fuse:
    case Fault::GovernorSwitch:
        break;
    }
    return false;
}

void Elevator::blowFuses() {
    m_fusesBlown = true;
    m_fuseHeat = 1;
    // With the line dead the call relays' stick circuits open: every
    // registered call is lost.
    std::fill(m_latched.begin(), m_latched.end(), false);
    m_homeCall = false;
    m_seekFloor = -1;
}

bool Elevator::replaceFuses() {
    if (!m_fusesBlown)
        return false;
    m_fusesBlown = false;
    m_fuseHeat = 0;
    return true;
}

// The overload relay's bimetal must cool before its reset button will latch.
bool Elevator::resetOverload() {
    if (!m_overloadTripped || m_motorHeat > 0.6)
        return false;
    m_overloadTripped = false;
    return true;
}

// The governor's switch is reset by hand with the governor sheave standing.
bool Elevator::resetGovernor() {
    if (!m_governorTripped || std::abs(m_speed) > 0.01)
        return false;
    m_governorTripped = false;
    return true;
}

// The car safety switch on the crosshead is reset by hand; the safety jaws
// themselves are only freed by moving the car up.
bool Elevator::resetSafetySwitch() {
    if (!m_safetySwitchOpen)
        return false;
    m_safetySwitchOpen = false;
    return true;
}

int Elevator::nearestFloor() const {
    return std::clamp(int(std::lround(position() / m_profile.floorHeight)), 0, m_profile.floors - 1);
}

bool Elevator::anyCarCall() const {
    for (int f = 0; f < m_profile.floors; ++f)
        if (m_bank.picked(m_carCall[f]) || m_latched[m_carCall[f]])
            return true;
    return false;
}

bool Elevator::idle() const {
    return direction() == 0 && !anyCarCall() && !m_homeCall && m_seekFloor < 0 && m_door <= 0 && !m_openRequest;
}

// The all-relay car making a homing run is out of the group's service
// until its stepper has been reset.
bool Elevator::inService() const {
    return !picked(INS) && picked(SAF) && !m_fusesBlown && m_stopSwitch && !m_homingWanted && !picked(HR);
}

bool Elevator::resetDue() const {
    if (m_profile.selector != SelectorKind::RelayLogic || direction() != 0 || std::abs(m_speed) > 0.01)
        return false;
    return (picked(UTR) && m_advancer < m_profile.floors - 1) || (picked(DTR) && m_advancer > 0);
}

double Elevator::reportedPosition() const { return position() + m_stepError * m_profile.floorHeight; }

int Elevator::reportedFloor() const { return std::clamp(nearestFloor() + m_stepError, 0, m_profile.floors - 1); }

int Elevator::preference() const {
    if (picked(UP))
        return 1;
    if (picked(DP))
        return -1;
    return normalRun() ? direction() : 0;
}

// A hall call this car is to take into its direction preference: every one
// for a lone car, the dispatcher's assignments in a group.
bool Elevator::hallCallFor(int floor, int direction) const {
    return m_group.hallCall(floor, direction) && m_group.assigned(m_index, floor, direction);
}

bool Elevator::callAt(int floor) const {
    if (m_bank.picked(m_carCall[floor]) || (m_homeCall && floor == 0) || floor == m_seekFloor)
        return true;
    return hallCallFor(floor, 1) || hallCallFor(floor, -1);
}

// Calls beyond the car one way. A call at a floor the car stands within the
// leveling zone of (or, without leveling, within its stopping tolerance of)
// is the car's own floor's, not beyond it: the car levels in to answer it.
bool Elevator::callsBeyond(double position, int direction) const {
    const double here = m_profile.levelingZone > 0 ? m_profile.levelingZone : atFloorTolerance();
    for (int f = 0; f < m_profile.floors; ++f)
        if (direction * (f * m_profile.floorHeight - position) > here && callAt(f))
            return true;
    return false;
}

double Elevator::farthestCall(int direction) const {
    double farthest = reportedPosition();
    for (int f = 0; f < m_profile.floors; ++f) {
        const double y = f * m_profile.floorHeight;
        if (callAt(f) && direction * (y - farthest) > 0)
            farthest = y;
    }
    return farthest;
}

int Elevator::stopsAhead(int direction) const {
    int stops = 0;
    const double here = m_profile.levelingZone > 0 ? m_profile.levelingZone : atFloorTolerance();
    for (int f = 0; f < m_profile.floors; ++f)
        if (direction * (f * m_profile.floorHeight - reportedPosition()) > here && callAt(f))
            ++stops;
    return stops;
}

// The selector's reason to stop the car at this floor: a car call, a hall
// call for the way the car is going (whichever car the dispatcher gave it to:
// the first car there takes it, unless the other car is already stopping
// there for it), a call the other way with nothing beyond it, or the terminal
// landing.
bool Elevator::stopNeeded(int floor, int direction) const {
    if (floor <= 0 || floor >= m_profile.floors - 1)
        return true;
    if (m_bank.picked(m_carCall[floor]) || floor == m_seekFloor)
        return true;
    if (m_group.hallCall(floor, direction) && !m_group.answeredByOther(m_index, floor, direction))
        return true;
    return !callsBeyond(floor * m_profile.floorHeight, direction);
}

bool Elevator::willAnswer(int floor, int direction) const {
    if (!inService() || m_fusesBlown)
        return false;
    const double y = floor * m_profile.floorHeight;
    const int dir = this->direction();
    const bool stepping = m_profile.selector == SelectorKind::RelayLogic;
    // The all-relay car on its way to have its stepper reset answers none.
    if (stepping && (resetDue() || m_homingWanted || picked(HR)))
        return false;
    bool bound = false;
    if (dir == 0) {
        // Standing level at the floor, the car answers there at once; the
        // all-relay car, standing level where its stepper names the floor.
        const double level = nearestFloor() * m_profile.floorHeight;
        bound = !m_relevelRun && (stepping ? m_advancer == floor && std::abs(position() - level) <= atFloorTolerance()
                                           : std::abs(position() - y) <= atFloorTolerance());
    } else if (normalRun()) {
        if (m_landing)
            bound = (stepping ? m_landingStep : m_landingFloor) == floor;
        else if (m_advancer == floor) {
            switch (m_profile.selector) {
            case SelectorKind::TapeAdvancer:
                bound = picked(ST);
                break;
            case SelectorKind::SelsynPawl:
                // The pawl's lug has caught; or, for the car the call was
                // given to, its pawl relay is in, waiting for the lug.
                bound = m_engaged || (picked(dir > 0 ? UPL : DPL) && m_group.assigned(m_index, floor, direction));
                break;
            case SelectorKind::HoistwayCams:
                bound = picked(SD);
                break;
            case SelectorKind::RelayLogic:
                bound = picked(ST);
                break;
            }
        }
    }
    if (!bound)
        return false;
    // As answerAtFloor() will choose: the call for the way the car leaves,
    // or the other way's with nothing beyond. A car still on its way claims
    // only its own way's, or the call it was given to turn around for.
    const int travel = dir != 0 ? dir : m_lantern != 0 ? m_lantern : preference();
    if (travel == 0 || travel == direction)
        return true;
    return m_group.assigned(m_index, floor, direction) && !callsBeyond(y, travel);
}

bool Elevator::passedSlowdown(int floor, int direction) const {
    return direction * (position() - (floor * m_profile.floorHeight - direction * slowdownDistance())) >= 0;
}

// Ropes stretch in proportion to their tension and to how much of them hangs
// between the sheave and the car, the more so as they wear.
double Elevator::staticStretch(double carPosition, double acceleration) const {
    const double length = topPosition() + 2 * m_profile.floorHeight - carPosition;
    const double tension = (m_profile.carMass + load()) * (Gravity + acceleration);
    return RopeCompliance * (1 + 2.5 * m_ropeWear) * length * tension;
}

// Everything the motor and brake move: the car and its load, the
// counterweight, and the machine's own inertia.
double Elevator::movingMass() const {
    const Profile &p = m_profile;
    return 2 * p.carMass + p.overbalance * p.capacity + load() + MachineInertia;
}

// The pull of gravity on the car side over the counterweight side, in
// newtons; positive pulls the car down.
double Elevator::gravityForce() const { return unbalance() * m_profile.capacity * Gravity; }

bool Elevator::quiescent() const {
    if (m_openRequest || m_closeRequest || m_door > 0 || std::abs(m_speed) > 1e-6 || std::abs(m_field) > 1e-4
        || m_mgSpeed > 1e-4 || picked(MG) || m_homeCall || m_seekFloor >= 0 || m_offFloor > 0 || m_alighting
        || m_boarding)
        return false;
    // Hot parts cool, and the gauges show it.
    if (m_motorHeat > 0 || m_fuseHeat > 0 || m_speedRated != m_nextSpeed || m_ride != m_nextRide)
        return false;
    if (std::abs(m_stretchRate) > 1e-5 || std::abs(m_stretch - staticStretch(position(), 0)) > 1e-5)
        return false;
    const double rest =
        m_profile.selector == SelectorKind::SelsynPawl ? position() : m_advancer * m_profile.floorHeight;
    if (std::abs(m_carriage - rest) > 1e-4)
        return false;
    // Worn ropes, or worn grooves, creeping over the sheave keep the car
    // moving; so does the gear's backlash, still being taken up.
    if ((m_ropeWear > 0.7 || m_wear > 0.7) && std::abs(unbalance()) > 0.15)
        return false;
    if (m_settle != 0 || m_lockWait > 0 || m_landingFloor >= 0 || (m_brakeWear > 0.2 && std::abs(gravityForce()) > 0))
        return false;
    if (m_homingWanted || resetDue() || picked(HR))
        return false;
    if (m_bank.moving())
        return false;
    for (std::size_t i = 0; i < m_latched.size(); ++i)
        if (m_bank.relays()[i].group == Calls && !m_bank.relays()[i].forced && !m_bank.relays()[i].burnt
            && m_latched[i] != m_bank.relays()[i].picked)
            return false;
    return true;
}

void Elevator::step(double dt, double time, std::vector<RelayEvent> &events) {
    // A new rated speed takes effect with the car standing.
    if ((m_speedRated != m_nextSpeed || m_ride != m_nextRide) && direction() == 0 && std::abs(m_speed) < 1e-3) {
        m_speedRated = m_nextSpeed;
        m_ride = m_nextRide;
    }
    const bool doorsOpen = m_door > 0;
    const bool doorsFullyOpen = m_door >= 1;
    physics(dt);
    protection(dt);

    // A run under power takes up the gear's backlash one way; the car settles
    // back once the brake holds it. Relevels and inspection runs creep too
    // slowly to matter.
    const bool normal = normalRun();
    if (normal)
        m_settleArmed = true;
    else if (direction() != 0)
        m_settleArmed = false;
    // Parts fail in use: as a run starts, as the doors close on a lock
    // contact, and (on the all-relay car) as the stepper notches. A dirty
    // lock contact may wipe itself clean as the doors open. The rates are
    // far above any real machine's, so that a session sees some: about one
    // run in two hundred on a new machine, one in fifteen on a worn-out one.
    if (m_group.breakdowns()) {
        if (normal && !m_wasNormalRun)
            breakDown(breakdownRate());
        if (doorsOpen && m_door <= 0 && chance(0.5 * breakdownRate()))
            fail(Fault::DoorLock);
    }
    if (!doorsFullyOpen && m_door >= 1 && m_lockFault && chance(0.4))
        m_lockFault = false;
    m_wasNormalRun = normal;

    answerAtFloor();
    passengersAtFloor(dt);
    evaluateCoils(dt);
    m_bank.update(dt, time, 1 + m_index, events);
}

void Elevator::physics(double dt) {
    const Profile &p = m_profile;
    const double v = m_speedRated;
    const double H = p.floorHeight;
    const int dir = direction();
    const double u = unbalance();
    const bool inspecting = picked(INS);
    // Leveling and releveling crawl at the same speed whatever the rated
    // speed, as do inspection runs.
    const double levelField = std::min(1.0, 0.05 * p.contractSpeed / v);
    const double relevelField = std::min(1.0, 0.04 * p.contractSpeed / v);
    const double inspectionField = std::min(1.0, inspectionSpeed() / v);

    // The motor-generator set runs up on its starter and coasts down slowly.
    if (has(MG)) {
        if (picked(MG) && !m_fusesBlown)
            m_mgSpeed = std::min(1.0, m_mgSpeed + dt / 2.5);
        else
            m_mgSpeed = std::max(0.0, m_mgSpeed - dt / 8.0);
    }

    // What the hoist motor is trying to turn at. A DC motor on a generator
    // runs at the generator's voltage, less the drop its current makes; an
    // induction motor at its winding's synchronous speed, less its slip. Both
    // sag lifting a heavy car and run fast lowering one.
    double motorTarget = 0;
    double motorLag = 0.25;
    bool torque = true;
    const bool leveling = picked(LU) || picked(LD);
    switch (p.drive) {
    case DriveKind::WardLeonard: {
        // The direction switches feed the generator's separately excited
        // field; the accelerating contactors short out steps of its field
        // resistance, and the leveling inductors put resistance back.
        double target = 0;
        if (dir != 0 && picked(GR)) {
            double field = 0.14;
            if (has(A5)) {
                // Five steps, the all-relay controller's, closer together.
                if (picked(A1))
                    field = 0.25;
                if (picked(A2))
                    field = 0.40;
                if (picked(A3))
                    field = 0.58;
                if (picked(A4))
                    field = 0.78;
                if (picked(A5))
                    field = 1.0;
            } else {
                if (picked(A1))
                    field = 0.35;
                if (picked(A2))
                    field = 0.65;
                if (picked(A3))
                    field = 1.0;
            }
            if (leveling)
                field = levelField;
            if (m_relevelRun)
                field = relevelField;
            if (inspecting)
                field = inspectionField;
            target = dir * field;
        }
        // The field's time constant, set by its discharge resistor, rounds
        // each running step: the softer the jerk, the slower the field
        // follows.
        // Leveling, releveling and inspection work the field through their
        // own resistors, at the machine's own time constant.
        const bool running = dir != 0 && !leveling && !m_relevelRun && !inspecting;
        m_field += (target - m_field) * (1 - std::exp(-dt / (running ? fieldTimeConstant() : 0.354)));
        motorTarget = generatorVoltage() * v - p.droop * v * u;
        break;
    }
    case DriveKind::Pattern: {
        // A pattern generator ramps the speed up at a steady rate; once the
        // stop pawl holds the advance carriage, the gap closing between it
        // and the synchronous carriage brings the pattern down for a steady
        // deceleration. The regulator holds the generator to the pattern
        // tightly, so the load hardly changes the speed.
        // The pattern itself is jerk-limited: its acceleration builds up and
        // falls off at the set jerk, so the speed rounds into each change.
        double target = 0;
        if (dir != 0 && picked(GR)) {
            const double a = m_ride.acceleration;
            const double d = m_ride.deceleration;
            const double j = m_ride.jerk;
            if (m_relevelRun) {
                m_pattern = relevelField;
                m_patternRate = 0;
            } else if (inspecting) {
                m_pattern = inspectionField;
                m_patternRate = 0;
            } else if (!picked(BK)) {
                m_pattern = 0;
                m_patternRate = 0;
            } else {
                const double speed = m_pattern * v;
                // Up to full speed, easing off the acceleration in time to
                // arrive there without overshooting.
                double wanted = std::min(a, std::sqrt(2 * j * std::max(0.0, v - speed)));
                // The slowdown curve, measured from the floor-stop unit once
                // the pawl holds the advance carriage, and until then from
                // the carriage's lead itself: the car must always be able to
                // stop within it, so on a short run it turns over onto the
                // curve in time. The curve anticipates the lag of the field
                // and the motor; still accelerating, it looks ahead to where
                // the speed will peak once the acceleration is eased off,
                // and to the deceleration still to build up.
                const double S = slowdownDistance();
                double gap = (m_engaged ? dir * (m_advancer * H - position()) : S) - std::abs(m_speed) * 0.3;
                double peak = speed;
                if (m_patternRate > 0) {
                    peak = speed + m_patternRate * m_patternRate / (2 * j);
                    gap -= 0.5 * peak * m_patternRate / j + peak * d / (2 * j);
                } else {
                    gap -= speed * std::max(0.0, m_patternRate + d) / (2 * j);
                }
                double slope = 0;
                const double curve = patternCurve(gap, &slope);
                const double closing = m_engaged ? slope * std::abs(m_speed) : 0;
                wanted = std::max(-1.4 * d, std::min(wanted, -closing + 2.0 * (curve - peak)));
                m_patternRate += std::clamp(wanted - m_patternRate, -j * dt, j * dt);
                const double floorSpeed = std::min(v, 0.10 * p.contractSpeed);
                double next = std::min(v, speed + m_patternRate * dt);
                // Slowing, the pattern holds at the leveling speed; starting
                // it rises from nothing.
                if (m_engaged && next < floorSpeed && speed >= floorSpeed - 1e-9)
                    next = floorSpeed;
                if ((next >= v && m_patternRate > 0) || (next == floorSpeed && m_patternRate < 0))
                    m_patternRate = 0;
                m_pattern = std::max(0.0, next) / v;
            }
            target = dir * (leveling && !m_relevelRun && !inspecting ? levelField : m_pattern);
        } else {
            m_pattern = 0;
            m_patternRate = 0;
        }
        m_field += (target - m_field) * (1 - std::exp(-dt / 0.12));
        motorTarget = generatorVoltage() * v - p.droop * v * u;
        break;
    }
    case DriveKind::AcTwoSpeed:
        // The fast winding starts the car with a jolt; the slow winding, a
        // quarter of the speed, brakes it regeneratively before the stop.
        if (m_fusesBlown) {
            torque = false;
            m_field = 0;
        } else if (dir != 0 && picked(FW)) {
            motorTarget = dir * v - p.droop * v * u;
            // The starting reactor sets how hard the fast winding pulls away.
            motorLag = 0.32 * v / m_ride.acceleration;
            m_field = dir;
        } else if (dir != 0 && picked(SW)) {
            motorTarget = dir * v / 4 - p.droop * v * u * 0.5;
            // And the braking resistance, how hard the slow winding holds it back.
            motorLag = 0.26 * v / m_ride.deceleration;
            m_field = dir * 0.25;
        } else {
            torque = false;
            m_field = 0;
        }
        break;
    }

    // Forces at the ropes. The motor gives what it takes to follow its
    // target, up to its limit; past that the load has its way, and a car too
    // heavy to lift rolls back, or one too heavy to hold runs away downward.
    const double mass = movingMass();
    const double gravity = gravityForce();
    const double rated = (1 - p.overbalance) * p.capacity * Gravity;
    const double before = m_speed;
    double current = 0;
    double acceleration = 0;
    m_brakeSlip = 0;
    m_brakeReleased = picked(BK) ? 0 : m_brakeReleased + dt;
    // A brake that has not fully lifted drags its shoes on the drum.
    const double drag = picked(BK) && m_brakeDrag && std::abs(m_speed) > 1e-4 ? 0.4 * rated * sign(m_speed) : 0;
    if (picked(BK)) {
        if (torque) {
            const double wanted = (motorTarget - m_speed) / motorLag;
            const double force = std::clamp(mass * wanted + gravity + drag, -p.torque * rated, p.torque * rated);
            acceleration = (force - gravity - drag) / mass;
            current = std::abs(force) / rated;
            // A motor the load overpowers is dragged against its supply: the
            // DC armature has lost the counter-voltage its speed would make,
            // the induction motor has slipped past its breakdown torque, and
            // either draws a current far beyond what its torque shows.
            if (std::abs(force) >= p.torque * rated - 1e-6)
                current += 3.0 * std::min(1.0, std::abs(motorTarget - m_speed) / (0.25 * v));
        } else {
            acceleration = -(gravity + drag) / mass;
        }
        m_speed += acceleration * dt;
    } else if (m_brakeReleased < 0.1 * m_brakeWear) {
        // Worn linings leave a wide air gap: the brake contactor has dropped,
        // the motor is off the line, and for a moment nothing holds the car.
        m_speed += -gravity / mass * dt;
    } else {
        // The brake: its shoes hold the drum against the load, up to their
        // grip, rated in full-load torques (and holding more than they stop:
        // standing, the shoes have bedded in and static friction
        // is well above sliding); with the safety string open they are
        // slammed on harder.
        // Worn, glazed linings grip less, and hold less standing.
        const double grip = p.brake * rated * (picked(SAF) ? 1.0 : 1.3) * (1 - 0.2 * m_brakeWear);
        const double hold = BrakeHold * (1 - 0.55 * m_brakeWear);
        if (std::abs(m_speed) > 1e-9) {
            const double next = m_speed + (-sign(m_speed) * grip - gravity) / mass * dt;
            // Once the drum has all but stopped, the shoes grab it.
            const bool grabbed = next * m_speed <= 0 || std::abs(next) < 0.02;
            if (grabbed && std::abs(gravity) <= grip * hold) {
                m_speed = 0;
                // With the motor off the line, the load takes up the worm
                // gear's backlash: the car settles a little way after a
                // run, down if it is the heavier side, up if the
                // counterweight is.
                if (m_settleArmed)
                    m_settle = -sign(gravity) * 0.025 * m_wear * std::min(1.0, std::abs(gravity) / (0.3 * rated));
                m_settleArmed = false;
            } else {
                m_speed = next;
            }
        } else if (std::abs(gravity) > grip * hold) {
            m_speed = -(std::abs(gravity) - grip) / mass * dt * sign(gravity);
        } else if (m_brakeWear > 0.2 && !m_safetiesSet) {
            // Glazed linings hold, but not quite: an unbalanced car creeps a
            // millimetre or two a second against them.
            const double creep = 0.0015 * (m_brakeWear - 0.2) / 0.8 * std::abs(gravity) / rated;
            m_sheave -= sign(gravity) * creep * dt;
            if (creep > 2e-4)
                m_brakeSlip = 1;
        }
        if (std::abs(m_speed) > 1e-6)
            m_brakeSlip = 1;
    }

    // The safety jaws, once set on the rails, hold the car against falling.
    if (m_safetiesSet) {
        if (m_speed < 0)
            m_speed = std::min(0.0, m_speed + 6.0 * dt);
        if (position() > m_safetiesAt + 0.05)
            m_safetiesSet = false; // pulled up off them
    }
    m_current += (current - m_current) * (1 - std::exp(-dt / 0.05));

    if (dt > 0)
        m_accel += ((m_speed - before) / dt - m_accel) * (1 - std::exp(-dt / 0.05));
    m_sheave += m_speed * dt;

    // Worn ropes, or worn grooves, lose traction: with the brake set, an
    // unbalanced car creeps as the ropes slide over the sheave.
    const double slip = std::max((m_ropeWear - 0.7) / 0.3 * 0.004, (m_wear - 0.7) / 0.3 * 0.0015);
    if (!picked(BK) && slip > 0 && std::abs(u) > 0.15 && !m_safetiesSet)
        m_sheave -= sign(u) * slip * dt;
    // The backlash taken up, over a few tenths of a second.
    if (m_settle != 0 && !picked(BK)) {
        const double move = std::min(std::abs(m_settle), 0.06 * dt);
        m_sheave += std::copysign(move, m_settle);
        m_settle -= std::copysign(move, m_settle);
        if (std::abs(m_settle) < 1e-7)
            m_settle = 0;
    }

    // The car bounces on its ropes, the more slowly and longer as they wear.
    const double omega = 2 * M_PI * 1.6 / std::sqrt(1 + 1.5 * m_ropeWear);
    const double zeta = 0.12 * (1 - 0.4 * m_ropeWear);
    m_stretchRate += (omega * omega * (staticStretch(position(), m_accel) - m_stretch)
                      - 2 * zeta * omega * m_stretchRate) * dt;
    m_stretch += m_stretchRate * dt;

    if (position() < -Buffer || position() > topPosition() + Buffer) {
        // Onto the buffers.
        m_sheave = std::clamp(position(), -Buffer, topPosition() + Buffer) + m_stretch;
        m_speed = 0;
    }

    // The door operator runs open on DO and closed on DC.
    if (picked(DO))
        m_door = std::min(1.0, m_door + dt / 1.8);
    else if (picked(DC))
        m_door = std::max(0.0, m_door - dt / 2.4);

    // The selector's moving parts.
    const double S = slowdownDistance();
    switch (p.selector) {
    case SelectorKind::TapeAdvancer:
        // The advancer motor drives its carriage along the selector, floor bar
        // to floor bar.
        if (picked(AM)) {
            const double move = dt * 3.0 * H;
            const double gap = m_advancer * H - m_carriage;
            m_carriage = std::abs(gap) <= move ? m_advancer * H : m_carriage + std::copysign(move, gap);
        }
        break;
    case SelectorKind::SelsynPawl: {
        // The advance carriage leads the synchronous carriage by the lost
        // motion of their coupling; the advance motor takes it out to that
        // lead at the start, and a pawl on a floor-stop unit holds it there.
        // Standing, a centring cam brings it back over the car.
        const double lead = std::clamp(position() + dir * S, 0.0, topPosition());
        double target = m_carriage;
        double rate = 0;
        if (m_engaged) {
            m_carriage = m_advancer * H;
        } else if (normalRun()) {
            // The advance motor runs the carriage out to its lead; until its
            // relay is in the carriage waits, and once there the coupling
            // carries it along with the synchronous carriage.
            if (picked(AM)) {
                target = lead;
                rate = 8.0;
            } else if (std::abs(m_carriage - lead) < 0.05) {
                m_carriage = lead;
            }
        } else {
            target = std::clamp(position(), 0.0, topPosition());
            rate = 4.0;
        }
        if (rate > 0) {
            const double move = dt * rate;
            const double gap = target - m_carriage;
            m_carriage = std::abs(gap) <= move ? target : m_carriage + std::copysign(move, gap);
        }
        break;
    }
    case SelectorKind::HoistwayCams:
    case SelectorKind::RelayLogic:
        m_carriage = m_advancer * H;
        break;
    }
}

// The fuses, the motor's overload relay and the overspeed governor, each
// watching for what the car's load asks of the machine.
void Elevator::protection(double dt) {
    const double current = m_current;
    // The main line fuses carry the hoist motor's current (or the MG set's,
    // which follows it). They are time-delay fuses, sized to ride through a
    // starting surge: over twice rated their links heat, and melt in some
    // seconds, the sooner the heavier the current.
    if (current > 2.0)
        m_fuseHeat += (current * current - 4.0) / 16.0 * dt;
    else
        m_fuseHeat = std::max(0.0, m_fuseHeat - dt / 5.0);
    if (m_fuseHeat >= 1 && !m_fusesBlown)
        blowFuses();
    if (m_fusesBlown)
        m_fuseHeat = std::max(0.0, m_fuseHeat - dt / 5.0);

    // The thermal overload heats with the square of the current over its
    // setting and trips the motor off after a long overloaded run.
    const double excess = current * current - 1.15;
    if (excess > 0)
        m_motorHeat += excess / 150.0 * dt;
    else
        m_motorHeat = std::max(0.0, m_motorHeat - dt / 120.0);
    if (m_motorHeat >= 1) {
        m_motorHeat = 1;
        m_overloadTripped = true;
    }

    // The governor, roped to the car, opens its switch at overspeed; faster
    // still, going down, its jaws grip the rope and pull the car's safeties
    // onto the rails.
    if (std::abs(m_speed) > governorSwitch(m_speedRated))
        m_governorTripped = true;
    if (m_speed < -governorTrip(m_speedRated) && !m_safetiesSet) {
        m_safetiesSet = true;
        m_safetiesAt = position();
        m_safetySwitchOpen = true;
        m_governorTripped = true;
    }
}

// With the car standing at a landing, answer what is registered there: the car
// call, and the hall call for the way the car came in or will now leave. The
// call-cancelling brush for the car's direction resets each call relay.
void Elevator::answerAtFloor() {
    if (direction() != 0 || std::abs(m_speed) > 0.001)
        return;
    // The all-relay car answers nothing while its stepper is being reset,
    // nor while it is to go and have it reset.
    const bool stepping = m_profile.selector == SelectorKind::RelayLogic;
    if (stepping && (resetDue() || m_homingWanted || picked(HR)))
        return;
    // The stop is over once the car stands, at the sill or not.
    const bool landing = m_landing;
    m_landing = false;
    const int level = nearestFloor();
    const double tolerance = atFloorTolerance();
    if (std::abs(position() - level * m_profile.floorHeight) > tolerance || picked(INS) || m_fusesBlown)
        return;
    m_landingFloor = -1;
    m_landingStep = -1;
    // The calls answered are those of the floor the selector stands at: on
    // the all-relay car, the one its stepper names, wherever the car is.
    const int floor = stepping ? m_advancer : level;
    if (m_homeCall && floor == 0)
        m_homeCall = false;
    if (floor == m_seekFloor) {
        m_seekFloor = -1;
        m_offFloor = 0;
    }

    // Which way the car is set to leave: the lantern, once lit; else the way
    // it came in; else its preference.
    const int travel = m_lantern != 0 ? m_lantern : m_arrival != 0 ? m_arrival : preference();
    bool answered = false;
    bool carCall = false;
    const int call = m_carCall[floor];
    if (m_latched[call] || m_bank.heldIn(call)) {
        m_latched[call] = false;
        answered = carCall = true;
    }
    const double here = floor * m_profile.floorHeight;
    int hall = 0;
    if (travel != 0) {
        if (m_group.hallPending(floor, travel))
            hall = travel;
        else if (m_group.hallPending(floor, -travel) && !callsBeyond(here, travel)
                 && !m_group.answeredByOther(m_index, floor, -travel, true))
            hall = -travel;
    } else if (m_group.hallPending(floor, 1) && !m_group.answeredByOther(m_index, floor, 1, true)) {
        hall = 1;
    } else if (m_group.hallPending(floor, -1) && !m_group.answeredByOther(m_index, floor, -1, true)) {
        hall = -1;
    }
    if (hall != 0) {
        m_group.cancelHallCall(floor, hall);
        m_lantern = hall;
        answered = true;
        if (m_group.passengers()) {
            if (floor == level) {
                m_boarding += m_group.takeWaiting(floor, hall);
                m_boardDirection = hall;
            } else {
                // Their lantern lit and their button went out, but no car
                // came: they press again once it has gone.
                m_group.deferWaiting(floor, hall);
            }
        }
    }
    if (answered) {
        if (hall == 0) {
            // A car call alone: the lantern shows the way the car goes on.
            m_lantern = travel != 0 && callsBeyond(here, travel)     ? travel
                        : travel != 0 && callsBeyond(here, -travel) ? -travel
                                                                     : 0;
        }
        // Riders take the position indicator's word for it: told they are
        // at their floor, they step out, wherever the car really is.
        if (carCall)
            m_alighting = int(std::count(m_riders.begin(), m_riders.end(), floor));
        m_doorFloor = floor;
        // A hall call holds the doors a little longer than a car call.
        m_dwell = hall != 0 && !carCall ? 4.0 : 3.0;
        m_openRequest = true;
        m_closeRequest = false;
    } else if (landing) {
        // Stopped with nothing registered here (a terminal landing, home, or
        // a correction run): the doors stay shut.
        m_lantern = 0;
    }
}

// People step out, then in, one at a time while the doors stand open; each
// one in presses the button for their floor. Nobody squeezes into a car that
// already looks full; freight is another matter.
void Elevator::passengersAtFloor(double dt) {
    // The floor the doors opened to answer, which on the all-relay car is
    // the one its indicator shows; until the car runs again.
    if (normalRun())
        m_doorFloor = -1;
    const int floor = m_doorFloor >= 0 ? m_doorFloor : nearestFloor();
    if (m_door >= 0.6 && !normalRun()) {
        m_boardingClock += dt;
        if (m_boardingClock >= 0.7) {
            m_boardingClock = 0;
            if (m_alighting > 0) {
                auto it = std::find(m_riders.begin(), m_riders.end(), floor);
                if (it != m_riders.end())
                    m_riders.erase(it);
                --m_alighting;
            } else if (m_boarding > 0 && roomAboard()) {
                const int destination = m_group.randomDestination(floor, m_boardDirection);
                m_riders.push_back(destination);
                registerCarCall(destination);
                --m_boarding;
            } else if (m_boarding > 0) {
                // The rest wait for the next car.
                while (m_boarding > 0) {
                    m_group.returnWaiting(floor, m_boardDirection != 0 ? m_boardDirection : 1);
                    --m_boarding;
                }
            }
        }
    }
    if (m_door <= 0 && m_doorsWereOpen) {
        // Those still waiting when the doors shut wait for the next car.
        while (m_boarding > 0) {
            m_group.returnWaiting(floor, m_boardDirection != 0 ? m_boardDirection : 1);
            --m_boarding;
        }
        m_alighting = 0;
        m_doorFloor = -1;
    }
    m_doorsWereOpen = m_door > 0;
}

void Elevator::evaluateCoils(double dt) {
    const Profile &p = m_profile;
    const double H = p.floorHeight;
    const double S = slowdownDistance();
    auto coil = [this](Role role, bool energised) { m_bank.coil(m_role[role], energised); };
    const int dir = direction();
    const bool inspecting = picked(INS);
    const bool run = normalRun();
    const bool stopped = std::abs(m_speed) < 0.001;
    const double position = this->position();
    const int floor = nearestFloor();
    const double floorError = floor * H - position;
    const double tolerance = atFloorTolerance();
    const bool atFloor = std::abs(floorError) < tolerance;

    // With the fuses gone the controller is dead: nothing holds in but what
    // a hand holds.
    if (m_fusesBlown) {
        for (auto &relay : m_bank.relays())
            relay.coil = false;
        m_openRequest = m_closeRequest = false;
        m_lantern = 0;
        m_engaged = false;
        m_relevelRun = false;
        m_wasRunning = false;
        m_landingFloor = -1;
        m_landingStep = -1;
        m_notches.clear();
        m_notchRun = false;
        m_homingWanted = false;
        return;
    }

    m_runClock = dir != 0 ? m_runClock + dt : 0;

    // Call registration: each call relay holds itself in until its release
    // coil (answerAtFloor) opens the stick circuit.
    for (int f = 0; f < p.floors; ++f)
        m_bank.coil(m_carCall[f], m_latched[m_carCall[f]]);

    // Safety string: car stop switch, motor overload relay, governor switch,
    // car safety switch and final limits in series.
    coil(OL, !m_overloadTripped);
    coil(GOV, !m_governorTripped);
    coil(INS, m_inspection);
    // The phase relay holds in on a healthy line (with the fuses out, the
    // whole controller is dead, above).
    coil(PH, true);
    const bool chain = m_stopSwitch && picked(OL) && picked(GOV) && !m_safetySwitchOpen && (!has(PH) || picked(PH));
    coil(SAF, chain && !finalLimit());
    coil(GS, m_door <= 0.0005);
    // The interlocks prove the hoistway door locked a moment after it closes,
    // unless a dirty or bent lock contact fails to make.
    coil(DL, picked(GS) && !m_lockFault);

    // Standing a little off a floor where a call is waiting (settled off it
    // after the last stop, say), the car is bound for that floor before any
    // other: it relevels, or makes a short run, and answers the call there.
    const bool stepping = p.selector == SelectorKind::RelayLogic;
    {
        const double reach = has(RL) ? p.levelingZone : 0.5;
        if (!inspecting && dir == 0 && stopped && !run && m_landingFloor < 0 && m_door <= 0 && picked(SAF)
            && std::abs(floorError) > tolerance && std::abs(floorError) < reach
            && callAt(stepping ? m_advancer : floor))
            m_landingFloor = floor;
    }

    if (stepping) {
        // The all-relay car can't tell where it stands between landings:
        // standing there with nowhere to go, it runs down to the bottom
        // landing to have its stepper reset. Back from inspection, it can't
        // trust its stepper at all.
        const bool lost = !inspecting && dir == 0 && stopped && picked(SAF) && !picked(HR) && !picked(UP)
                          && !picked(DP) && m_door <= 0 && std::abs(floorError) > p.levelingZone;
        m_offFloor = lost ? m_offFloor + dt : 0;
        if (m_offFloor > 2.0) {
            m_homingWanted = true;
            m_offFloor = 0;
        }
        if (inspecting && dir != 0)
            m_inspectionMoved = true;
        if (!inspecting && m_inspectionMoved) {
            m_homingWanted = true;
            m_inspectionMoved = false;
        }
    } else if (!inspecting && dir == 0 && stopped && picked(SAF) && m_seekFloor < 0 && !m_homeCall && !anyCarCall()
               && m_door <= 0 && std::abs(floorError) > (has(RL) ? p.levelingZone : tolerance)) {
        // Standing off a floor with nothing to do (after an emergency stop,
        // or inspection), the car makes a correction run to the nearest
        // floor.
        m_offFloor += dt;
        if (m_offFloor > 2.0)
            m_seekFloor = floor;
    } else if (m_seekFloor < 0) {
        m_offFloor = 0;
    }

    // The MG set starts on demand and runs on for a while after the last trip.
    bool hallDemand = false;
    for (int f = 0; f < p.floors && !hallDemand; ++f)
        hallDemand = callAt(f);
    const bool demand = anyCarCall() || m_homeCall || m_seekFloor >= 0 || hallDemand || dir != 0
                        || m_openRequest || m_bank.coilOn(m_role[RL]) || (inspecting && m_inspectionRun != 0)
                        || m_homingWanted || m_bank.coilOn(m_role[HR]);
    m_idle = demand ? 0 : m_idle + dt;
    if (has(MG)) {
        coil(MG, chain && (demand || (picked(MG) && m_idle < 45.0)));
        // Wye-delta: the wye contactor starts the set, the delta contactor's
        // timer transfers it, and the wye drops out once delta is in.
        coil(MGY, picked(MG) && !picked(MGD));
        coil(MGD, picked(MG) && (picked(MGY) || picked(MGD)));
        coil(GR, picked(MG) && m_mgSpeed > 0.92 && (!has(MGD) || picked(MGD)));
    }
    const bool ready = has(MG) ? picked(GR) : true;

    // The calls above and below relays, through the chain of floor relay
    // contacts each call's relay sits on: the floor relay in is the one the
    // stepper picks up.
    coil(CA, !inspecting && callsBeyond(m_advancer * H, 1));
    coil(CB, !inspecting && callsBeyond(m_advancer * H, -1));

    // Direction preference: held while running, and while the lantern shows
    // the way the car will leave a stop; otherwise chosen from the calls,
    // keeping the way the car was going while there are calls ahead.
    if (inspecting) {
        coil(UP, false);
        coil(DP, false);
    } else if (run) {
        coil(UP, picked(UP));
        coil(DP, picked(DP));
    } else if (m_landingFloor >= 0 && !(has(RL) && std::abs(m_landingFloor * H - position) < p.levelingZone)) {
        // A car that ran past the floor it was stopping for, out of reach of
        // releveling, makes a run back to it before anything else, whatever
        // calls lie ahead. (Releveling needs no preference, and changes none.)
        const double back = m_landingFloor * H - position;
        coil(UP, back > tolerance && !picked(DP));
        coil(DP, back < -tolerance && !picked(UP));
    } else if (stepping && (picked(UP) || picked(DP)) && std::abs(floorError) > p.levelingZone) {
        // Stopped between landings (by the stop switch, say), the all-relay
        // car keeps the way it was going: it has no way to tell which side
        // of its stepper's landing it stands.
        coil(UP, picked(UP));
        coil(DP, picked(DP));
    } else if (has(HR) && picked(HR)) {
        // On its way to have its stepper reset: down to the bottom landing,
        // whatever is called.
        coil(UP, false);
        coil(DP, !picked(DTR) && !picked(UP));
    } else if ((m_landing || m_door > 0 || m_openRequest || m_landingFloor >= 0) && m_lantern != 0) {
        coil(UP, m_lantern > 0 && !picked(DP));
        coil(DP, m_lantern < 0 && !picked(UP));
    } else {
        // The all-relay controller reads its calls above and below relays.
        const bool above = has(CA) ? picked(CA) : callsBeyond(position, 1);
        const bool below = has(CB) ? picked(CB) : callsBeyond(position, -1);
        bool up, down;
        if (picked(UP)) {
            up = above;
            down = !above && below;
        } else if (picked(DP)) {
            down = below;
            up = !below && above;
        } else {
            up = above;
            down = !above && below;
        }
        coil(UP, up && !picked(DP));
        coil(DP, down && !picked(UP));
    }
    const int preferred = picked(UP) ? 1 : picked(DP) ? -1 : 0;

    // The floor selector: which floor the car is bound for next, and whether
    // it is slowing for it.
    bool slowing = false;
    // The floor the car slows and levels for: the selector's, unless a
    // terminal slowdown switch has taken over; and the floor the controller
    // has it stopping at, which on the all-relay car is wherever its stepper
    // says, right or not.
    int target = m_advancer;
    int believed = m_advancer;
    // The next floor ahead, counting a car standing within its stopping
    // tolerance of a floor as at that floor.
    const double margin = tolerance + 0.02;
    auto nextFloor = [&](double from, int way) {
        return std::clamp(way > 0 ? int(std::floor((from + margin) / H)) + 1 : int(std::ceil((from - margin) / H)) - 1,
                          0, p.floors - 1);
    };
    // The hall lantern at the floor the car is slowing for lights (and its
    // gong strikes) as the selector finds the stop: for the way the car will
    // leave it.
    auto lanternFor = [&](int at, int way) {
        const double y = at * H;
        if (m_group.hallPending(at, way) || callsBeyond(y, way))
            return way;
        if (m_group.hallPending(at, -way) || callsBeyond(y, -way))
            return -way;
        return 0;
    };
    const bool wasSlowing = m_slowing;
    switch (p.selector) {
    case SelectorKind::TapeAdvancer: {
        // Standing, the advancer rests at the car's floor. It never moves
        // while the doors are closing: only once the car is ready to run,
        // with a direction chosen and the doors closed and locked, does the
        // advancer motor run it out ahead to the next floor. Running, it waits at the next floor ahead the car could still stop
        // at, its brushes reading that floor bar's calls, and steps on when
        // the car passes that floor's slowdown point with no reason to stop.
        if (!run) {
            if (stopped && dir == 0 && m_landingFloor >= 0 && !inspecting) {
                // Run past its floor, the car is still bound for it.
                m_advancer = m_landingFloor;
            } else if (stopped && dir == 0) {
                const bool ready = picked(GS) && picked(DL) && !m_openRequest;
                m_advancer = preferred != 0 && ready && !inspecting ? nextFloor(position, preferred) : floor;
            } else if (inspecting) {
                // On inspection the advancer simply follows the car.
                m_advancer = floor;
            }
        } else if (!picked(ST) && dir * (m_advancer * H - position) <= 0.02) {
            m_advancer = nextFloor(position, dir);
        }
        const bool arrived = std::abs(m_carriage - m_advancer * H) < 0.01 * H;
        const bool stopping = run && (picked(ST) || (arrived && stopNeeded(m_advancer, dir)));
        if (run && arrived && !stopping && passedSlowdown(m_advancer, dir))
            m_advancer = std::clamp(m_advancer + dir, 0, p.floors - 1);
        coil(AM, std::abs(m_carriage - m_advancer * H) > 1e-6);
        coil(ST, stopping);
        coil(SD, run && picked(ST) && (picked(SD) || passedSlowdown(m_advancer, dir)));
        slowing = picked(SD);
        break;
    }
    case SelectorKind::SelsynPawl: {
        // The advance carriage, running a slowdown distance ahead, comes to
        // each floor-stop unit in turn; if its pawl relay is in by then, the
        // pawl catches the unit's lug and holds the carriage at that floor.
        const Role pawl = dir > 0 ? UPL : DPL;
        if (!run) {
            m_engaged = false;
            if ((stopped && dir == 0) || inspecting)
                m_advancer = floor;
            coil(UPL, false);
            coil(DPL, false);
            coil(AM, false);
        } else {
            if (!m_wasRunning) {
                m_engaged = false;
                m_advancer = nextFloor(m_carriage, dir);
            }
            if (!m_engaged && dir * (m_carriage - m_advancer * H) >= 0) {
                const bool terminal = m_advancer == 0 || m_advancer == p.floors - 1;
                if (picked(pawl) || terminal) {
                    m_engaged = true;
                    m_carriage = m_advancer * H;
                } else {
                    m_advancer = std::clamp(m_advancer + dir, 0, p.floors - 1);
                }
            }
            coil(pawl, m_engaged || stopNeeded(m_advancer, dir));
            coil(pawl == UPL ? DPL : UPL, false);
            const double lead = std::clamp(position + dir * S, 0.0, topPosition());
            coil(AM, !m_engaged && std::abs(m_carriage - lead) > 0.01);
        }
        slowing = m_engaged;
        break;
    }
    case SelectorKind::HoistwayCams: {
        // A car-top switch reads a cam a slowdown distance short of each
        // floor; each cam it passes notches the floor relays on, and if the
        // floor ahead has a call the same switch drops the car to its slow
        // winding.
        if (!run) {
            // Standing, or on inspection, the floor relays notch along with
            // the car, one cam at a time.
            // Each notch waits for the last floor relay to pick up.
            if (((stopped && dir == 0) || inspecting) && m_advancer != floor
                && m_bank.picked(m_floorRelay[m_advancer]))
                m_advancer += m_advancer < floor ? 1 : -1;
        } else if (!picked(SD) && dir * (m_advancer * H - position) <= tolerance) {
            // Leaving a floor it stood level at, settled a little past it
            // the way it is going (as the backlash leaves an empty car above
            // the top landing), that floor is not still ahead: else at a
            // terminal the cams would stop the car before its brake lifts,
            // over and over.
            m_advancer = nextFloor(position, dir);
        }
        bool slow = false;
        if (run && !picked(SD) && passedSlowdown(m_advancer, dir)) {
            if (stopNeeded(m_advancer, dir))
                slow = true;
            else
                m_advancer = std::clamp(m_advancer + dir, 0, p.floors - 1);
        }
        coil(SD, run && (picked(SD) || slow));
        for (int f = 0; f < p.floors; ++f)
            m_bank.coil(m_floorRelay[f], f == m_advancer);
        slowing = picked(SD);
        break;
    }
    case SelectorKind::RelayLogic: {
        // A stepping switch on the controller stands for the car: a wiper
        // for each of its decks, on a ratchet that two magnets notch a
        // landing up (SNU) or down (SND), one contact for every landing. Its
        // floor deck picks up that landing's floor relay (1FL…), which
        // lights the position indicator; its stop deck connects that
        // landing's stop relays to the stopping relay.
        //
        // In the hoistway, a notching vane for each landing each way reaches
        // a little further out than the slowdown distance, and every one of
        // them is alike. As the car-top notching switch (UV going up, DV
        // going down) meets one, the stepper notches a landing on, and while
        // the switch is still on the vane a stop at the stepper's landing
        // may be taken up. The stop is made at the landing the vane belongs
        // to, wherever the stepper says that is: the slowdown begins at the
        // slowdown distance (or at once, for a stop taken up late on the
        // vane), and a leveling vane at the landing, read by the leveling
        // switches, stops the car level. A car adjusted to slow down over
        // more than a floor starts with the vanes of the floors just ahead
        // already behind it: the stepper notches past them as the car
        // starts, and may stop the car at any of them on a short run.
        //
        // Nothing tells the controller where the car really is. Should the
        // stepper miss a notch, or take one twice, it stays out of step: the
        // car stops at the wrong landings, answering the calls of the ones
        // the stepper names, until it comes to the top or bottom landing,
        // where a reset switch drives the stepper home. A car left standing
        // between landings with nowhere to go, or back from inspection,
        // can't trust its stepper at all: it runs down to the bottom landing
        // to have it reset.
        const double lead = notchingLead(), tail = notchingTail();
        const int top = p.floors - 1;
        // The stepper notches on normal and inspection runs alike; a relevel
        // stays inside the leveling vane. The notching circuit runs through
        // the direction preference, so a car stopping on its brake with its
        // direction switches out (the stop switch opened, say) still
        // notches for a vane it slides onto; one only creeping at a
        // landing, its run over, doesn't.
        const bool sliding = m_notchRun && dir == 0 && !m_landing && !stopped && preferred != 0
                             && sign(m_speed) == preferred;
        const int going = dir != 0 ? dir : sliding ? preferred : 0;
        const bool notching = going != 0 && !m_relevelRun;
        // The landing whose notching vane the car-top switch is on, this
        // way; -1 off the vanes.
        auto vaneAt = [&](int way) {
            for (int f = way > 0 ? 1 : 0; f < (way > 0 ? p.floors : top); ++f) {
                const double out = way * (f * H - position);
                if (out <= S + lead && out >= S - tail)
                    return f;
            }
            return -1;
        };

        // A run begins. From a landing, the car is bound for it until it
        // meets a vane, and on a normal run the stepper first notches past
        // the vanes already behind the car, as many as its slowdown distance
        // covers. From between landings, it is bound for the landing the
        // stepper last notched for, if the car is still short of it, or
        // else for the next landing it comes to.
        if (notching && !m_notchRun) {
            m_notches.clear();
            m_lastNotch = LastNotch::None;
            m_notchVane = -1;
            m_startWindow = false;
            if (std::abs(floorError) < p.levelingZone) {
                m_approach = floor;
                if (run) {
                    const int behind = std::max(0, int(std::floor((S - tail) / H - 1e-9)));
                    const int room = going > 0 ? top - m_advancer : m_advancer;
                    for (int j = 1; j <= std::min(behind, room); ++j)
                        m_notches.push_back({std::clamp(floor + going * j, 0, top), false});
                }
            } else if (going * (m_approach * H - position) > margin) {
                m_startWindow = true;
            } else {
                m_approach = nextFloor(position, going);
            }
        }
        m_notchRun = notching;
        if (!notching)
            m_notches.clear();

        // The stepper notches as each magnet's armature pulls in: for the
        // next notch the run owes it, as the pawl allows; or, at a terminal
        // landing, to be reset; or as a hand pulls it in.
        const bool upPull = picked(SNU) && !m_upMagnet;
        const bool downPull = picked(SND) && !m_downMagnet;
        const bool resetting = resetDue();
        m_upMagnet = picked(SNU);
        m_downMagnet = picked(SND);
        for (int way : {1, -1}) {
            if (!(way > 0 ? upPull : downPull))
                continue;
            const int before = m_advancer;
            const bool owed = notching && going == way && !m_notches.empty();
            int steps = 1;
            if (owed) {
                if (m_slipNext == 0 && m_group.breakdowns() && chance(0.15 * breakdownRate()))
                    m_slipNext = m_group.random(2) == 0 ? -1 : 1;
                if (m_slipNext != 0)
                    steps = m_slipNext > 0 ? 2 : 0;
                m_slipNext = 0;
            }
            m_advancer = std::clamp(m_advancer + way * steps, 0, top);
            if (owed) {
                // The notch for a landing: the car is bound for it now, and
                // the stepper should stand there.
                const Notch notch = m_notches.front();
                m_notches.erase(m_notches.begin());
                m_approach = notch.landing;
                m_stepError = m_advancer - notch.landing;
                m_lastNotch = notch.vane ? LastNotch::Vane : LastNotch::Start;
                m_notchVane = notch.vane ? notch.landing : -1;
            } else if (resetting) {
                m_stepError = m_advancer - (picked(UTR) ? top : 0);
            } else {
                m_stepError += m_advancer - before;
            }
        }

        // The notching switch on its vane picks up its relay while the car
        // runs its way, and the relay owes the stepper a notch for the vane,
        // unless a stop has opened the notching circuit. A car stopped on a
        // vane and started again has had its notch for it already: the
        // notch is remembered until the switch leaves the vane.
        coil(UV, notching && going > 0 && vaneAt(1) >= 0);
        coil(DV, notching && going < 0 && vaneAt(-1) >= 0);
        for (int way : {1, -1}) {
            const int vane = vaneAt(way);
            bool &met = way > 0 ? m_upVane : m_downVane;
            if (vane < 0) {
                met = false;
            } else if (!met && picked(way > 0 ? UV : DV) && notching && going == way && !picked(ST)) {
                m_notches.push_back({vane, true});
                met = true;
            }
        }
        const bool onVane = dir != 0 && picked(dir > 0 ? UV : DV);
        for (int f = 0; f < p.floors; ++f) {
            const bool car = m_bank.picked(m_carCall[f]) || f == m_seekFloor || (m_homeCall && f == 0);
            for (int way : {1, -1})
                m_bank.coil(stopRelay(f, way), !inspecting
                            && (car || (m_group.hallCall(f, way) && !m_group.answeredByOther(m_index, f, way))));
        }

        // A stop at the stepper's landing can be taken up while the car is
        // still short of the landing it is bound for: while the notching
        // switch is still on the vane it notched for; as the car starts,
        // for each landing the stepper notches past then; and starting
        // short of the landing the stepper last notched for (back to one it
        // ran past, say). The stepper's landing has a reason for a stop
        // if its stop relay is in, if nothing lies beyond it, or if it is
        // the terminal ahead; a car on its way to be reset takes none.
        const int s = m_advancer;
        const bool starting = m_runClock < 1.0;
        const bool shortOf = dir != 0 && dir * (m_approach * H - position) > margin;
        const bool window = run && shortOf
                            && ((m_lastNotch == LastNotch::Vane && onVane && vaneAt(dir) == m_notchVane)
                                || (starting && (m_lastNotch == LastNotch::Start
                                                 || (m_lastNotch == LastNotch::None && m_startWindow))));
        const bool reason = !picked(HR) && dir != 0
                            && ((dir > 0 ? s >= top : s <= 0) || m_bank.picked(stopRelay(s, dir))
                                || (m_landingFloor >= 0 && s == m_landingStep) || !callsBeyond(s * H, dir));
        // A stop opens the notching circuit at once, so the stepper stays at
        // the landing it found it for.
        const bool stop = window && reason;
        coil(ST, run && (picked(ST) || stop));
        if (stop || picked(ST))
            m_notches.clear();

        // The terminal slowdown switches, open within most of a slowdown
        // distance of the end of the hoistway: should the stepper not have
        // slowed the car for the terminal landing by then, they slow it for
        // the terminal landing, whatever the stepper says.
        coil(UTS, position < topPosition() - 0.8 * S);
        coil(DTS, position > 0.8 * S);
        const bool terminalSwitch = dir != 0 && !picked(dir > 0 ? UTS : DTS);
        // The reset switches, made with the car at the top or bottom
        // landing: with the car standing there, the magnets drive the
        // stepper home, each interrupting itself as it pulls in, and until
        // it is home the car neither starts nor answers a call. (Running,
        // the direction switches open the reset circuit, or it would undo
        // the first notch of a run from a terminal landing.)
        coil(UTR, position > topPosition() - p.levelingZone);
        coil(DTR, position < p.levelingZone);
        const bool resetUp = resetDue() && picked(UTR);
        const bool resetDown = resetDue() && picked(DTR);
        const bool owing = notching && !m_notches.empty() && !picked(ST) && !stop;
        coil(SNU, (resetUp || (owing && going > 0)) && !picked(SNU));
        coil(SND, (resetDown || (owing && going < 0)) && !picked(SND));
        // The homing relay, once the car has been sent to have its stepper
        // reset, holds itself in until the bottom reset switch has done it.
        if (picked(HR) || (picked(DTR) && m_advancer == 0))
            m_homingWanted = false;
        coil(HR, !inspecting && (picked(HR) || m_homingWanted) && !(picked(DTR) && m_advancer == 0));

        // The stop is made at the landing the car is bound for; past its
        // terminal slowdown switch, at the terminal landing, unless the
        // stepper has taken a stop (as it still may, starting inside the
        // switch's reach).
        target = run && terminalSwitch && !picked(ST) ? (dir > 0 ? top : 0) : m_approach;
        believed = m_advancer;
        coil(SD, run && (picked(SD) || (picked(ST) && passedSlowdown(target, dir)) || terminalSwitch));
        // The slowdown steps, each sealed in once its vane is passed.
        const double toGo = dir * (target * H - position);
        auto step = [&](Role relay, double fraction) {
            coil(relay, run && picked(SD) && (picked(relay) || toGo < fraction * S));
        };
        step(SV4, 0.88);
        step(SV3, 0.75);
        step(SV2, 0.62);
        step(SV1, 0.50);
        for (int f = 0; f < p.floors; ++f)
            m_bank.coil(m_floorRelay[f], f == m_advancer);
        // Standing level at a landing, the stepper is in step with the car
        // or it isn't.
        if (stopped && dir == 0 && atFloor)
            m_stepError = m_advancer - floor;
        slowing = picked(SD);
        break;
    }
    }
    m_wasRunning = run;
    m_slowing = run && slowing;
    if (m_slowing && !wasSlowing && !(has(HR) && picked(HR)))
        m_lantern = lanternFor(believed, dir);

    // Releveling: standing in the leveling zone but off the sill by more than
    // the threshold, as when the ropes stretch under people stepping in.
    const bool releveling = picked(RL);
    if (has(RL)) {
        const bool settled = !run && !inspecting && std::abs(floorError) < p.levelingZone && picked(SAF)
                             && !m_landing && (stopped || releveling || m_brakeSlip > 0)
                             // Doors shut with a direction chosen, the run itself takes the car,
                             // unless the doors are waiting to open here, or the car ran past
                             // the floor it was stopping for and is coming back to it.
                             && !(m_door <= 0 && (picked(UP) || picked(DP)) && !m_openRequest && m_landingFloor < 0);
        coil(RL, settled && std::abs(floorError) > (releveling ? DeadZone : RelevelThreshold));
    }

    // Leveling inductors on the car top, energised once slowing for a stop
    // (or releveling); the iron plate at the landing opens them inside the
    // dead zone.
    if (has(LU)) {
        const double error = releveling ? floorError : target * H - position;
        const bool armed = (slowing && run) || releveling;
        coil(LU, armed && error > DeadZone && error < p.levelingZone);
        coil(LD, armed && error < -DeadZone && error > -p.levelingZone);
    }

    // Direction switches. A run starts only with the safety string, the
    // generator, and a closed and locked door; once in, the switch holds
    // itself in until the stopping vane (or the safety string) lets go. A
    // relevel runs on a leveling inductor alone, doors open or not. On
    // inspection the switches follow the car-top buttons and nothing else,
    // and may back the car off a final limit.
    const bool doorsProven = picked(GS) && picked(DL);
    const double targetError = target * H - position;
    const bool stopNow = run && slowing && dir * targetError < stopLead();
    if (stopNow && !m_landing) {
        m_landing = true;
        m_arrival = dir;
        m_landingFloor = target;
        m_landingStep = believed;
    }
    // Run past that floor but still in its leveling zone, the car is brought
    // back by releveling rather than a run.
    const bool relevelsBack = m_landingFloor >= 0 && has(RL)
                              && std::abs(m_landingFloor * H - position) < p.levelingZone;
    if (run && !m_landing)
        m_arrival = 0;
    auto direction = [&](Role relay, Role preference, Role leveling, Role other, int way) {
        if (inspecting) {
            const bool away = (position < -FinalLimit && way > 0) || (position > topPosition() + FinalLimit && way < 0);
            return chain && (picked(SAF) || away) && ready && doorsProven && m_inspectionRun == way
                   && !picked(other);
        }
        if (picked(relay)) {
            if (m_relevelRun)
                return picked(SAF) && ready && releveling && picked(leveling);
            return picked(SAF) && ready && doorsProven && !stopNow;
        }
        const bool relevel = releveling && picked(leveling) && picked(SAF) && ready && !picked(other);
        // The all-relay car waits for its stepper to be reset, at a
        // terminal landing.
        const bool start = picked(SAF) && ready && doorsProven && picked(preference) && !picked(other)
                           && !m_openRequest && !m_landing && stopped && !releveling && !relevelsBack
                           && !resetDue();
        return relevel || start;
    };
    const bool upCoil = direction(U, UP, LU, D, 1);
    const bool downCoil = direction(D, DP, LD, U, -1);
    if (dir == 0)
        m_relevelRun = releveling && !inspecting && (upCoil || downCoil);
    coil(U, upCoil);
    coil(D, downCoil);

    // The brake contactor lifts the brake whenever a direction switch is in.
    coil(BK, picked(U) || picked(D));
    // Accelerating contactors, each timed by its dashpot after the one before.
    // Slowing, they drop in turn as the crosshead's slowdown contacts on the
    // floor bar open: the first at the slowdown point, the others nearer the
    // floor, so the generator field comes down in the steps it went up in.
    const double toGo = dir * targetError;
    // The dashpots are set for the acceleration: the three steps, with the
    // field's own lag, spread over the time it takes to reach full speed at
    // that average rate.
    if (has(A1)) {
        const double ramp = 0.8 * m_speedRated / m_ride.acceleration;
        const double scale = std::max(0.15, (ramp - 1.14 * fieldTimeConstant() + 0.1) / 2.1);
        // Five contactors share the same time to full speed as three.
        const std::array<double, 5> times = has(A5) ? std::array<double, 5>{0.34, 0.38, 0.42, 0.46, 0.50}
                                                    : std::array<double, 5>{0.60, 0.70, 0.80, 0, 0};
        const std::array<Role, 5> steps{A1, A2, A3, A4, A5};
        for (int i = 0; i < 5; ++i)
            if (has(steps[i]))
                m_bank.relays()[m_role[steps[i]]].pickup = times[i] * scale;
    }
    coil(RUN, picked(U) || picked(D));
    coil(BKX, picked(BK));
    coil(HS, run && picked(RUN) && !slowing);
    if (has(A5)) {
        // The all-relay controller's slowdown step relays drop them.
        coil(A1, run && picked(BK) && !picked(SV1));
        coil(A2, run && picked(A1) && !picked(SV2));
        coil(A3, run && picked(A2) && !picked(SV3));
        coil(A4, run && picked(A3) && !picked(SV4));
        coil(A5, run && picked(A4) && picked(HS));
    } else {
        coil(A1, run && picked(BK) && !(slowing && toGo < 0.50 * S));
        coil(A2, run && picked(A1) && !(slowing && toGo < 0.75 * S));
        coil(A3, run && picked(A2) && !slowing);
    }
    // The two-speed motor's winding contactors, interlocked. On inspection
    // the car runs on its slow winding.
    coil(FW, run && !picked(SD) && !picked(SW));
    coil(SW, ((run && picked(SD)) || (inspecting && dir != 0)) && !picked(FW));

    // Doors: open on a request at a landing, dwell on the timer (held while
    // people cross the sill), then close. Opening a door opens the gate
    // switch and so the run circuit. Put on inspection, the car closes its
    // doors and keeps them closed.
    if (inspecting && m_door > 0)
        m_closeRequest = true;
    if (m_openRequest && m_door >= 1)
        m_openRequest = false;
    // The door open circuit runs through the door zone switch: a car that
    // has crept out of the zone (its fuses out, say) forgets the request,
    // or it would never start again.
    const double reach = p.levelingZone > 0 ? p.levelingZone : tolerance;
    m_outOfZone = m_openRequest && m_door < 1 && std::abs(floorError) > reach && stopped && dir == 0 ? m_outOfZone + dt : 0;
    if (m_outOfZone > 3) {
        m_openRequest = false;
        m_outOfZone = 0;
    }
    if (m_closeRequest && m_door <= 0)
        m_closeRequest = false;
    // The door zone relay: the car is within a landing's leveling zone,
    // where its doors may open.
    coil(DZ, std::abs(floorError) < p.levelingZone);
    coil(DO, m_openRequest && m_door < 1 && !run && !inspecting && std::abs(m_speed) < 0.1 && atFloor
                 && (!has(DZ) || picked(DZ)));
    coil(DOL, m_door >= 1);
    coil(PE, m_door > 0 && (m_alighting > 0 || m_boarding > 0));
    m_bank.relays()[m_role[DT]].pickup = m_dwell;
    // Doors shut but the lock contact not making: after a few seconds the
    // doors reopen, to wipe the contacts and try again.
    if (m_door <= 0 && picked(GS) && !picked(DL) && (picked(UP) || picked(DP)) && !inspecting && atFloor)
        m_lockWait += dt;
    else
        m_lockWait = 0;
    if (m_lockWait > 8) {
        m_lockWait = 0;
        m_openRequest = true;
        m_closeRequest = false;
    }
    if (has(PE))
        coil(DT, picked(DOL) && !m_openRequest && !picked(PE));
    else
        coil(DT, m_door >= 1 && !m_openRequest && m_alighting == 0 && m_boarding == 0);
    // Left part open with nothing to open them (the fuses gone as they
    // moved, say), the doors close.
    coil(DC, (picked(DT) || picked(DC) || m_closeRequest || (m_door < 1 && !picked(DO))) && m_door > 0
                 && !m_openRequest);
    // The hall lantern goes out as the doors finish closing; a car still
    // coming back to the floor it stopped for keeps it lit.
    if (m_door <= 0 && !m_openRequest && !picked(DO) && !m_slowing && !m_landing && m_landingFloor < 0)
        m_lantern = 0;
    // The all-relay controller lights each landing's lanterns through a
    // relay of their own, at the landing its stepper stands at.
    if (p.selector == SelectorKind::RelayLogic) {
        const int lit = m_advancer;
        for (int f = 0; f < p.floors; ++f) {
            m_bank.coil(m_upLantern[f], m_lantern > 0 && f == lit);
            m_bank.coil(m_downLantern[f], m_lantern < 0 && f == lit);
        }
    }
}

// Group

Group::Group() : m_random(1955) { configure(0, 1); }

void Group::configure(int profile, int cars) {
    const int index = std::clamp(profile, 0, int(profiles().size()) - 1);
    // A different machine comes as it was built: its own speed and floors.
    if (index != m_profileIndex || m_speed <= 0) {
        m_profile = profiles()[index];
        m_speed = m_profile.contractSpeed;
        m_ride = m_profile.ride;
    }
    m_profileIndex = index;
    m_carCount = std::clamp(cars, 1, 2);
    reset();
}

int Elevator::indicatorFloor() const {
    const Profile &p = m_profile;
    if (p.selector == SelectorKind::HoistwayCams || p.selector == SelectorKind::RelayLogic)
        return m_advancer;
    return std::clamp(int(std::lround(m_carriage / p.floorHeight)), 0, p.floors - 1);
}

void Group::setFloors(int floors) {
    m_profile.floors = std::clamp(floors, MinFloors, MaxFloors);
    reset();
}

void Group::setRide(Ride ride) {
    for (auto &car : m_cars)
        car->setRide(ride);
    // What the cars will take, clamped as they clamp it.
    m_ride = {std::clamp(ride.acceleration, MinRate, MaxRate), std::clamp(ride.deceleration, MinRate, MaxRate),
              std::clamp(ride.jerk, MinJerk, MaxJerk)};
}

void Group::setRatedSpeed(double v) {
    const Profile &p = profile();
    m_speed = std::clamp(v, p.minSpeed, p.maxSpeed);
    for (auto &car : m_cars)
        car->setRatedSpeed(m_speed);
}

void Group::reset() {
    const Profile &p = profile();
    m_time = 0;
    m_events.clear();
    m_bank.clear();
    m_hallUp.fill(-1);
    m_hallDown.fill(-1);
    m_park = {-1, -1};
    m_service = {-1, -1};
    for (auto &car : m_assign)
        for (auto &floor : car)
            floor = {-1, -1};
    for (auto &floor : m_given)
        floor = {-1, -1};
    m_hallTimer = -1;
    m_timedOut = false;
    for (int f = 0; f < p.floors - 1; ++f) {
        m_hallUp[f] = m_bank.add(std::to_string(f + 1) + "U", Calls, 0.025, 0.035, f);
        m_bank.relays()[m_hallUp[f]].direction = 1;
    }
    for (int f = 1; f < p.floors; ++f) {
        m_hallDown[f] = m_bank.add(std::to_string(f + 1) + "D", Calls, 0.025, 0.035, f);
        m_bank.relays()[m_hallDown[f]].direction = -1;
    }
    if (m_carCount == 2) {
        // The dispatcher of a duplex. Its in-service relays tell it which
        // cars it may give calls to; the parking relays mark the car at the
        // lobby, which leaves hall calls to the other (the free car); the
        // hall call timer sends the parked car out too when calls have
        // waited; and for each hall call, a relay per car records which car
        // the dispatcher has given it to.
        m_service[0] = m_bank.add("ISA", Supervisory, 0.10, 0.05);
        m_service[1] = m_bank.add("ISB", Supervisory, 0.10, 0.05);
        m_park[0] = m_bank.add("PA", Supervisory, 0.5, 0.1);
        m_park[1] = m_bank.add("PB", Supervisory, 0.5, 0.1);
        m_hallTimer = m_bank.add("HT", Supervisory, 20.0, 0.05);
        for (int c = 0; c < 2; ++c) {
            for (int f = 0; f < p.floors; ++f) {
                for (int k = 0; k < 2; ++k) {
                    if ((k == 0 ? m_hallUp[f] : m_hallDown[f]) < 0)
                        continue;
                    const std::string name = std::string(1, char('A' + c)) + std::to_string(f + 1) + (k == 0 ? "U" : "D");
                    const int relay = m_bank.add(name, Dispatch, 0.05, 0.03, f);
                    m_bank.relays()[relay].car = c;
                    m_bank.relays()[relay].direction = k == 0 ? 1 : -1;
                    m_assign[c][f][k] = relay;
                }
            }
        }
    }
    m_latched.assign(m_bank.relays().size(), false);
    for (auto &floor : m_unpressed)
        floor = {false, false};
    for (auto &floor : m_waiting)
        floor = {0, 0};
    m_idleClock = {0, 0};
    m_random.seed(1955);
    m_nextArrival = 0;
    m_cars.clear();
    for (int n = 0; n < m_carCount; ++n) {
        m_cars.push_back(std::make_unique<Elevator>(p, *this, n));
        m_cars.back()->setRatedSpeed(m_speed);
        m_cars.back()->setRide(m_ride);
    }
}

void Group::advance(double dt) {
    while (dt > 1e-9) {
        const double h = std::min(dt, 0.001);
        m_time += h;
        for (std::size_t i = 0; i < m_latched.size(); ++i)
            if (m_bank.relays()[i].group == Calls)
                m_bank.coil(int(i), m_latched[i]);
        supervise(h);
        spawnPassengers();
        pressDeferred();
        for (auto &car : m_cars)
            car->step(h, m_time, m_events);
        m_bank.update(h, m_time, 0, m_events);
        dt -= h;
    }
}

void Group::registerHallCall(int floor, int direction) {
    if (floor < 0 || floor >= profile().floors)
        return;
    const int relay = direction > 0 ? m_hallUp[floor] : m_hallDown[floor];
    if (relay >= 0)
        m_latched[relay] = true;
}

bool Group::hallPending(int floor, int direction) const {
    const int relay = direction > 0 ? m_hallUp[floor] : m_hallDown[floor];
    // The latch, not the relay: a relay released by the car takes its
    // dropout time to fall, and must not be answered twice meanwhile. One
    // held in by hand is answered every time.
    return relay >= 0 && (m_latched[relay] || m_bank.heldIn(relay));
}

void Group::cancelHallCall(int floor, int direction) {
    const int relay = direction > 0 ? m_hallUp[floor] : m_hallDown[floor];
    if (relay >= 0)
        m_latched[relay] = false;
}

bool Group::anyHallCall() const {
    for (int f = 0; f < profile().floors; ++f)
        if (hallUp(f) || hallDown(f))
            return true;
    return false;
}

bool Group::parked(int car) const { return car < 2 && m_bank.picked(m_park[car]); }

int Group::assignRelay(int car, int floor, int direction) const {
    if (car < 0 || car > 1 || floor < 0 || floor >= MaxFloors)
        return -1;
    return m_assign[car][floor][direction > 0 ? 0 : 1];
}

bool Group::assigned(int car, int floor, int direction) const {
    if (m_cars.size() < 2)
        return true;
    return m_bank.picked(assignRelay(car, floor, direction));
}

bool Group::answeredByOther(int car, int floor, int direction, bool coming) const {
    for (int c = 0; c < int(m_cars.size()); ++c)
        if (c != car && (!coming || m_cars[c]->direction() != 0) && m_cars[c]->willAnswer(floor, direction))
            return true;
    return false;
}

// About how long, in seconds, this car would take to reach this hall call:
// straight there if it is free or already on its way the right way, or by
// way of the farthest call it must answer first if not; and a few seconds for
// each stop it makes on the way.
double Group::cost(int car, int floor, int direction) const {
    const Elevator &e = *m_cars[car];
    const double v = e.ratedSpeed();
    const double y = floor * profile().floorHeight;
    const double here = e.reportedPosition();
    const int way = e.preference();
    if (way == 0)
        return std::abs(y - here) / v + (e.door() > 0 ? 4 : 0);
    if (way == direction && way * (y - here) > e.slowdownDistance())
        return std::abs(y - here) / v + 6.0 * e.stopsAhead(way);
    const double far = e.farthestCall(way);
    return (std::abs(far - here) + std::abs(far - y)) / v + 6.0 * e.stopsAhead(way) + 6.0;
}

// The dispatcher's decisions, made afresh only for a call nobody has: each
// call stays with the car it was given to until it is answered, or that car
// goes out of service, or the hall call timer runs out and the parked car is
// brought in.
void Group::dispatch() {
    const Profile &p = profile();
    const bool timer = m_bank.picked(m_hallTimer);
    // A call is held by a car already stopping for it, whoever it was given
    // to: the first car there takes it, and the other drops it. The hall call
    // timer frees every other call to be given again.
    auto bound = [&](int c, int f, int direction) { return c >= 0 && m_cars[c]->willAnswer(f, direction); };
    if (timer && !m_timedOut)
        for (int f = 0; f < MaxFloors; ++f)
            for (int k = 0; k < 2; ++k)
                if (f >= p.floors || !bound(m_given[f][k], f, k == 0 ? 1 : -1))
                    m_given[f][k] = -1;
    m_timedOut = timer;
    auto inService = [&](int c) { return m_bank.picked(m_service[c]); };
    for (int f = 0; f < p.floors; ++f) {
        for (int k = 0; k < 2; ++k) {
            const int direction = k == 0 ? 1 : -1;
            int &given = m_given[f][k];
            if (!hallPending(f, direction)) {
                given = -1;
            } else if (!bound(given, f, direction) && (bound(0, f, direction) || bound(1, f, direction))) {
                given = bound(0, f, direction) ? 0 : 1;
            } else if (given < 0 || !inService(given)) {
                given = -1;
                double best = 1e9;
                for (int c = 0; c < 2; ++c) {
                    const int other = 1 - c;
                    // The car parked at the lobby leaves calls elsewhere to
                    // the free car, while the free car can take them.
                    const bool held = parked(c) && f != 0 && !timer && inService(other) && !parked(other);
                    if (!inService(c) || held)
                        continue;
                    const double cost = this->cost(c, f, direction);
                    if (cost < best - 1e-6) {
                        best = cost;
                        given = c;
                    }
                }
            }
            for (int c = 0; c < 2; ++c)
                m_bank.coil(m_assign[c][f][k], given == c && hallPending(f, direction));
        }
    }
}

void Group::supervise(double dt) {
    if (m_cars.size() < 2)
        return;
    for (int c = 0; c < 2; ++c) {
        const Elevator &e = *m_cars[c];
        m_bank.coil(m_service[c], e.inService());
        const bool atLobby = std::abs(e.reportedPosition()) < 0.05 && e.direction() == 0 && !e.anyCarCall() && e.inService();
        // One car parks at a time; car A has the lobby when both are there.
        const bool otherHasIt = c == 1 && (m_bank.picked(m_park[0]) || m_bank.coilOn(m_park[0]));
        m_bank.coil(m_park[c], atLobby && !otherHasIt);
    }
    // The hall call timer runs while a car is parked and hall calls wait.
    bool waiting = false;
    for (int f = 0; f < profile().floors && !waiting; ++f)
        waiting = hallPending(f, 1) || hallPending(f, -1);
    m_bank.coil(m_hallTimer, waiting && (parked(0) || parked(1)));
    dispatch();

    // With no car at the lobby, the first car to stand idle a while goes home.
    const bool lobbyKept = parked(0) || parked(1) || m_cars[0]->homeCall() || m_cars[1]->homeCall();
    for (int c = 0; c < 2; ++c) {
        Elevator &e = *m_cars[c];
        if (lobbyKept || !e.idle() || e.reportedFloor() == 0 || !e.inService()) {
            m_idleClock[c] = 0;
            continue;
        }
        m_idleClock[c] += dt;
        if (m_idleClock[c] > 6.0) {
            e.setHomeCall(true);
            m_idleClock[c] = 0;
            break;
        }
    }
    // A car still standing with a home call gives it up once the other parks.
    for (int c = 0; c < 2; ++c)
        if (m_cars[c]->homeCall() && parked(1 - c) && !m_cars[c]->normalRun())
            m_cars[c]->setHomeCall(false);
}

// People arrive at the landings at random and press the hall buttons: half
// at the lobby going up, most of the rest going down.
void Group::spawnPassengers() {
    if (!m_passengers)
        return;
    const Profile &p = profile();
    const double mean = m_cars.size() > 1 ? 8.0 : 14.0;
    if (m_nextArrival <= 0 || m_nextArrival < m_time - mean * 10) {
        m_nextArrival = m_time + std::exponential_distribution<double>(1.0 / mean)(m_random);
        return;
    }
    if (m_time < m_nextArrival)
        return;
    m_nextArrival = m_time + std::exponential_distribution<double>(1.0 / mean)(m_random);
    int floor = 0;
    int direction = 1;
    if (random(2) == 1) {
        floor = 1 + random(p.floors - 1);
        direction = floor == p.floors - 1 || random(10) < 7 ? -1 : 1;
    }
    m_waiting[floor][direction > 0 ? 0 : 1]++;
    // Someone arriving to find a full car standing at the landing waits for
    // the next, as those it turned away do.
    for (const auto &car : m_cars) {
        if (car->standingInService(floor) && !car->roomAboard()) {
            m_unpressed[floor][direction > 0 ? 0 : 1] = true;
            return;
        }
    }
    registerHallCall(floor, direction);
}

int Group::takeWaiting(int floor, int direction) {
    int &count = m_waiting[floor][direction > 0 ? 0 : 1];
    // Somebody pressed the button, even if no arrival was counted.
    const int n = std::max(1, count);
    count = 0;
    return n;
}

// Turned away by a full car, people wait for the next one. They don't press
// the button again while the full car still stands there, or its doors would
// open for them again and again and it would never leave.
void Group::returnWaiting(int floor, int direction) {
    m_waiting[floor][direction > 0 ? 0 : 1]++;
    m_unpressed[floor][direction > 0 ? 0 : 1] = true;
}

void Group::deferWaiting(int floor, int direction) {
    if (m_waiting[floor][direction > 0 ? 0 : 1] > 0)
        m_unpressed[floor][direction > 0 ? 0 : 1] = true;
}

void Group::pressDeferred() {
    for (int f = 0; f < profile().floors; ++f) {
        for (int d = 0; d < 2; ++d) {
            if (!m_unpressed[f][d])
                continue;
            bool blocked = false;
            for (const auto &car : m_cars)
                blocked = blocked || car->standingInService(f);
            if (!blocked) {
                m_unpressed[f][d] = false;
                if (m_waiting[f][d] > 0)
                    registerHallCall(f, d == 0 ? 1 : -1);
            }
        }
    }
}

bool Elevator::standingInService(int floor) const {
    const int at = m_profile.selector == SelectorKind::RelayLogic ? m_advancer : nearestFloor();
    return direction() == 0 && std::abs(m_speed) < 0.01 && at == floor && !m_fusesBlown && picked(SAF)
           && !picked(INS);
}

int Group::random(int below) {
    return below <= 1 ? 0 : std::uniform_int_distribution<int>(0, below - 1)(m_random);
}

int Group::randomDestination(int floor, int direction) {
    const int floors = profile().floors;
    if (direction > 0 && floor < floors - 1)
        return floor + 1 + random(floors - 1 - floor);
    if (direction < 0 && floor > 0)
        return random(floor);
    // Either way: any other floor.
    const int other = random(floors - 1);
    return other >= floor ? other + 1 : other;
}

bool Group::quiescent() const {
    if (m_passengers || m_bank.moving())
        return false;
    for (std::size_t i = 0; i < m_latched.size(); ++i)
        if (m_bank.relays()[i].group == Calls && !m_bank.relays()[i].forced
            && m_latched[i] != m_bank.relays()[i].picked)
            return false;
    for (const auto &car : m_cars)
        if (!car->quiescent())
            return false;
    return true;
}

std::vector<RelayEvent> Group::takeEvents() {
    std::vector<RelayEvent> events;
    events.swap(m_events);
    return events;
}
