#include "elevator.h"

#include <algorithm>
#include <cmath>

namespace {

constexpr double TopPosition = (Elevator::Floors - 1) * Elevator::FloorHeight;

} // namespace

Elevator::Elevator() { reset(); }

void Elevator::reset() {
    // Pickup and dropout times are those of the parts: a light relay closes in
    // a few tens of milliseconds, a heavy contactor slower, and the dashpot
    // timers on the accelerating contactors and the door dwell much slower.
    m_relays = {
        {"SAF", Safety, 0.03, 0.02},
        {"GS", Safety, 0.03, 0.02},
        {"DL", Safety, 0.25, 0.02},
        {"MG", Safety, 0.12, 0.10},
        {"GR", Safety, 0.05, 0.05},
        {"UP", Drive, 0.04, 0.04},
        {"DP", Drive, 0.04, 0.04},
        {"U", Drive, 0.08, 0.05},
        {"D", Drive, 0.08, 0.05},
        {"BK", Drive, 0.18, 0.06},
        {"1A", Drive, 0.60, 0.70},
        {"2A", Drive, 0.70, 0.40},
        {"3A", Drive, 0.80, 0.08},
        {"AM", Selector, 0.03, 0.03},
        {"ST", Selector, 0.04, 0.05},
        {"SD", Selector, 0.04, 0.05},
        {"LU", Selector, 0.03, 0.02},
        {"LD", Selector, 0.03, 0.02},
        {"DO", Doors, 0.06, 0.04},
        {"DT", Doors, 3.00, 0.03},
        {"DC", Doors, 0.06, 0.04},
    };
    auto add = [this](const std::string &name, int floor) {
        Relay relay{name, Calls, 0.025, 0.035};
        relay.floor = floor;
        m_relays.push_back(relay);
        return int(m_relays.size()) - 1;
    };
    for (int f = 0; f < Floors; ++f)
        m_carCall[f] = add(std::to_string(f + 1) + "C", f);
    for (int f = 0; f < Floors; ++f)
        m_hallUp[f] = f < Floors - 1 ? add(std::to_string(f + 1) + "U", f) : -1;
    for (int f = 0; f < Floors; ++f)
        m_hallDown[f] = f > 0 ? add(std::to_string(f + 1) + "D", f) : -1;
    m_latched.assign(m_relays.size(), false);
    m_events.clear();

    m_time = 0;
    m_position = 0;
    m_speed = 0;
    m_field = 0;
    m_mgSpeed = 0;
    m_door = 0;
    m_carriage = 0;
    m_advancer = 0;
    m_lantern = 0;
    m_idle = 0;
    m_dwell = 3.0;
    m_stopSwitch = true;
    m_openRequest = false;
    m_closeRequest = false;
    m_landing = false;
    m_overtravel = false;

    // The safety string and the gate are made up at rest: settle them so the
    // log starts quiet rather than with their pickup.
    evaluateCoils(0);
    for (auto &relay : m_relays)
        relay.picked = relay.coil;
    evaluateCoils(0);
    for (auto &relay : m_relays)
        relay.picked = relay.coil;
}

void Elevator::advance(double dt) {
    while (dt > 1e-9) {
        const double h = std::min(dt, 0.001);
        step(h);
        dt -= h;
    }
}

void Elevator::registerCarCall(int floor) {
    if (floor >= 0 && floor < Floors)
        m_latched[m_carCall[floor]] = true;
}

void Elevator::registerHallCall(int floor, int direction) {
    if (floor < 0 || floor >= Floors)
        return;
    const int relay = direction > 0 ? m_hallUp[floor] : m_hallDown[floor];
    if (relay >= 0)
        m_latched[relay] = true;
}

void Elevator::pressDoorOpen() {
    // The open button only works with the car standing at a landing.
    if (direction() == 0 && std::abs(m_speed) < 0.001
        && std::abs(m_position - nearestFloor() * FloorHeight) < 0.02) {
        m_openRequest = true;
        m_closeRequest = false;
    }
}

