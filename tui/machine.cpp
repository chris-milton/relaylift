#include "machine.h"

#include <algorithm>

namespace {

// The clock's speeds, as the window has them.
constexpr std::array<double, 7> Scales{0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 4.0};

} // namespace

Machine::Machine() { rebuild(); }

void Machine::tick(double seconds) {
    if (!m_running)
        return;
    // A stalled frame (a suspended laptop, a busy terminal) must not throw
    // the car down the hoistway in one step.
    m_group.advance(std::clamp(seconds, 0.0, 0.1) * m_timeScale);
    collect();
    if (m_group.quiescent())
        m_running = false;
}

void Machine::advance(double seconds) {
    // In steps no longer than a frame's, as the clock would run it.
    for (double left = seconds; left > 1e-9; left -= 0.01)
        m_group.advance(std::min(left, 0.01));
    collect();
}

void Machine::togglePause() {
    m_paused = !m_paused;
    if (m_paused)
        m_running = false;
    else
        wake();
}

void Machine::slower() {
    auto it = std::find(Scales.begin(), Scales.end(), m_timeScale);
    if (it != Scales.begin() && it != Scales.end())
        m_timeScale = *(it - 1);
}

void Machine::faster() {
    auto it = std::find(Scales.begin(), Scales.end(), m_timeScale);
    if (it != Scales.end() && it + 1 != Scales.end())
        m_timeScale = *(it + 1);
}

void Machine::carCall(int floor) {
    if (floor < 0 || floor >= floors())
        return;
    car().registerCarCall(floor);
    wake();
}

void Machine::hallCall(int floor, int direction) {
    if (floor < 0 || floor >= floors())
        return;
    m_group.registerHallCall(floor, direction);
    wake();
}

void Machine::doorOpen() {
    car().pressDoorOpen();
    wake();
}

void Machine::doorClose() {
    car().pressDoorClose();
    wake();
}

void Machine::toggleStopSwitch() {
    car().setStopSwitch(!car().stopSwitch());
    wake();
}

void Machine::toggleInspection() {
    car().setInspection(!car().inspection());
    wake();
}

void Machine::inspectionRun(int direction) {
    Elevator &e = car();
    if (!e.inspection())
        direction = 0;
    direction = std::clamp(direction, -1, 1);
    if (e.inspectionRun() == direction)
        return;
    e.setInspectionRun(direction);
    wake();
}

void Machine::traffic() {
    const int n = floors();
    std::uniform_int_distribution<int> floor(0, n - 1), kind(0, 2);
    for (int i = 0; i < 3; ++i) {
        const int f = floor(m_random);
        switch (kind(m_random)) {
        case 0: car().registerCarCall(f); break;
        case 1: m_group.registerHallCall(f == n - 1 ? f - 1 : f, 1); break;
        default: m_group.registerHallCall(f == 0 ? 1 : f, -1); break;
        }
    }
    wake();
}

void Machine::togglePassengers() {
    m_group.setPassengers(!m_group.passengers());
    wake();
}

void Machine::reset() {
    m_group.reset();
    rebuild();
}

void Machine::setProfile(int index) {
    if (index < 0 || index >= int(profiles().size()))
        return;
    m_group.configure(index, m_group.carCount());
    rebuild();
}

void Machine::nextProfile() { setProfile((m_group.profileIndex() + 1) % int(profiles().size())); }

// A taller or shorter building: the machine is reinstalled, so the cars start
// again from the bottom landing.
void Machine::setFloors(int floors) {
    floors = std::clamp(floors, MinFloors, MaxFloors);
    if (floors == this->floors())
        return;
    m_group.setFloors(floors);
    rebuild();
}

void Machine::setCarCount(int cars) {
    m_group.configure(m_group.profileIndex(), std::clamp(cars, 1, 2));
    m_selected = std::min(m_selected, m_group.carCount() - 1);
    rebuild();
}

