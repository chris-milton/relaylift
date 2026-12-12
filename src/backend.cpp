#include "backend.h"

#include <QRandomGenerator>
#include <QVariantMap>
#include <algorithm>
#include <cmath>

#include "descriptions.h"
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
    case Dispatch: return "dispatch";
    case Floors: return "floors";
    case Stepper: return "stepper";
    }
    return "";
}

// Each relay on a panel, for the window to lay out.
QVariantList relayList(const RelayBank &bank) {
    QVariantList list;
    for (const auto &relay : bank.relays())
        list.append(QVariantMap{{"name", QString::fromStdString(relay.name)},
                                {"group", groupName(relay.group)},
                                {"floor", relay.floor},
                                {"car", relay.car},
                                {"direction", relay.direction}});
    return list;
}

} // namespace

CarView::CarView(Backend *backend, int index) : QObject(backend), m_backend(backend), m_index(index) {
    connect(backend, &Backend::frame, this, &CarView::frame);
    connect(backend, &Backend::configChanged, this, &CarView::configChanged);
    connect(backend, &Backend::relaysChanged, this, &CarView::relaysChanged);
    connect(backend, &Backend::controlsChanged, this, &CarView::controlsChanged);
}

// The second car's view outlives the second car: until it is put back in
// service it shows the first, and the window doesn't show it.
const Elevator &CarView::car() const {
    return m_backend->m_group.car(std::min(m_index, m_backend->m_group.carCount() - 1));
}
bool CarView::selected() const { return m_backend->m_selected == m_index; }
QVariantList CarView::relays() const { return m_backend->m_relays[m_index]; }
QVariantList CarView::carCallRelays() const { return m_backend->m_carCallRelays[m_index]; }
QVariantList CarView::floorRelays() const { return m_backend->m_floorRelays[m_index]; }
QVariantList CarView::floorRows() const { return m_backend->m_floorRows[m_index]; }
QVariantList CarView::relayPicked() const { return m_backend->m_picked[m_index]; }
QVariantList CarView::relayCoil() const { return m_backend->m_coil[m_index]; }
QVariantList CarView::relayForced() const { return m_backend->m_forced[m_index]; }
QVariantList CarView::relayBurnt() const { return m_backend->m_burnt[m_index]; }

double CarView::sillError() const {
    const double h = m_backend->floorHeight();
    return position() - std::round(position() / h) * h;
}


void CarView::select() { m_backend->selectCar(m_index); }
void CarView::carCall(int floor) { select(); m_backend->carCallOn(m_index, floor); }
void CarView::doorOpen() { select(); m_backend->doorOpenOn(m_index); }
void CarView::doorClose() { select(); m_backend->doorCloseOn(m_index); }
void CarView::toggleStopSwitch() { select(); m_backend->toggleStopSwitchOn(m_index); }
void CarView::toggleInspection() { select(); m_backend->toggleInspectionOn(m_index); }
void CarView::inspectionRunning(int direction) { select(); m_backend->inspectionRunningOn(m_index, direction); }
void CarView::forceRelay(int index, int how) { select(); m_backend->forceCarRelay(m_index, index, how); }

