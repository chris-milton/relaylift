#include "elevator.h"

#include <cmath>

namespace {

constexpr double DeadZone = 0.006;          // the leveling inductors' band
constexpr double RelevelThreshold = 0.010;  // how far off the sill before releveling
constexpr double PatternAcceleration = 1.0; // m/s², the pattern generator's ramp
constexpr double PatternFloor = 0.234;      // m, where the slowdown pattern meets leveling
constexpr double RopeCompliance = 2.6e-8;   // m of stretch per newton per metre of rope

double sign(double v) { return v > 0 ? 1 : v < 0 ? -1 : 0; }

} // namespace

// The machines. Speeds and distances are those of their era: Otis's
// tape-driven selector with a stepped Ward-Leonard drive at 350 ft/min;
// Westinghouse's self-synchronous selector of the early 1960s (Savage, US
// patent 3,160,232) on a regulated generator at 500 ft/min; and the plain
// two-speed AC car of a small building at 150 ft/min, slowed and stopped by
// cams in the hoistway, with no leveling but what the slow winding gives.
const std::vector<Profile> &profiles() {
    static const std::vector<Profile> list = {
        {"otis", DriveKind::WardLeonard, SelectorKind::TapeAdvancer, 8, 3.66, 1.78, 2.40, 0.30, 0.0115, 1360,
         1600, 0.45, 0.03, 2.5, true},
        {"westinghouse", DriveKind::Pattern, SelectorKind::SelsynPawl, 10, 3.66, 2.54, 3.60, 0.30, 0.0170, 1590,
         1900, 0.45, 0.01, 2.5, true},
        {"ac", DriveKind::AcTwoSpeed, SelectorKind::HoistwayCams, 6, 3.05, 0.76, 0.90, 0.0, 0.040, 1135, 1300,
         0.40, 0.06, 1.6, false},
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
    for (const auto &relay : m_relays)
        if (relay.coil != relay.picked)
            return true;
    return false;
}

void RelayBank::update(double dt, double time, int bank, std::vector<RelayEvent> &events) {
    for (std::size_t i = 0; i < m_relays.size(); ++i) {
        Relay &relay = m_relays[i];
        if (relay.coil == relay.picked) {
            relay.timer = 0;
            continue;
        }
        relay.timer += dt;
        if (relay.timer >= (relay.coil ? relay.pickup : relay.dropout)) {
            relay.picked = relay.coil;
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
    const Profile &p = m_profile;

    // Pickup and dropout times are those of the parts: a light relay closes in
    // a few tens of milliseconds, a heavy contactor slower, and the dashpot
    // timers much slower.
    auto add = [this](Role role, const char *name, RelayGroup group, double pickup, double dropout) {
        m_role[role] = m_bank.add(name, group, pickup, dropout);
    };
    add(SAF, "SAF", Safety, 0.03, 0.02);
    add(GS, "GS", Safety, 0.03, 0.02);
    add(DL, "DL", Safety, 0.25, 0.02);
    add(OL, "OL", Safety, 0.30, 0.30);
    add(LW, "LW", Safety, 0.50, 0.50);
    if (p.drive != DriveKind::AcTwoSpeed) {
        add(MG, "MG", Safety, 0.12, 0.10);
        add(GR, "GR", Safety, 0.05, 0.05);
    }
    add(UP, "UP", Drive, 0.04, 0.04);
    add(DP, "DP", Drive, 0.04, 0.04);
    add(U, "U", Drive, 0.08, 0.05);
    add(D, "D", Drive, 0.08, 0.05);
    add(BK, "BK", Drive, 0.18, 0.06);
    if (p.drive == DriveKind::WardLeonard) {
        add(A1, "1A", Drive, 0.60, 0.70);
        add(A2, "2A", Drive, 0.70, 0.40);
        add(A3, "3A", Drive, 0.80, 0.08);
    }
    if (p.drive == DriveKind::AcTwoSpeed) {
        add(FW, "F", Drive, 0.06, 0.04);
        add(SW, "S", Drive, 0.06, 0.04);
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
    for (int f = 0; f < p.floors; ++f)
        m_carCall[f] = m_bank.add(std::to_string(f + 1) + "C", Calls, 0.025, 0.035, f);
    if (p.selector == SelectorKind::HoistwayCams)
        for (int f = 0; f < p.floors; ++f)
            m_floorRelay[f] = m_bank.add(std::to_string(f + 1) + "FL", Selector, 0.03, 0.03, f);
    m_latched.assign(m_bank.relays().size(), false);

    // The car hangs at the bottom landing with its ropes stretched by its weight.
    m_stretch = staticStretch(0, 0);
    m_sheave = m_stretch;

    // The safety string and the gate are made up at rest: settle them so the
    // log starts quiet rather than with their pickup.
    evaluateCoils(0);
    m_bank.settle();
    evaluateCoils(0);
    m_bank.settle();
}

void Elevator::registerCarCall(int floor) {
    if (floor >= 0 && floor < m_profile.floors)
        m_latched[m_carCall[floor]] = true;
}

void Elevator::pressDoorOpen() {
    // The open button only works with the car standing at a landing.
    const double tolerance = m_profile.levelingZone > 0 ? 0.02 : 0.06;
    if (!normalRun() && std::abs(m_speed) < 0.1
        && std::abs(position() - nearestFloor() * m_profile.floorHeight) < tolerance) {
        m_openRequest = true;
        m_closeRequest = false;
    }
}

void Elevator::pressDoorClose() {
    if (m_door > 0 && !m_openRequest)
        m_closeRequest = true;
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
    return direction() == 0 && !anyCarCall() && !m_homeCall && m_door <= 0 && !m_openRequest;
}

bool Elevator::callAt(int floor, bool forIdle) const {
    if (m_bank.picked(m_carCall[floor]) || (m_homeCall && floor == 0))
        return true;
    // A full car bypasses hall calls.
    if (picked(LW))
        return false;
    for (int direction : {1, -1}) {
        if (m_group.hallCall(floor, direction) && (!forIdle || m_group.eligible(m_index, floor, direction)))
            return true;
    }
    return false;
}

bool Elevator::callsBeyond(double position, int direction, bool forIdle) const {
    for (int f = 0; f < m_profile.floors; ++f)
        if (direction * (f * m_profile.floorHeight - position) > 0.02 && callAt(f, forIdle))
            return true;
    return false;
}

// The selector's reason to stop the car at this floor: a car call, a hall
// call for the way the car is going, a call the other way with nothing beyond
// it, or the terminal landing.
bool Elevator::stopNeeded(int floor, int direction) const {
    if (floor <= 0 || floor >= m_profile.floors - 1)
        return true;
    if (m_bank.picked(m_carCall[floor]))
        return true;
    if (!picked(LW) && m_group.hallCall(floor, direction))
        return true;
    return !callsBeyond(floor * m_profile.floorHeight, direction, false);
}

bool Elevator::passedSlowdown(int floor, int direction) const {
    return direction * (position() - (floor * m_profile.floorHeight - direction * m_profile.slowdownDistance)) >= 0;
}

// Ropes stretch in proportion to their tension and to how much of them hangs
// between the sheave and the car, the more so as they wear.
double Elevator::staticStretch(double carPosition, double acceleration) const {
    const double length = topPosition() + 2 * m_profile.floorHeight - carPosition;
    const double tension = (m_profile.carMass + load()) * (Gravity + acceleration);
    return RopeCompliance * (1 + 2.5 * m_ropeWear) * length * tension;
}

bool Elevator::quiescent() const {
    if (m_openRequest || m_closeRequest || m_door > 0 || std::abs(m_speed) > 1e-6 || std::abs(m_field) > 1e-4
        || m_mgSpeed > 1e-4 || picked(MG) || m_homeCall || m_alighting || m_boarding)
        return false;
    if (std::abs(m_stretchRate) > 1e-5 || std::abs(m_stretch - staticStretch(position(), 0)) > 1e-5)
        return false;
    const double rest =
        m_profile.selector == SelectorKind::SelsynPawl ? position() : m_advancer * m_profile.floorHeight;
    if (std::abs(m_carriage - rest) > 1e-4)
        return false;
    // Worn ropes creeping over the sheave keep the car moving.
    if (m_ropeWear > 0.7 && std::abs(unbalance()) > 0.15)
        return false;
    if (m_bank.moving())
        return false;
    for (std::size_t i = 0; i < m_latched.size(); ++i)
        if (m_bank.relays()[i].group == Calls && m_latched[i] != m_bank.relays()[i].picked)
            return false;
    return true;
}

void Elevator::step(double dt, double time, std::vector<RelayEvent> &events) {
    physics(dt);
    answerAtFloor();
    passengersAtFloor(dt);
    evaluateCoils(dt);
    m_bank.update(dt, time, 1 + m_index, events);
}

void Elevator::physics(double dt) {
    const Profile &p = m_profile;
    const double vmax = p.contractSpeed;
    const double H = p.floorHeight;
    const int dir = direction();
    const double u = unbalance();

    // The motor-generator set runs up on its starter and coasts down slowly.
    if (has(MG)) {
        if (picked(MG))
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
            if (picked(A1))
                field = 0.35;
            if (picked(A2))
                field = 0.65;
            if (picked(A3))
                field = 1.0;
            if (leveling)
                field = 0.05;
            if (m_relevelRun)
                field = 0.04;
            target = dir * field;
        }
        m_field += (target - m_field) * (1 - std::exp(-dt / 0.35));
        motorTarget = generatorVoltage() * vmax - p.droop * vmax * u;
        break;
    }
    case DriveKind::Pattern: {
        // A pattern generator ramps the speed up at a steady rate; once the
        // stop pawl holds the advance carriage, the gap closing between it
        // and the synchronous carriage brings the pattern down for a steady
        // deceleration. The regulator holds the generator to the pattern
        // tightly, so the load hardly changes the speed.
        double target = 0;
        if (dir != 0 && picked(GR)) {
            if (m_relevelRun) {
                m_pattern = 0.04;
            } else if (!picked(BK)) {
                m_pattern = 0;
            } else if (!m_engaged) {
                m_pattern = std::min(1.0, m_pattern + dt * PatternAcceleration / vmax);
            } else {
                const double deceleration = vmax * vmax / (2 * (p.slowdownDistance - PatternFloor));
                // Anticipates the lag of the field and the motor.
                const double gap = dir * (m_advancer * H - position()) - std::abs(m_speed) * 0.3;
                const double pattern = std::sqrt(2 * deceleration * std::max(0.0, gap - PatternFloor)) / vmax;
                m_pattern = std::max(0.10, std::min(m_pattern, pattern));
            }
            target = dir * (leveling && !m_relevelRun ? 0.05 : m_pattern);
        } else {
            m_pattern = 0;
        }
        m_field += (target - m_field) * (1 - std::exp(-dt / 0.12));
        motorTarget = generatorVoltage() * vmax - p.droop * vmax * u;
        break;
    }
    case DriveKind::AcTwoSpeed:
        // The fast winding starts the car with a jolt; the slow winding, a
        // quarter of the speed, brakes it regeneratively before the stop.
        if (dir != 0 && picked(FW)) {
            motorTarget = dir * vmax - p.droop * vmax * u;
            motorLag = 0.45;
            m_field = dir;
        } else if (dir != 0 && picked(SW)) {
            motorTarget = dir * vmax / 4 - p.droop * vmax * u * 0.5;
            motorLag = 0.3;
            m_field = dir * 0.25;
        } else {
            torque = false;
            m_field = 0;
        }
        break;
    }

    const double before = m_speed;
    if (picked(BK)) {
        if (torque)
            m_speed += (motorTarget - m_speed) * (1 - std::exp(-dt / motorLag));
        else
            m_speed -= u * Gravity * 0.3 * dt; // between windings, the heavier side pulls
    } else {
        // The brake stops the sheave; harder lifting a heavy car, softer
        // lowering it, and hard with the safety string open.
        double deceleration = (picked(SAF) ? p.brake : p.brake * 1.6) + 1.5 * u * sign(m_speed);
        deceleration = std::max(0.4, deceleration) * dt;
        m_speed = std::abs(m_speed) <= deceleration ? 0 : m_speed - std::copysign(deceleration, m_speed);
    }
    if (dt > 0)
        m_accel += ((m_speed - before) / dt - m_accel) * (1 - std::exp(-dt / 0.05));
    m_sheave += m_speed * dt;

    // Worn ropes in worn grooves lose traction: with the brake set, an
    // unbalanced car creeps as the ropes slide over the sheave.
    if (!picked(BK) && m_ropeWear > 0.7 && std::abs(u) > 0.15)
        m_sheave -= sign(u) * (m_ropeWear - 0.7) / 0.3 * 0.004 * dt;

    // The car bounces on its ropes, the more slowly and longer as they wear.
    const double omega = 2 * M_PI * 1.6 / std::sqrt(1 + 1.5 * m_ropeWear);
    const double zeta = 0.12 * (1 - 0.4 * m_ropeWear);
    m_stretchRate += (omega * omega * (staticStretch(position(), m_accel) - m_stretch)
                      - 2 * zeta * omega * m_stretchRate) * dt;
    m_stretch += m_stretchRate * dt;

    if (position() < -0.15 || position() > topPosition() + 0.15) {
        // Onto the buffers, past the final limit switch.
        m_overtravel = true;
        m_sheave = std::clamp(position(), -0.15, topPosition() + 0.15) + m_stretch;
        m_speed = 0;
    }

    // The door operator runs open on DO and closed on DC.
    if (picked(DO))
        m_door = std::min(1.0, m_door + dt / 1.8);
    else if (picked(DC))
        m_door = std::max(0.0, m_door - dt / 2.4);

    // The selector's moving parts.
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
        const double lead = std::clamp(position() + dir * p.slowdownDistance, 0.0, topPosition());
        double target = m_carriage;
        double rate = 0;
        if (m_engaged) {
            m_carriage = m_advancer * H;
        } else if (normalRun()) {
            if (picked(AM)) {
                target = lead;
                rate = 8.0;
            } else {
                m_carriage = lead;
            }
        } else {
            target = position();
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
        m_carriage = m_advancer * H;
        break;
    }
}

// With the car standing at a landing, answer what is registered there: the car
// call, and the hall call for the way the car will leave. The release coil of
// each call relay drops its latch.
void Elevator::answerAtFloor() {
    if (direction() != 0 || std::abs(m_speed) > 0.001)
        return;
    // The stop is over once the car stands, at the sill or not.
    const bool landing = m_landing;
    m_landing = false;
    const int floor = nearestFloor();
    const double tolerance = m_profile.levelingZone > 0 ? 0.02 : 0.06;
    if (std::abs(position() - floor * m_profile.floorHeight) > tolerance)
        return;
    if (m_homeCall && floor == 0)
        m_homeCall = false;

    // The car's direction preference decides which hall call it answers here.
    const int preference = picked(UP) ? 1 : picked(DP) ? -1 : 0;
    bool answered = false;
    bool carCall = false;
    const int call = m_carCall[floor];
    if (m_latched[call]) {
        m_latched[call] = false;
        answered = carCall = true;
    }
    int hall = 0;
    if (!picked(LW)) {
        if (m_group.hallPending(floor, 1) && preference >= 0)
            hall = 1;
        else if (m_group.hallPending(floor, -1) && preference <= 0)
            hall = -1;
    }
    if (hall != 0) {
        m_group.cancelHallCall(floor, hall);
        m_lantern = hall;
        answered = true;
        if (m_group.passengers()) {
            m_boarding += m_group.takeWaiting(floor, hall);
            m_boardDirection = hall;
        }
    }
    if (answered) {
        if (m_lantern == 0)
            m_lantern = preference;
        if (carCall)
            m_alighting = int(std::count(m_riders.begin(), m_riders.end(), floor));
        // A hall call holds the doors a little longer than a car call.
        m_dwell = hall != 0 && !carCall ? 4.0 : 3.0;
        m_openRequest = true;
        m_closeRequest = false;
    } else if (landing) {
        // Stopped with nothing registered here (a terminal landing, or home):
        // the doors stay shut.
        m_lantern = 0;
    }
}

// People step out, then in, one at a time while the doors stand open; each
// one in presses the button for their floor.
void Elevator::passengersAtFloor(double dt) {
    const int floor = nearestFloor();
    if (m_door >= 0.6 && !normalRun()) {
        m_boardingClock += dt;
        if (m_boardingClock >= 0.7) {
            m_boardingClock = 0;
            if (m_alighting > 0) {
                auto it = std::find(m_riders.begin(), m_riders.end(), floor);
                if (it != m_riders.end())
                    m_riders.erase(it);
                --m_alighting;
            } else if (m_boarding > 0 && !picked(OL)) {
                const int destination = m_group.randomDestination(floor, m_boardDirection);
                m_riders.push_back(destination);
                registerCarCall(destination);
                --m_boarding;
            }
        }
        // Overloaded, the last one in steps back out to wait for the next car.
        if (picked(OL) && m_group.passengers() && !m_riders.empty() && m_extraLoad < m_profile.capacity) {
            m_overloadClock += dt;
            if (m_overloadClock > 2.5) {
                m_overloadClock = 0;
                m_riders.pop_back();
                m_group.returnWaiting(floor, m_boardDirection != 0 ? m_boardDirection : 1);
            }
        } else {
            m_overloadClock = 0;
        }
    }
    if (m_door <= 0 && m_doorsWereOpen) {
        // Those still waiting when the doors shut wait for the next car.
        while (m_boarding > 0) {
            m_group.returnWaiting(floor, m_boardDirection != 0 ? m_boardDirection : 1);
            --m_boarding;
        }
        m_alighting = 0;
    }
    m_doorsWereOpen = m_door > 0;
}

void Elevator::evaluateCoils(double dt) {
    const Profile &p = m_profile;
    const double H = p.floorHeight;
    auto coil = [this](Role role, bool energised) { m_bank.coil(m_role[role], energised); };
    const int dir = direction();
    const bool run = normalRun();
    const bool stopped = std::abs(m_speed) < 0.001;
    const double position = this->position();
    const int floor = nearestFloor();
    const double floorError = floor * H - position;
    const double tolerance = p.levelingZone > 0 ? 0.02 : 0.06;
    const bool atFloor = std::abs(floorError) < tolerance;

    // Call registration: each call relay holds itself in until its release
    // coil (answerAtFloor) opens the stick circuit.
    for (int f = 0; f < p.floors; ++f)
        m_bank.coil(m_carCall[f], m_latched[m_carCall[f]]);

    // Safety string: car stop switch, final limits and governor in series.
    coil(SAF, m_stopSwitch && !m_overtravel);
    coil(GS, m_door <= 0.0005);
    // The interlocks prove the hoistway door locked a moment after it closes.
    coil(DL, picked(GS));
    // The load-weighing switches under the platform.
    coil(OL, load() > p.capacity);
    coil(LW, load() > 0.8 * p.capacity);

    // The MG set starts on demand and runs on for a while after the last trip.
    bool hallDemand = false;
    for (int f = 0; f < p.floors && !hallDemand; ++f)
        hallDemand = callAt(f, true);
    const bool demand = anyCarCall() || m_homeCall || hallDemand || dir != 0 || m_openRequest
                        || m_bank.coilOn(m_role[RL]);
    m_idle = demand ? 0 : m_idle + dt;
    if (has(MG)) {
        coil(MG, picked(SAF) && (demand || (picked(MG) && m_idle < 45.0)));
        coil(GR, picked(MG) && m_mgSpeed > 0.92);
    }
    const bool ready = has(MG) ? picked(GR) : true;

    // Direction preference: held while running, otherwise chosen from the
    // calls, keeping the way the car was going while there are calls ahead.
    if (run) {
        coil(UP, picked(UP));
        coil(DP, picked(DP));
    } else {
        const bool above = callsBeyond(position, 1, true);
        const bool below = callsBeyond(position, -1, true);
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

    // The floor selector: which floor the car is bound for next, and whether
    // it is slowing for it.
    bool slowing = false;
    auto nextAhead = [&](double from) {
        return std::clamp(dir > 0 ? int(std::floor(from / H + 0.01)) + 1 : int(std::ceil(from / H - 0.01)) - 1, 0,
                          p.floors - 1);
    };
    switch (p.selector) {
    case SelectorKind::TapeAdvancer: {
        // Standing, the advancer rests at the car's floor; running, it waits
        // at the next floor ahead the car could still stop at, and steps on
        // when the car passes that floor's slowdown point with no reason to
        // stop there.
        if (!run) {
            if (stopped && dir == 0)
                m_advancer = floor;
        } else if (!picked(ST) && dir * (m_advancer * H - position) <= 0.02) {
            m_advancer = nextAhead(position);
        }
        const bool arrived = std::abs(m_carriage - m_advancer * H) < 0.01 * H;
        const bool stopping = run && (picked(ST) || (arrived && stopNeeded(m_advancer, dir)));
        if (run && arrived && !stopping && passedSlowdown(m_advancer, dir))
            m_advancer += dir;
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
            if (stopped && dir == 0)
                m_advancer = floor;
            coil(UPL, false);
            coil(DPL, false);
            coil(AM, false);
        } else {
            if (!m_wasRunning) {
                m_engaged = false;
                m_advancer = nextAhead(m_carriage);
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
            const double lead = std::clamp(position + dir * p.slowdownDistance, 0.0, topPosition());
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
            if (stopped && dir == 0)
                m_advancer = floor;
        } else if (!picked(SD) && dir * (m_advancer * H - position) <= 0.02) {
            m_advancer = nextAhead(position);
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
    }
    m_wasRunning = run;

    // Releveling: standing in the leveling zone but off the sill by more than
    // the threshold, as when the ropes stretch under people stepping in.
    const bool releveling = picked(RL);
    if (has(RL)) {
        const bool settled = !run && std::abs(floorError) < p.levelingZone && picked(SAF) && !m_landing
                             && (stopped || releveling);
        coil(RL, settled && std::abs(floorError) > (releveling ? DeadZone : RelevelThreshold));
    }

    // Leveling inductors on the car top, energised once slowing for a stop
    // (or releveling); the iron plate at the landing opens them inside the
    // dead zone.
    if (has(LU)) {
        const double error = releveling ? floorError : m_advancer * H - position;
        const bool armed = slowing || releveling;
        coil(LU, armed && error > DeadZone && error < p.levelingZone);
        coil(LD, armed && error < -DeadZone && error > -p.levelingZone);
    }

    // Direction switches. A run starts only with the safety string, the
    // generator, and a closed and locked door; once in, the switch holds
    // itself in until the stopping vane (or the safety string) lets go. A
    // relevel runs on a leveling inductor alone, doors open or not.
    const bool doorsProven = picked(GS) && picked(DL);
    const double targetError = m_advancer * H - position;
    const bool stopNow = slowing && dir * targetError < p.stopLead;
    if (stopNow && run)
        m_landing = true;
    auto direction = [&](Role relay, Role preference, Role leveling, Role other) {
        if (picked(relay)) {
            if (m_relevelRun)
                return picked(SAF) && ready && releveling && picked(leveling);
            return picked(SAF) && ready && doorsProven && !stopNow;
        }
        const bool relevel = releveling && picked(leveling) && picked(SAF) && ready && !picked(other);
        const bool start = picked(SAF) && ready && doorsProven && picked(preference) && !picked(other)
                           && !m_openRequest && !m_landing && stopped && !picked(OL) && !releveling;
        return relevel || start;
    };
    const bool upCoil = direction(U, UP, LU, D);
    const bool downCoil = direction(D, DP, LD, U);
    if (dir == 0)
        m_relevelRun = releveling && (upCoil || downCoil);
    coil(U, upCoil);
    coil(D, downCoil);

    // The brake contactor lifts the brake whenever a direction switch is in.
    coil(BK, picked(U) || picked(D));
    // Accelerating contactors, each timed by its dashpot after the one before,
    // all dropped by the slowdown relay.
    coil(A1, run && picked(BK) && !picked(SD));
    coil(A2, run && picked(A1) && !picked(SD));
    coil(A3, run && picked(A2) && !picked(SD));
    // The two-speed motor's winding contactors, interlocked.
    coil(FW, run && !picked(SD) && !picked(SW));
    coil(SW, run && picked(SD) && !picked(FW));

    // Doors: open on a request at a landing, dwell on the timer (held while
    // people cross the sill, or the car is overloaded), then close. Opening a
    // door opens the gate switch and so the run circuit.
    if (m_openRequest && m_door >= 1)
        m_openRequest = false;
    if (m_closeRequest && m_door <= 0)
        m_closeRequest = false;
    coil(DO, m_openRequest && m_door < 1 && !run && std::abs(m_speed) < 0.1 && atFloor);
    m_bank.relays()[m_role[DT]].pickup = m_dwell;
    coil(DT, m_door >= 1 && !m_openRequest && !picked(OL) && m_alighting == 0 && m_boarding == 0);
    coil(DC, (picked(DT) || picked(DC) || m_closeRequest) && m_door > 0 && !m_openRequest && !picked(OL));
    // The hall lantern goes out as the doors finish closing.
    if (m_door <= 0 && !m_openRequest && !picked(DO))
        m_lantern = 0;
}

// Group

Group::Group() : m_random(1955) { configure(0, 1); }

void Group::configure(int profile, int cars) {
    m_profileIndex = std::clamp(profile, 0, int(profiles().size()) - 1);
    m_carCount = std::clamp(cars, 1, 2);
    reset();
}

void Group::reset() {
    const Profile &p = profile();
    m_time = 0;
    m_events.clear();
    m_bank.clear();
    m_hallUp.fill(-1);
    m_hallDown.fill(-1);
    m_park = {-1, -1};
    m_hallTimer = -1;
    for (int f = 0; f < p.floors - 1; ++f)
        m_hallUp[f] = m_bank.add(std::to_string(f + 1) + "U", Calls, 0.025, 0.035, f);
    for (int f = 1; f < p.floors; ++f)
        m_hallDown[f] = m_bank.add(std::to_string(f + 1) + "D", Calls, 0.025, 0.035, f);
    if (m_carCount == 2) {
        // The supervisory relays of a duplex: which car is parked at the
        // lobby, leaving hall calls to the other (the free car), and a timer
        // that sends it out too when calls have waited long.
        m_park[0] = m_bank.add("PA", Supervisory, 0.5, 0.1);
        m_park[1] = m_bank.add("PB", Supervisory, 0.5, 0.1);
        m_hallTimer = m_bank.add("HT", Supervisory, 12.0, 0.05);
    }
    m_latched.assign(m_bank.relays().size(), false);
    for (auto &floor : m_waiting)
        floor = {0, 0};
    m_idleClock = {0, 0};
    m_random.seed(1955);
    m_nextArrival = 0;
    m_cars.clear();
    for (int n = 0; n < m_carCount; ++n)
        m_cars.push_back(std::make_unique<Elevator>(p, *this, n));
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
    // dropout time to fall, and must not be answered twice meanwhile.
    return relay >= 0 && m_latched[relay];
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

bool Group::eligible(int car, int floor, int direction) const {
    if (m_cars.size() < 2)
        return true;
    const Profile &p = profile();
    auto available = [&](int c) {
        const Elevator &e = *m_cars[c];
        return e.stopSwitch() && !e.picked(Elevator::OL) && !e.picked(Elevator::LW);
    };
    // A car already running toward the call, the right way and with room to
    // stop, will take it on its way.
    for (int c = 0; c < int(m_cars.size()); ++c) {
        const Elevator &e = *m_cars[c];
        if (c != car && e.normalRun() && e.direction() == direction
            && direction * (floor * p.floorHeight - e.position()) > p.slowdownDistance)
            return false;
    }
    // The car parked at the lobby leaves calls elsewhere to the free car,
    // unless the free car can't go or the calls have waited too long.
    auto held = [&](int c) {
        const int other = 1 - c;
        return parked(c) && floor != 0 && !m_bank.picked(m_hallTimer) && available(other) && !parked(other);
    };
    // Of the cars standing that could go, the nearest answers.
    int best = -1;
    double nearest = 1e9;
    for (int c = 0; c < int(m_cars.size()); ++c) {
        const Elevator &e = *m_cars[c];
        if (e.direction() != 0 || !available(c) || held(c))
            continue;
        const double distance = std::abs(floor * p.floorHeight - e.position());
        if (distance < nearest - 1e-6) {
            nearest = distance;
            best = c;
        }
    }
    return best == car;
}

void Group::supervise(double dt) {
    if (m_cars.size() < 2)
        return;
    for (int c = 0; c < 2; ++c) {
        const Elevator &e = *m_cars[c];
        const bool atLobby = std::abs(e.position()) < 0.05 && e.direction() == 0 && !e.anyCarCall();
        // One car parks at a time; car A has the lobby when both are there.
        const bool otherHasIt = c == 1 && (m_bank.picked(m_park[0]) || m_bank.coilOn(m_park[0]));
        m_bank.coil(m_park[c], atLobby && !otherHasIt);
    }
    // The timer runs while hall calls wait and the free car stands; once it
    // times out the parked car goes too.
    bool freeCarRunning = false;
    for (int c = 0; c < 2; ++c)
        freeCarRunning |= !parked(c) && m_cars[c]->normalRun();
    m_bank.coil(m_hallTimer, anyHallCall() && !freeCarRunning);

    // With no car at the lobby, the first car to stand idle a while goes home.
    const bool lobbyKept = parked(0) || parked(1) || m_cars[0]->homeCall() || m_cars[1]->homeCall();
    for (int c = 0; c < 2; ++c) {
        Elevator &e = *m_cars[c];
        if (lobbyKept || !e.idle() || e.nearestFloor() == 0 || !e.stopSwitch()) {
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
    registerHallCall(floor, direction);
}

int Group::takeWaiting(int floor, int direction) {
    int &count = m_waiting[floor][direction > 0 ? 0 : 1];
    // Somebody pressed the button, even if no arrival was counted.
    const int n = std::max(1, count);
    count = 0;
    return n;
}

void Group::returnWaiting(int floor, int direction) {
    m_waiting[floor][direction > 0 ? 0 : 1]++;
    registerHallCall(floor, direction);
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
        if (m_bank.relays()[i].group == Calls && m_latched[i] != m_bank.relays()[i].picked)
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
