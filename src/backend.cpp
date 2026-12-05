#include "backend.h"

#include <QRandomGenerator>
#include <QVariantMap>
#include <algorithm>
#include <array>

namespace {

constexpr int LogLength = 60;
constexpr std::array<double, 7> Scales{0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 4.0};

const char *groupName(Elevator::Group group) {
    switch (group) {
    case Elevator::Safety: return "safety";
    case Elevator::Drive: return "drive";
    case Elevator::Selector: return "selector";
    case Elevator::Doors: return "doors";
    case Elevator::Calls: return "calls";
    }
    return "";
}

} // namespace

Backend::Backend(QObject *parent) : QObject(parent) {
    // About one frame of a 60 Hz display; the elapsed clock, not this
    // interval, decides how far the machine moves.
    m_timer.setInterval(16);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Backend::tick);
    for (const auto &relay : m_elevator.relays()) {
        m_relays.append(QVariantMap{{"name", QString::fromStdString(relay.name)},
                                    {"group", groupName(relay.group)},
                                    {"floor", relay.floor}});
    }
    for (int f = 0; f < Elevator::Floors; ++f) {
        m_carCallRelays.append(m_elevator.carCallRelay(f));
        m_hallUpRelays.append(m_elevator.hallUpRelay(f));
        m_hallDownRelays.append(m_elevator.hallDownRelay(f));
    }
    publish();
}

int Backend::indicatorFloor() const {
    // The position indicator is wired through the advancer's brushes, so in a
    // run it shows the floor ahead the car can still stop at, as the real
    // ones did.
    return m_elevator.advancerFloor();
}

void Backend::carCall(int floor) {
    m_elevator.registerCarCall(floor);
    wake();
}

void Backend::hallCall(int floor, int direction) {
    m_elevator.registerHallCall(floor, direction);
    wake();
}

void Backend::doorOpen() {
    m_elevator.pressDoorOpen();
    wake();
}

void Backend::doorClose() {
    m_elevator.pressDoorClose();
    wake();
}

void Backend::toggleStopSwitch() {
    m_elevator.setStopSwitch(!m_elevator.stopSwitch());
    wake();
    emit controlsChanged();
}

void Backend::togglePause() {
    m_paused = !m_paused;
    if (m_paused)
        m_timer.stop();
    else
        wake();
    emit controlsChanged();
}

void Backend::slower() {
    auto it = std::find(Scales.begin(), Scales.end(), m_timeScale);
    if (it != Scales.begin() && it != Scales.end())
        m_timeScale = *(it - 1);
    emit controlsChanged();
}

void Backend::faster() {
    auto it = std::find(Scales.begin(), Scales.end(), m_timeScale);
    if (it != Scales.end() && it + 1 != Scales.end())
        m_timeScale = *(it + 1);
    emit controlsChanged();
}

void Backend::reset() {
    m_elevator.reset();
    m_log.clear();
    emit logChanged();
    publish();
    emit controlsChanged();
}

void Backend::traffic() {
    auto *random = QRandomGenerator::global();
    for (int i = 0; i < 3; ++i) {
        const int floor = random->bounded(Elevator::Floors);
        switch (random->bounded(3)) {
        case 0: m_elevator.registerCarCall(floor); break;
        case 1: m_elevator.registerHallCall(floor == Elevator::Floors - 1 ? floor - 1 : floor, 1); break;
        default: m_elevator.registerHallCall(floor == 0 ? 1 : floor, -1); break;
        }
    }
    wake();
}

void Backend::advance(double seconds) {
    m_elevator.advance(seconds);
    publish();
}

void Backend::wake() {
    if (m_paused || m_timer.isActive())
        return;
    m_clock.start();
    m_timer.start();
    emit controlsChanged();
}

void Backend::tick() {
    // A stalled frame (a suspended laptop, a dragged window) must not throw
    // the car down the hoistway in one step.
    const double elapsed = std::min(m_clock.restart() / 1000.0, 0.1);
    m_elevator.advance(elapsed * m_timeScale);
    publish();
    if (m_elevator.quiescent()) {
        m_timer.stop();
        emit controlsChanged();
    }
}

void Backend::publish() {
    const auto events = m_elevator.takeEvents();
    if (!events.empty()) {
        for (const auto &event : events) {
            m_log.prepend(QVariantMap{{"time", event.time},
                                      {"name", QString::fromStdString(m_elevator.relays()[event.relay].name)},
                                      {"picked", event.picked}});
        }
        while (m_log.size() > LogLength)
            m_log.removeLast();
        emit logChanged();
    }

    QVariantList picked, coil;
    for (const auto &relay : m_elevator.relays()) {
        picked.append(relay.picked);
        coil.append(relay.coil);
    }
    if (picked != m_picked || coil != m_coil) {
        m_picked = picked;
        m_coil = coil;
        emit relaysChanged();
    }
    emit frame();
}
