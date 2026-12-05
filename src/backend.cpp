#include "backend.h"

#include <QRandomGenerator>
#include <QVariantMap>
#include <algorithm>
#include <cmath>

#include "sound.h"

namespace {

constexpr int LogLength = 80;
constexpr std::array<double, 7> Scales{0.05, 0.1, 0.25, 0.5, 1.0, 2.0, 4.0};

const char *groupName(RelayGroup group) {
    switch (group) {
    case Safety: return "safety";
    case Drive: return "drive";
    case Selector: return "selector";
    case Doors: return "doors";
    case Calls: return "calls";
    case Supervisory: return "supervisory";
    }
    return "";
}

QVariantList describe(const RelayBank &bank) {
    QVariantList list;
    for (const auto &relay : bank.relays())
        list.append(QVariantMap{{"name", QString::fromStdString(relay.name)},
                                {"group", groupName(relay.group)},
                                {"floor", relay.floor}});
    return list;
}

} // namespace

Backend::Backend(QObject *parent) : QObject(parent) {
    // About one frame of a 60 Hz display; the elapsed clock, not this
    // interval, decides how far the machine moves.
    m_timer.setInterval(16);
    m_timer.setTimerType(Qt::PreciseTimer);
    connect(&m_timer, &QTimer::timeout, this, &Backend::tick);
    rebuild();
}

Backend::~Backend() = default;

QVariantList Backend::profilesList() const {
    QVariantList list;
    for (const auto &profile : profiles())
        list.append(QVariantMap{{"id", QString::fromStdString(profile.id)},
                                {"floors", profile.floors},
                                {"speed", profile.contractSpeed},
                                {"capacity", profile.capacity}});
    return list;
}

QString Backend::driveKind() const {
    switch (m_group.profile().drive) {
    case DriveKind::WardLeonard: return "wardleonard";
    case DriveKind::Pattern: return "pattern";
    case DriveKind::AcTwoSpeed: return "ac";
    }
    return "";
}

QString Backend::selectorKind() const {
    switch (m_group.profile().selector) {
    case SelectorKind::TapeAdvancer: return "tape";
    case SelectorKind::SelsynPawl: return "selsyn";
    case SelectorKind::HoistwayCams: return "cams";
    }
    return "";
}

double Backend::sillError() const {
    const double h = floorHeight();
    return position() - std::round(position() / h) * h;
}

QVariantList Backend::carPositions() const {
    QVariantList list;
    for (int c = 0; c < m_group.carCount(); ++c)
        list.append(m_group.car(c).position());
    return list;
}

QVariantList Backend::carDoors() const {
    QVariantList list;
    for (int c = 0; c < m_group.carCount(); ++c)
        list.append(m_group.car(c).door());
    return list;
}

QVariantList Backend::carLanterns() const {
    QVariantList list;
    for (int c = 0; c < m_group.carCount(); ++c)
        list.append(m_group.car(c).lantern());
    return list;
}

QVariantList Backend::carIndicators() const {
    // The position indicator is wired through the selector, so in a run it
    // shows the floor ahead the car can still stop at, as the real ones did.
    QVariantList list;
    for (int c = 0; c < m_group.carCount(); ++c)
        list.append(m_group.car(c).advancerFloor());
    return list;
}

QVariantList Backend::carDirections() const {
    QVariantList list;
    for (int c = 0; c < m_group.carCount(); ++c)
        list.append(m_group.car(c).direction());
    return list;
}

QVariantList Backend::carPassengers() const {
    QVariantList list;
    for (int c = 0; c < m_group.carCount(); ++c)
        list.append(m_group.car(c).passengers());
    return list;
}

QVariantList Backend::waiting() const {
    QVariantList list;
    for (int f = 0; f < floors(); ++f)
        list.append(m_group.waiting(f, 1) + m_group.waiting(f, -1));
    return list;
}

bool Backend::soundWorks() const { return !m_sound || m_sound->working(); }

void Backend::carCall(int floor) {
    car().registerCarCall(floor);
    wake();
}

void Backend::hallCall(int floor, int direction) {
    m_group.registerHallCall(floor, direction);
    wake();
}

void Backend::doorOpen() {
    car().pressDoorOpen();
    wake();
}

void Backend::doorClose() {
    car().pressDoorClose();
    wake();
}

void Backend::toggleStopSwitch() {
    car().setStopSwitch(!car().stopSwitch());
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
    m_group.reset();
    rebuild();
    emit controlsChanged();
}

void Backend::setProfile(int index) {
    if (index < 0 || index >= int(profiles().size()))
        return;
    m_group.configure(index, m_group.carCount());
    rebuild();
    emit controlsChanged();
}

void Backend::setCarCount(int cars) {
    m_group.configure(m_group.profileIndex(), std::clamp(cars, 1, 2));
    m_selected = std::min(m_selected, m_group.carCount() - 1);
    rebuild();
    emit controlsChanged();
}

void Backend::selectCar(int index) {
    if (index < 0 || index >= m_group.carCount() || index == m_selected)
        return;
    m_selected = index;
    rebuild();
    emit controlsChanged();
}

void Backend::setExtraLoad(double kg) {
    m_extraLoad[m_selected] = std::clamp(kg, 0.0, capacity() * 1.3);
    car().setExtraLoad(m_extraLoad[m_selected]);
    wake();
    emit controlsChanged();
}