void Elevator::pressDoorClose() {
    if (m_door > 0 && !m_openRequest)
        m_closeRequest = true;
}

void Elevator::setStopSwitch(bool run) { m_stopSwitch = run; }

int Elevator::nearestFloor() const {
    return std::clamp(int(std::lround(m_position / FloorHeight)), 0, Floors - 1);
}

int Elevator::direction() const { return picked(U) ? 1 : picked(D) ? -1 : 0; }

bool Elevator::anyCall() const {
    for (int f = 0; f < Floors; ++f)
        if (callAt(f))
            return true;
    return false;
}

bool Elevator::callAt(int floor) const {
    return isCalled(m_carCall[floor]) || isCalled(m_hallUp[floor]) || isCalled(m_hallDown[floor]);
}

bool Elevator::callsBeyond(double position, int direction) const {
    for (int f = 0; f < Floors; ++f)
        if (direction * (f * FloorHeight - position) > 0.02 && callAt(f))
            return true;
    return false;
}

// The floor bar for this floor tells the advancer's brushes to stop the car:
// a car call, a hall call for the way the car is going, a call the other way
// with nothing beyond it, or the terminal landing.
bool Elevator::stopNeeded(int floor, int direction) const {
    if (floor <= 0 || floor >= Floors - 1)
        return true;
    if (isCalled(m_carCall[floor]))
        return true;
    if (isCalled(direction > 0 ? m_hallUp[floor] : m_hallDown[floor]))
        return true;
    return !callsBeyond(floor * FloorHeight, direction);
}

// The car crosshead's slowdown cam has reached this floor bar's slowdown contact.
bool Elevator::passedSlowdown(int floor, int direction) const {
    return direction * (m_position - (floor * FloorHeight - direction * SlowdownDistance)) >= 0;
}

bool Elevator::quiescent() const {
    if (anyCall() || m_openRequest || m_closeRequest || m_door > 0 || std::abs(m_speed) > 1e-6
        || std::abs(m_field) > 1e-4 || std::abs(m_carriage - m_advancer) > 1e-4)
        return false;
    // The MG set coasting down or still running on its idle timer.
    if (picked(MG) || m_mgSpeed > 1e-4)
        return false;
    for (std::size_t i = 0; i < m_relays.size(); ++i) {
        if (m_relays[i].coil != m_relays[i].picked)
            return false;
        if (m_relays[i].group == Calls && m_latched[i] != m_relays[i].picked)
            return false;
    }
    return true;
}

std::vector<Elevator::Event> Elevator::takeEvents() {
    std::vector<Event> events;
    events.swap(m_events);
    return events;
}

void Elevator::step(double dt) {
    m_time += dt;
    physics(dt);
    answerAtFloor();
    evaluateCoils(dt);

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
            m_events.push_back({m_time, int(i), relay.picked});
        }
    }
}

void Elevator::physics(double dt) {
    // The motor-generator set runs up on its starter and coasts down slowly.
    if (picked(MG))
        m_mgSpeed = std::min(1.0, m_mgSpeed + dt / 2.5);
    else
        m_mgSpeed = std::max(0.0, m_mgSpeed - dt / 8.0);

    // The direction switches feed the generator's separately excited field;
    // the accelerating contactors short out steps of its field resistance, and
    // the leveling inductors put extra resistance back. A field builds and
    // decays through its own inductance, which is what makes a Ward-Leonard
    // ride smooth.
    double target = 0;
    const int dir = direction();
    if (dir != 0 && picked(GR)) {
        double field = 0.14;
        if (picked(A1))
            field = 0.35;
        if (picked(A2))
            field = 0.65;
        if (picked(A3))
            field = 1.0;
        if (picked(LU) || picked(LD))
            field = 0.05;
        target = dir * field;
    }
    m_field += (target - m_field) * (1 - std::exp(-dt / 0.35));

    // With the brake lifted the hoist motor follows the generator's voltage
    // through the inertia of the car, counterweight and sheave; set, the brake
    // shoes stop the sheave.
    if (picked(BK)) {
        m_speed += (generatorVoltage() * ContractSpeed - m_speed) * (1 - std::exp(-dt / 0.25));
    } else {
        const double decel = (picked(SAF) ? 2.5 : 4.0) * dt;
        m_speed = std::abs(m_speed) <= decel ? 0 : m_speed - std::copysign(decel, m_speed);
    }
    m_position += m_speed * dt;
    if (m_position < -0.15 || m_position > TopPosition + 0.15) {
        // Onto the buffers, past the final limit switch.
        m_overtravel = true;
        m_position = std::clamp(m_position, -0.15, TopPosition + 0.15);
        m_speed = 0;
    }

    // The door operator runs open on DO and closed on DC.
    if (picked(DO))
        m_door = std::min(1.0, m_door + dt / 1.8);
    else if (picked(DC))
        m_door = std::max(0.0, m_door - dt / 2.4);

    // The advancer motor drives its carriage along the selector, floor bar to
    // floor bar; the selector is scaled down, so it does this quickly.
    if (picked(AM)) {
        const double move = dt * 3.0;
        const double gap = m_advancer - m_carriage;
        m_carriage = std::abs(gap) <= move ? m_advancer : m_carriage + std::copysign(move, gap);
    }
}