Backend::Backend(QObject *parent) : QObject(parent) {
    m_carViews = {new CarView(this, 0), new CarView(this, 1)};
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
    case SelectorKind::RelayLogic: return "relay";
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
        list.append(m_group.car(c).indicatorFloor());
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

void Backend::carCall(int floor) { carCallOn(m_selected, floor); }

void Backend::carCallOn(int c, int floor) {
    if (c >= carCount())
        return;
    m_group.car(c).registerCarCall(floor);
    wake();
}

void Backend::hallCall(int floor, int direction) {
    m_group.registerHallCall(floor, direction);
    wake();
}

void Backend::doorOpen() { doorOpenOn(m_selected); }
void Backend::doorClose() { doorCloseOn(m_selected); }
void Backend::toggleStopSwitch() { toggleStopSwitchOn(m_selected); }

void Backend::doorOpenOn(int c) {
    if (c >= carCount())
        return;
    m_group.car(c).pressDoorOpen();
    wake();
}

void Backend::doorCloseOn(int c) {
    if (c >= carCount())
        return;
    m_group.car(c).pressDoorClose();
    wake();
}

void Backend::toggleStopSwitchOn(int c) {
    if (c >= carCount())
        return;
    Elevator &e = m_group.car(c);
    e.setStopSwitch(!e.stopSwitch());
    wake();
    emit controlsChanged();
}

void Backend::togglePause() {
    m_paused = !m_paused;
    if (m_paused)
        m_running = false;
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

// A taller or shorter building: the machine is reinstalled, so the cars
// start again from the bottom landing.
void Backend::setFloors(int floors) {
    floors = std::clamp(floors, MinFloors, MaxFloors);
    if (floors == this->floors())
        return;
    m_group.setFloors(floors);
    rebuild();
    emit controlsChanged();
}

void Backend::setCarCount(int cars) {
    m_group.configure(m_group.profileIndex(), std::clamp(cars, 1, 2));
    m_selected = std::min(m_selected, m_group.carCount() - 1);
    rebuild();
    emit controlsChanged();
}

// Every car's panels are already built: selecting one only changes which
// the keys and the load and machine room panels act on.
void Backend::selectCar(int index) {
    if (index < 0 || index >= m_group.carCount() || index == m_selected)
        return;
    m_selected = index;
    emit configChanged();
    emit relaysChanged();
    emit controlsChanged();
    emit frame();
}

void Backend::setExtraLoad(double kg) {
    m_extraLoad[m_selected] = std::clamp(kg, 0.0, capacity() * 2.5);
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

void Backend::setBrakeWear(double wear) {
    m_brakeWear[m_selected] = std::clamp(wear, 0.0, 1.0);
    car().setBrakeWear(m_brakeWear[m_selected]);
    wake();
    emit controlsChanged();
}

void Backend::setWear(double wear) {
    m_wear[m_selected] = std::clamp(wear, 0.0, 1.0);
    car().setWear(m_wear[m_selected]);
    wake();
    emit controlsChanged();
}

void Backend::toggleBreakdowns() {
    m_group.setBreakdowns(!m_group.breakdowns());
    emit controlsChanged();
}

void Backend::repair() {
    if (car().repair()) {
        wake();
        publish();
    }
}

void Backend::repairFault(const QString &kind, int relay) {
    static const QHash<QString, Elevator::Fault> kinds = {{"lock", Elevator::Fault::DoorLock},
                                                          {"coil", Elevator::Fault::BurntCoil},
                                                          {"brake", Elevator::Fault::BrakeDrag},
                                                          {"stepper", Elevator::Fault::StepperSlip}};
    if (kinds.contains(kind) && car().repair(kinds[kind], relay)) {
        wake();
        publish();
    }
}

// Everything the mechanic would find wrong, each on its own: the stepper
// out of step too, which the controller itself can't tell.
QVariantList Backend::faults() const {
    QVariantList list;
    const Elevator &e = car();
    for (const FaultText &fault : describeFaults(e)) {
        QVariantMap map{{"kind", QString::fromStdString(fault.kind)},
                        {"label", QString::fromStdString(fault.label)},
                        {"value", QString::fromStdString(fault.value)},
                        {"hint", QString::fromStdString(fault.hint)},
                        {"action", QString::fromStdString(fault.action)}};
        if (fault.relay >= 0) {
            map["relay"] = QString::fromStdString(e.bank().relays()[fault.relay].name);
            map["index"] = fault.relay;
        }
        if (fault.landings != 0)
            map["landings"] = fault.landings;
        list.append(map);
    }
    return list;
}

QString Backend::describe(const QString &name, int floor) const {
    return QString::fromStdString(relayDescription(name.toStdString(), floor, m_group.profile().selector));
}

QString Backend::machineName(const QString &id) const {
    return QString::fromStdString(::machineName(id.toStdString()));
}

QString Backend::machineDescription(const QString &id) const {
    return QString::fromStdString(::machineDescription(id.toStdString()));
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

void Backend::forceRelay(bool group, int index, int how) {
    if (!group) {
        forceCarRelay(m_selected, index, how);
        return;
    }
    RelayBank &bank = m_group.bank();
    if (index < 0 || index >= int(bank.relays().size()))
        return;
    bank.force(index, how);
    // The hand moves the armature at once.
    m_group.advance(0.0005);
    publish();
    wake();
}

void Backend::forceCarRelay(int c, int index, int how) {
    if (c >= carCount())
        return;
    RelayBank &bank = m_group.car(c).bank();
    if (index < 0 || index >= int(bank.relays().size()))
        return;
    bank.force(index, how);
    m_group.advance(0.0005);
    publish();
    wake();
}

void Backend::releaseRelays() {
    m_group.bank().release();
    for (int c = 0; c < m_group.carCount(); ++c)
        m_group.car(c).bank().release();
    wake();
    publish();
}

void Backend::setRatedSpeed(double metersPerSecond) {
    m_group.setRatedSpeed(metersPerSecond);
    wake();
    emit controlsChanged();
}

void Backend::setAcceleration(double rate) {
    Ride ride = m_group.ride();
    ride.acceleration = rate;
    m_group.setRide(ride);
    wake();
    emit controlsChanged();
}

void Backend::setDeceleration(double rate) {
    Ride ride = m_group.ride();
    ride.deceleration = rate;
    m_group.setRide(ride);
    wake();
    emit controlsChanged();
}

void Backend::setJerk(double jerk) {
    Ride ride = m_group.ride();
    ride.jerk = jerk;
    m_group.setRide(ride);
    wake();
    emit controlsChanged();
}

void Backend::toggleInspection() { toggleInspectionOn(m_selected); }
void Backend::inspectionRunning(int direction) { inspectionRunningOn(m_selected, direction); }

void Backend::toggleInspectionOn(int c) {
    if (c >= carCount())
        return;
    Elevator &e = m_group.car(c);
    e.setInspection(!e.inspection());
    wake();
    emit controlsChanged();
}

void Backend::inspectionRunningOn(int c, int direction) {
    if (c >= carCount())
        return;
    Elevator &e = m_group.car(c);
    if (!e.inspection())
        direction = 0;
    if (e.inspectionRun() == direction)
        return;
    e.setInspectionRun(std::clamp(direction, -1, 1));
    wake();
    emit controlsChanged();
}

void Backend::replaceFuses() {
    car().replaceFuses();
    wake();
}

void Backend::resetOverload() {
    car().resetOverload();
    wake();
}

void Backend::resetGovernor() {
    car().resetGovernor();
    wake();
}

void Backend::resetSafetySwitch() {
    car().resetSafetySwitch();
    wake();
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
    if (m_paused || m_running)
        return;
    m_running = true;
    emit controlsChanged();
}

void Backend::tick(double seconds) {
    if (!m_running)
        return;
    // A stalled frame (a suspended laptop, a dragged window) must not throw
    // the car down the hoistway in one step.
    const double elapsed = std::clamp(seconds, 0.0, 0.1);
    m_group.advance(elapsed * m_timeScale);
    publish();
    if (m_group.quiescent()) {
        m_running = false;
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
        m_group.car(c).setBrakeWear(m_brakeWear[c]);
        m_group.car(c).setWear(m_wear[c]);
    }
    for (int c = 0; c < 2; ++c)
        m_relays[c] = c < m_group.carCount() ? relayList(m_group.car(c).bank()) : QVariantList{};
    m_groupRelays = relayList(m_group.bank());
    m_dispatchRows.clear();
    if (m_group.carCount() > 1) {
        for (int c = 0; c < 2; ++c) {
            for (int direction : {1, -1}) {
                QVariantList relays;
                for (int f = 0; f < floors(); ++f)
                    relays.append(m_group.assignRelay(c, f, direction));
                m_dispatchRows.append(QVariantMap{{"car", c}, {"direction", direction}, {"relays", relays}});
            }
        }
    }
    for (int c = 0; c < m_group.carCount(); ++c) {
        m_lanterns[c] = m_group.car(c).lantern();
        m_blown[c] = m_group.car(c).fusesBlown();
        m_governors[c] = m_group.car(c).governorTripped();
    }
    for (int c = 0; c < 2; ++c) {
        m_carCallRelays[c].clear();
        m_floorRelays[c].clear();
        m_floorRows[c].clear();
        m_picked[c].clear();
        m_coil[c].clear();
        m_forced[c].clear();
        m_burnt[c].clear();
        for (int f = 0; c < m_group.carCount() && f < floors(); ++f) {
            m_carCallRelays[c].append(m_group.car(c).carCallRelay(f));
            const Elevator &e = m_group.car(c);
            m_floorRelays[c].append(e.floorRelay(f));
            // Wrapped, or append() would splice the row's relays into the list.
            m_floorRows[c].append(QVariant(QVariantList{e.floorRelay(f), e.stopRelay(f, 1), e.stopRelay(f, -1),
                                                        e.lanternRelay(f, 1), e.lanternRelay(f, -1)}));
        }
    }
    m_hallUpRelays.clear();
    m_hallDownRelays.clear();
    for (int f = 0; f < floors(); ++f) {
        m_hallUpRelays.append(m_group.hallUpRelay(f));
        m_hallDownRelays.append(m_group.hallDownRelay(f));
    }
    m_groupForced.clear();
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

    std::array<QVariantList, 2> picked, coil, forced, burnt;
    QVariantList groupPicked, groupCoil, groupForced;
    for (int c = 0; c < m_group.carCount(); ++c) {
        for (const auto &relay : m_group.car(c).bank().relays()) {
            picked[c].append(relay.picked);
            coil[c].append(relay.coil);
            forced[c].append(relay.forced);
            burnt[c].append(relay.burnt);
        }
    }
    for (const auto &relay : m_group.bank().relays()) {
        groupPicked.append(relay.picked);
        groupCoil.append(relay.coil);
        groupForced.append(relay.forced);
    }
    if (picked != m_picked || coil != m_coil || forced != m_forced || burnt != m_burnt || groupPicked != m_groupPicked
        || groupCoil != m_groupCoil || groupForced != m_groupForced) {
        m_picked = picked;
        m_coil = coil;
        m_forced = forced;
        m_burnt = burnt;
        m_groupPicked = groupPicked;
        m_groupCoil = groupCoil;
        m_groupForced = groupForced;
        emit relaysChanged();
    }
    emit frame();
}

void Backend::sound(const std::vector<RelayEvent> &events) {
    // What the machine room hears beyond the relays: the hall gong as a
    // lantern lights, once for up and twice for down; and the bang of a fuse
    // going, or the governor's jaws snapping shut.
    std::array<int, 2> gongs{};
    std::array<bool, 2> blown{}, governors{};
    for (int c = 0; c < m_group.carCount(); ++c) {
        const Elevator &e = m_group.car(c);
        if (e.lantern() != 0 && m_lanterns[c] != e.lantern())
            gongs[c] = e.lantern() > 0 ? 1 : 2;
        blown[c] = e.fusesBlown() && !m_blown[c];
        governors[c] = e.governorTripped() && !m_governors[c];
        m_lanterns[c] = e.lantern();
        m_blown[c] = e.fusesBlown();
        m_governors[c] = e.governorTripped();
    }
    if (!m_sound || !m_soundOn)
        return;
    for (int c = 0; c < m_group.carCount(); ++c) {
        if (gongs[c])
            m_sound->gong(gongs[c]);
        if (blown[c])
            m_sound->bang();
        if (governors[c])
            m_sound->click(1.0, true);
    }
    // Every car is in the same machine room.
    double mg = 0, hoist = 0, door = 0;
    for (int c = 0; c < m_group.carCount(); ++c) {
        const Elevator &e = m_group.car(c);
        mg = std::max(mg, e.mgSpeed());
        hoist = std::max(hoist, std::abs(e.speed()) / e.ratedSpeed());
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
                           || relay == e.role(Elevator::A3) || relay == e.role(Elevator::A4)
                           || relay == e.role(Elevator::A5) || relay == e.role(Elevator::FW)
                           || relay == e.role(Elevator::SW) || relay == e.role(Elevator::MG)
                           || relay == e.role(Elevator::MGY) || relay == e.role(Elevator::MGD);
        // The stepping switch's magnets throw its wipers round with a clack.
        const bool stepper = relay == e.role(Elevator::SNU) || relay == e.role(Elevator::SND);
        m_sound->click(heavy ? 1.0 : stepper ? 0.6 : 0.25, event.picked);
    }
}