void Machine::selectCar(int index) {
    if (index >= 0 && index < m_group.carCount())
        m_selected = index;
}

void Machine::setExtraLoad(double kg) {
    m_extraLoad[m_selected] = std::clamp(kg, 0.0, m_group.profile().capacity * 2.5);
    car().setExtraLoad(m_extraLoad[m_selected]);
    wake();
}

void Machine::setRopeWear(double wear) {
    m_ropeWear[m_selected] = std::clamp(wear, 0.0, 1.0);
    car().setRopeWear(m_ropeWear[m_selected]);
    wake();
}

void Machine::setBrakeWear(double wear) {
    m_brakeWear[m_selected] = std::clamp(wear, 0.0, 1.0);
    car().setBrakeWear(m_brakeWear[m_selected]);
    wake();
}

void Machine::setWear(double wear) {
    m_wear[m_selected] = std::clamp(wear, 0.0, 1.0);
    car().setWear(m_wear[m_selected]);
    wake();
}

void Machine::toggleBreakdowns() { m_group.setBreakdowns(!m_group.breakdowns()); }

void Machine::repair() {
    if (car().repair()) {
        wake();
        collect();
    }
}

void Machine::setRatedSpeed(double metersPerSecond) {
    m_group.setRatedSpeed(metersPerSecond);
    wake();
}

void Machine::setAcceleration(double rate) {
    Ride ride = m_group.ride();
    ride.acceleration = rate;
    m_group.setRide(ride);
    wake();
}

void Machine::setDeceleration(double rate) {
    Ride ride = m_group.ride();
    ride.deceleration = rate;
    m_group.setRide(ride);
    wake();
}

void Machine::setJerk(double jerk) {
    Ride ride = m_group.ride();
    ride.jerk = jerk;
    m_group.setRide(ride);
    wake();
}

void Machine::replaceFuses() {
    car().replaceFuses();
    wake();
}

void Machine::resetOverload() {
    car().resetOverload();
    wake();
}

void Machine::resetGovernor() {
    car().resetGovernor();
    wake();
}

void Machine::resetSafetySwitch() {
    car().resetSafetySwitch();
    wake();
}

void Machine::forceRelay(int bankIndex, int relay, int how) {
    if (bankIndex < 0 || bankIndex >= bankCount())
        return;
    RelayBank &bank = bankIndex == 0 ? m_group.bank() : m_group.car(bankIndex - 1).bank();
    if (relay < 0 || relay >= int(bank.relays().size()))
        return;
    bank.force(relay, how);
    // The hand moves the armature at once.
    m_group.advance(0.0005);
    collect();
    wake();
}

void Machine::releaseRelays() {
    m_group.bank().release();
    for (int c = 0; c < m_group.carCount(); ++c)
        m_group.car(c).bank().release();
    wake();
    collect();
}

bool Machine::anyForced() const {
    for (int b = 0; b < bankCount(); ++b)
        for (const auto &relay : bank(b).relays())
            if (relay.forced != 0)
                return true;
    return false;
}

void Machine::wake() {
    if (!m_paused)
        m_running = true;
}

// A new machine, floor count or second car: the per-car settings go back on,
// and the log starts again.
void Machine::rebuild() {
    for (int c = 0; c < m_group.carCount(); ++c) {
        m_group.car(c).setExtraLoad(m_extraLoad[c]);
        m_group.car(c).setRopeWear(m_ropeWear[c]);
        m_group.car(c).setBrakeWear(m_brakeWear[c]);
        m_group.car(c).setWear(m_wear[c]);
    }
    m_log.clear();
    m_group.takeEvents();
}

void Machine::collect() {
    for (const auto &event : m_group.takeEvents()) {
        m_log.push_front({event.time, event.bank - 1, bank(event.bank).relays()[event.relay].name, event.picked});
        if (m_log.size() > LogLength)
            m_log.pop_back();
    }
}