// With the car standing at a landing, answer what is registered there: the car
// call, and the hall call for the way the car will leave. The release coil of
// each call relay drops its latch.
void Elevator::answerAtFloor() {
    const bool landing = m_landing;
    if (direction() != 0 || std::abs(m_speed) > 0.001)
        return;
    const int floor = nearestFloor();
    if (std::abs(m_position - floor * FloorHeight) > 0.02)
        return;
    m_landing = false;

    // The car's direction preference decides which hall call it answers here.
    const int preference = picked(UP) ? 1 : picked(DP) ? -1 : 0;
    bool answered = false;
    if (isCalled(m_carCall[floor]) || m_latched[m_carCall[floor]]) {
        m_latched[m_carCall[floor]] = false;
        answered = true;
    }
    if (m_hallUp[floor] >= 0 && (isCalled(m_hallUp[floor]) || m_latched[m_hallUp[floor]]) && preference >= 0) {
        m_latched[m_hallUp[floor]] = false;
        m_lantern = 1;
        answered = true;
    } else if (m_hallDown[floor] >= 0 && (isCalled(m_hallDown[floor]) || m_latched[m_hallDown[floor]])
               && preference <= 0) {
        m_latched[m_hallDown[floor]] = false;
        m_lantern = -1;
        answered = true;
    }
    if (answered) {
        if (m_lantern == 0)
            m_lantern = preference;
        // A hall call holds the doors a little longer than a car call.
        m_dwell = m_lantern != 0 && !isCalled(m_carCall[floor]) ? 4.0 : 3.0;
        m_openRequest = true;
        m_closeRequest = false;
    } else if (landing) {
        // Stopped with nothing registered here (a terminal landing): the
        // doors stay shut.
        m_lantern = 0;
    }
}