void Backend::setRopeWear(double wear) {
    m_ropeWear[m_selected] = std::clamp(wear, 0.0, 1.0);
    car().setRopeWear(m_ropeWear[m_selected]);
    wake();
    emit controlsChanged();
}

void Backend::togglePassengers() {
    m_group.setPassengers(!m_group.passengers());
    wake();
    emit controlsChanged();
}

void Backend::setSoundOn(bool on) {
    if (on && !m_sound)
        m_sound = std::make_unique<Sound>();
    m_soundOn = on;
    if (m_sound && !on)
        m_sound->setLevels(0, 0, 0);
    emit controlsChanged();
}

void Backend::traffic() {
    auto *random = QRandomGenerator::global();
    const int n = floors();
    for (int i = 0; i < 3; ++i) {
        const int floor = random->bounded(n);
        switch (random->bounded(3)) {
        case 0: car().registerCarCall(floor); break;
        case 1: m_group.registerHallCall(floor == n - 1 ? floor - 1 : floor, 1); break;
        default: m_group.registerHallCall(floor == 0 ? 1 : floor, -1); break;
        }
    }
    wake();
}

void Backend::advance(double seconds) {
    m_group.advance(seconds);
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
    m_group.advance(elapsed * m_timeScale);
    publish();
    if (m_group.quiescent()) {
        m_timer.stop();
        if (m_sound)
            m_sound->setLevels(0, 0, 0);
        emit controlsChanged();
    }
}

// A new machine, a second car, or another car selected: the relay panels and
// the per-car settings start again.
void Backend::rebuild() {
    for (int c = 0; c < m_group.carCount(); ++c) {
        m_group.car(c).setExtraLoad(m_extraLoad[c]);
        m_group.car(c).setRopeWear(m_ropeWear[c]);
    }
    m_relays = describe(car().bank());
    m_groupRelays = describe(m_group.bank());
    m_carCallRelays.clear();
    m_floorRelays.clear();
    m_hallUpRelays.clear();
    m_hallDownRelays.clear();
    for (int f = 0; f < floors(); ++f) {
        m_carCallRelays.append(car().carCallRelay(f));
        m_floorRelays.append(car().floorRelay(f));
        m_hallUpRelays.append(m_group.hallUpRelay(f));
        m_hallDownRelays.append(m_group.hallDownRelay(f));
    }
    m_picked.clear();
    m_coil.clear();
    m_groupPicked.clear();
    m_groupCoil.clear();
    m_log.clear();
    m_group.takeEvents();
    emit configChanged();
    emit logChanged();
    publish();
}

void Backend::publish() {
    const auto events = m_group.takeEvents();
    if (!events.empty()) {
        for (const auto &event : events) {
            const RelayBank &bank = event.bank == 0 ? m_group.bank() : m_group.car(event.bank - 1).bank();
            m_log.prepend(QVariantMap{{"time", event.time},
                                      {"name", QString::fromStdString(bank.relays()[event.relay].name)},
                                      {"car", event.bank - 1},
                                      {"picked", event.picked}});
        }
        while (m_log.size() > LogLength)
            m_log.removeLast();
        emit logChanged();
    }
    sound(events);

    QVariantList picked, coil, groupPicked, groupCoil;
    for (const auto &relay : car().bank().relays()) {
        picked.append(relay.picked);
        coil.append(relay.coil);
    }
    for (const auto &relay : m_group.bank().relays()) {
        groupPicked.append(relay.picked);
        groupCoil.append(relay.coil);
    }
    if (picked != m_picked || coil != m_coil || groupPicked != m_groupPicked || groupCoil != m_groupCoil) {
        m_picked = picked;
        m_coil = coil;
        m_groupPicked = groupPicked;
        m_groupCoil = groupCoil;
        emit relaysChanged();
    }
    emit frame();
}

void Backend::sound(const std::vector<RelayEvent> &events) {
    if (!m_sound || !m_soundOn)
        return;
    // Every car is in the same machine room.
    double mg = 0, hoist = 0, door = 0;
    for (int c = 0; c < m_group.carCount(); ++c) {
        const Elevator &e = m_group.car(c);
        mg = std::max(mg, e.mgSpeed());
        hoist = std::max(hoist, std::abs(e.speed()) / e.profile().contractSpeed);
        if ((e.picked(Elevator::DO) || e.picked(Elevator::DC)) && e.door() > 0 && e.door() < 1)
            door = 1;
    }
    m_sound->setLevels(mg, hoist, door);
    for (const auto &event : events) {
        if (event.bank == 0) {
            m_sound->click(0.1, event.picked);
            continue;
        }
        const Elevator &e = m_group.car(event.bank - 1);
        const int relay = event.relay;
        if (relay == e.role(Elevator::BK)) {
            m_sound->brake(!event.picked);
            continue;
        }
        // Contactors carrying the motor's current are heavy; the rest light.
        const bool heavy = relay == e.role(Elevator::U) || relay == e.role(Elevator::D)
                           || relay == e.role(Elevator::A1) || relay == e.role(Elevator::A2)
                           || relay == e.role(Elevator::A3) || relay == e.role(Elevator::FW)
                           || relay == e.role(Elevator::SW) || relay == e.role(Elevator::MG);
        m_sound->click(heavy ? 1.0 : 0.25, event.picked);
    }
}