void Elevator::evaluateCoils(double dt) {
    auto coil = [this](int relay, bool energized) { m_relays[relay].coil = energized; };
    const int dir = direction();
    const bool running = dir != 0;
    const bool stopped = std::abs(m_speed) < 0.001;
    const int floor = nearestFloor();
    const bool atFloor = std::abs(m_position - floor * FloorHeight) < 0.02;

    // Call registration: each call relay holds itself in until its release
    // coil (answerAtFloor) opens the stick circuit.
    for (std::size_t i = FixedRelays; i < m_relays.size(); ++i)
        m_relays[i].coil = m_latched[i];

    // Safety string: car stop switch, final limits and governor in series.
    coil(SAF, m_stopSwitch && !m_overtravel);
    coil(GS, m_door <= 0.0005);
    // The interlocks prove the hoistway door locked a moment after it closes.
    coil(DL, picked(GS));

    // The MG set starts on demand and runs on for a while after the last trip.
    const bool demand = anyCall() || running || m_openRequest;
    m_idle = demand ? 0 : m_idle + dt;
    coil(MG, picked(SAF) && (demand || (picked(MG) && m_idle < MgShutdownTime)));
    coil(GR, picked(MG) && m_mgSpeed > 0.92);

    // Direction preference: held while running, otherwise chosen from the
    // calls, keeping the way the car was going while there are calls ahead.
    if (running) {
        coil(UP, picked(UP));
        coil(DP, picked(DP));
    } else {
        const bool above = callsBeyond(m_position, 1);
        const bool below = callsBeyond(m_position, -1);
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

    // The advancer: standing, it rests at the car's floor; running, it waits
    // at the next floor ahead the car could still stop at, and steps on when
    // the car passes that floor's slowdown point with no reason to stop there.
    if (!running) {
        if (stopped)
            m_advancer = floor;
    } else if (!picked(ST) && dir * (m_advancer * FloorHeight - m_position) <= 0.02) {
        // Starting: the advancer runs out to the first floor ahead.
        m_advancer = std::clamp(dir > 0 ? int(std::floor(m_position / FloorHeight + 0.01)) + 1
                                        : int(std::ceil(m_position / FloorHeight - 0.01)) - 1,
                                0, Floors - 1);
    }
    const bool arrived = std::abs(m_carriage - m_advancer) < 0.01;
    const bool stopping = running && (picked(ST) || (arrived && stopNeeded(m_advancer, dir)));
    if (running && arrived && !stopping && passedSlowdown(m_advancer, dir)) {
        m_advancer += dir;
    }
    coil(AM, std::abs(m_carriage - m_advancer) > 1e-6);
    coil(ST, stopping);
    coil(SD, running && picked(ST) && (picked(SD) || passedSlowdown(m_advancer, dir)));

    // Leveling inductors on the car top, energised once slowing for a stop;
    // the iron vane at the landing opens them inside the dead zone.
    const double error = m_advancer * FloorHeight - m_position;
    coil(LU, picked(SD) && error > DeadZone && error < LevelingZone);
    coil(LD, picked(SD) && error < -DeadZone && error > -LevelingZone);

    // Direction switches. Started only with the safety string, the generator,
    // and a closed and locked door; once in, held through their own contact
    // until the stopping inductor (or the safety string) lets go.
    const bool doorsProven = picked(GS) && picked(DL);
    // The stopping vane sits a little short of the landing, by the distance
    // the car drifts while U, D and the brake contactor drop out.
    const bool stopNow = picked(SD) && error * dir < StopLead;
    if (stopNow && !m_landing)
        m_landing = true;
    auto direction = [&](int relay, int preference, int other) {
        if (picked(relay))
            return picked(SAF) && picked(GR) && doorsProven && !stopNow;
        return picked(SAF) && picked(GR) && doorsProven && picked(preference) && !picked(other)
               && !m_openRequest && !m_landing && stopped;
    };
    coil(U, direction(U, UP, D));
    coil(D, direction(D, DP, U));

    // The brake contactor lifts the brake whenever a direction switch is in.
    coil(BK, picked(U) || picked(D));
    // Accelerating contactors, each timed by its dashpot after the one before,
    // all dropped by the slowdown relay.
    coil(A1, running && picked(BK) && !picked(SD));
    coil(A2, running && picked(A1) && !picked(SD));
    coil(A3, running && picked(A2) && !picked(SD));

    // Doors: open on a request at a landing, dwell on the timer, then close.
    // Opening a door opens the gate switch and so the run circuit.
    if (m_openRequest && m_door >= 1)
        m_openRequest = false;
    if (m_closeRequest && m_door <= 0)
        m_closeRequest = false;
    coil(DO, m_openRequest && m_door < 1 && !running && stopped && atFloor);
    m_relays[DT].pickup = m_dwell;
    coil(DT, m_door >= 1 && !m_openRequest);
    coil(DC, (picked(DT) || picked(DC) || m_closeRequest) && m_door > 0 && !m_openRequest);
    // The hall lantern goes out as the doors finish closing.
    if (m_door <= 0 && !m_openRequest && !picked(DO))
        m_lantern = 0;
}
