#pragma once

#include <QObject>
#include <QVariantList>
#include <array>
#include <memory>

#include "elevator.h"

class Sound;
class Backend;

// One car of the group as QML sees it: its controller's relays, its drive
// and selector, every frame, and the buttons in it. With two cars the window
// shows both side by side, each panel bound to its own CarView.
class CarView : public QObject {
    Q_OBJECT
    Q_PROPERTY(int index READ index CONSTANT)
    Q_PROPERTY(bool selected READ selected NOTIFY configChanged)
    Q_PROPERTY(QVariantList relays READ relays NOTIFY configChanged)
    Q_PROPERTY(QVariantList carCallRelays READ carCallRelays NOTIFY configChanged)
    Q_PROPERTY(QVariantList floorRelays READ floorRelays NOTIFY configChanged)
    // The all-relay controller's relays for each landing, bottom first: its
    // floor relay, up and down stop relays, and up and down lantern relays,
    // -1 where a terminal has none.
    Q_PROPERTY(QVariantList floorRows READ floorRows NOTIFY configChanged)
    Q_PROPERTY(QVariantList relayPicked READ relayPicked NOTIFY relaysChanged)
    Q_PROPERTY(QVariantList relayCoil READ relayCoil NOTIFY relaysChanged)
    Q_PROPERTY(QVariantList relayForced READ relayForced NOTIFY relaysChanged)
    // Each relay's coil burnt out, or not.
    Q_PROPERTY(QVariantList relayBurnt READ relayBurnt NOTIFY relaysChanged)
    Q_PROPERTY(double position READ position NOTIFY frame)
    Q_PROPERTY(double speed READ speed NOTIFY frame)
    Q_PROPERTY(double generatorVoltage READ generatorVoltage NOTIFY frame)
    Q_PROPERTY(double mgSpeed READ mgSpeed NOTIFY frame)
    Q_PROPERTY(double door READ door NOTIFY frame)
    Q_PROPERTY(double carriage READ carriage NOTIFY frame)
    Q_PROPERTY(int advancerFloor READ advancerFloor NOTIFY frame)
    Q_PROPERTY(bool pawlEngaged READ pawlEngaged NOTIFY frame)
    Q_PROPERTY(double sillError READ sillError NOTIFY frame)
    Q_PROPERTY(double motorCurrent READ motorCurrent NOTIFY frame)
    Q_PROPERTY(bool brakeSlipping READ brakeSlipping NOTIFY frame)
    Q_PROPERTY(double slowdownDistance READ slowdownDistance NOTIFY frame)
    // How far the all-relay car's notching vanes reach beyond the slowdown
    // distance from their landing, and how far short of it they end.
    Q_PROPERTY(double notchingLead READ notchingLead NOTIFY frame)
    Q_PROPERTY(double notchingTail READ notchingTail NOTIFY frame)
    Q_PROPERTY(bool stopSwitch READ stopSwitch NOTIFY controlsChanged)
    Q_PROPERTY(bool inspection READ inspection NOTIFY controlsChanged)
    Q_PROPERTY(int inspectionRun READ inspectionRun NOTIFY controlsChanged)

public:
    CarView(Backend *backend, int index);

    int index() const { return m_index; }
    bool selected() const;
    QVariantList relays() const;
    QVariantList carCallRelays() const;
    QVariantList floorRelays() const;
    QVariantList floorRows() const;
    QVariantList relayPicked() const;
    QVariantList relayCoil() const;
    QVariantList relayForced() const;
    QVariantList relayBurnt() const;
    double position() const { return car().position(); }
    double speed() const { return car().carSpeed(); }
    double generatorVoltage() const { return car().generatorVoltage(); }
    double mgSpeed() const { return car().mgSpeed(); }
    double door() const { return car().door(); }
    double carriage() const { return car().carriage(); }
    int advancerFloor() const { return car().advancerFloor(); }
    bool pawlEngaged() const { return car().pawlEngaged(); }
    double sillError() const;
    double motorCurrent() const { return car().motorCurrent(); }
    bool brakeSlipping() const { return car().brakeSlip() > 0; }
    double slowdownDistance() const { return car().slowdownDistance(); }
    double notchingLead() const { return car().notchingLead(); }
    double notchingTail() const { return car().notchingTail(); }
    bool stopSwitch() const { return car().stopSwitch(); }
    bool inspection() const { return car().inspection(); }
    int inspectionRun() const { return car().inspectionRun(); }

    // The buttons in this car, and a hand on one of its relays. Each selects
    // the car too, so the keys and the load and machine room panels follow
    // the car last touched.
    Q_INVOKABLE void select();
    Q_INVOKABLE void carCall(int floor);
    Q_INVOKABLE void doorOpen();
    Q_INVOKABLE void doorClose();
    Q_INVOKABLE void toggleStopSwitch();
    Q_INVOKABLE void toggleInspection();
    Q_INVOKABLE void inspectionRunning(int direction);
    Q_INVOKABLE void forceRelay(int index, int how);

signals:
    void frame();
    void configChanged();
    void relaysChanged();
    void controlsChanged();

private:
    const Elevator &car() const;
    Backend *m_backend;
    int m_index;
};

// Runs the Group against the wall clock (scaled for slow motion) while
// anything is happening, and shows it to QML: the hoistway with every car,
// and the selected car's controller, selector, drive and load. The clock
// stops once the machine is at rest, so an idle window does no work.
class Backend : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantList profiles READ profilesList CONSTANT)
    Q_PROPERTY(int profileIndex READ profileIndex NOTIFY configChanged)
    Q_PROPERTY(QString profileId READ profileId NOTIFY configChanged)
    Q_PROPERTY(int carCount READ carCount NOTIFY configChanged)
    Q_PROPERTY(int selectedCar READ selectedCar NOTIFY configChanged)
    // Both cars, whether the second is in service or not.
    Q_PROPERTY(QList<QObject *> cars READ cars CONSTANT)
    Q_PROPERTY(int floors READ floors NOTIFY configChanged)
    Q_PROPERTY(int minFloors READ minFloors CONSTANT)
    Q_PROPERTY(int maxFloors READ maxFloors CONSTANT)
    Q_PROPERTY(int builtFloors READ builtFloors NOTIFY configChanged)
    Q_PROPERTY(double floorHeight READ floorHeight NOTIFY configChanged)
    Q_PROPERTY(double slowdownDistance READ slowdownDistance NOTIFY frame)
    Q_PROPERTY(double levelingZone READ levelingZone NOTIFY configChanged)
    Q_PROPERTY(double contractSpeed READ contractSpeed NOTIFY configChanged)
    Q_PROPERTY(double minSpeed READ minSpeed NOTIFY configChanged)
    Q_PROPERTY(double maxSpeed READ maxSpeed NOTIFY configChanged)
    // The dispatcher's assignment relays, a row for each car and direction:
    // {car, direction, relays: an index in groupRelays per floor, or -1}.
    Q_PROPERTY(QVariantList dispatchRows READ dispatchRows NOTIFY configChanged)
    Q_PROPERTY(double capacity READ capacity NOTIFY configChanged)
    Q_PROPERTY(QString driveKind READ driveKind NOTIFY configChanged)
    Q_PROPERTY(QString selectorKind READ selectorKind NOTIFY configChanged)

    // What each relay is never changes until the machine does; whether its
    // coil is energized and its armature picked up does, and those are kept
    // apart so QML's delegates are made once and only rebind.
    Q_PROPERTY(QVariantList relays READ relays NOTIFY configChanged)
    Q_PROPERTY(QVariantList carCallRelays READ carCallRelays NOTIFY configChanged)
    Q_PROPERTY(QVariantList floorRelays READ floorRelays NOTIFY configChanged)
    Q_PROPERTY(QVariantList groupRelays READ groupRelays NOTIFY configChanged)
    Q_PROPERTY(QVariantList hallUpRelays READ hallUpRelays NOTIFY configChanged)
    Q_PROPERTY(QVariantList hallDownRelays READ hallDownRelays NOTIFY configChanged)
    Q_PROPERTY(QVariantList relayPicked READ relayPicked NOTIFY relaysChanged)
    Q_PROPERTY(QVariantList relayCoil READ relayCoil NOTIFY relaysChanged)
    Q_PROPERTY(QVariantList groupPicked READ groupPicked NOTIFY relaysChanged)
    Q_PROPERTY(QVariantList groupCoil READ groupCoil NOTIFY relaysChanged)
    // 1 held in by hand, -1 wedged out, 0 left alone.
    Q_PROPERTY(QVariantList relayForced READ relayForced NOTIFY relaysChanged)
    Q_PROPERTY(QVariantList groupForced READ groupForced NOTIFY relaysChanged)
    Q_PROPERTY(QVariantList log READ log NOTIFY logChanged)

    // The selected car, every frame.
    Q_PROPERTY(double time READ time NOTIFY frame)
    Q_PROPERTY(double position READ position NOTIFY frame)
    Q_PROPERTY(double speed READ speed NOTIFY frame)
    Q_PROPERTY(double generatorVoltage READ generatorVoltage NOTIFY frame)
    Q_PROPERTY(double mgSpeed READ mgSpeed NOTIFY frame)
    Q_PROPERTY(double door READ door NOTIFY frame)
    Q_PROPERTY(double carriage READ carriage NOTIFY frame)
    Q_PROPERTY(int advancerFloor READ advancerFloor NOTIFY frame)
    Q_PROPERTY(int indicatorFloor READ indicatorFloor NOTIFY frame)
    Q_PROPERTY(bool pawlEngaged READ pawlEngaged NOTIFY frame)
    Q_PROPERTY(int lantern READ lantern NOTIFY frame)
    Q_PROPERTY(double load READ load NOTIFY frame)
    Q_PROPERTY(int passengers READ passengers NOTIFY frame)
    Q_PROPERTY(double stretch READ stretch NOTIFY frame)
    Q_PROPERTY(double sillError READ sillError NOTIFY frame)
    Q_PROPERTY(double motorCurrent READ motorCurrent NOTIFY frame)
    Q_PROPERTY(double motorHeat READ motorHeat NOTIFY frame)
    Q_PROPERTY(double fuseHeat READ fuseHeat NOTIFY frame)
    Q_PROPERTY(bool fusesBlown READ fusesBlown NOTIFY frame)
    Q_PROPERTY(bool overloadTripped READ overloadTripped NOTIFY frame)
    Q_PROPERTY(bool governorTripped READ governorTripped NOTIFY frame)
    Q_PROPERTY(bool safetiesSet READ safetiesSet NOTIFY frame)
    Q_PROPERTY(bool safetySwitchOpen READ safetySwitchOpen NOTIFY frame)
    Q_PROPERTY(bool finalLimit READ finalLimit NOTIFY frame)
    Q_PROPERTY(bool brakeSlipping READ brakeSlipping NOTIFY frame)
    // Every car, every frame, for the hoistway.
    Q_PROPERTY(QVariantList carPositions READ carPositions NOTIFY frame)
    Q_PROPERTY(QVariantList carDoors READ carDoors NOTIFY frame)
    Q_PROPERTY(QVariantList carLanterns READ carLanterns NOTIFY frame)
    Q_PROPERTY(QVariantList carIndicators READ carIndicators NOTIFY frame)
    Q_PROPERTY(QVariantList carDirections READ carDirections NOTIFY frame)
    Q_PROPERTY(QVariantList carPassengers READ carPassengers NOTIFY frame)
    Q_PROPERTY(QVariantList waiting READ waiting NOTIFY frame)

    Q_PROPERTY(bool stopSwitch READ stopSwitch NOTIFY controlsChanged)
    Q_PROPERTY(bool inspection READ inspection NOTIFY controlsChanged)
    Q_PROPERTY(int inspectionRun READ inspectionRun NOTIFY controlsChanged)
    Q_PROPERTY(double ratedSpeed READ ratedSpeed NOTIFY controlsChanged)
    // The ride, as adjusted: acceleration and deceleration in m/s², jerk in
    // m/s³, and the range each can be set over.
    Q_PROPERTY(double acceleration READ acceleration NOTIFY controlsChanged)
    Q_PROPERTY(double deceleration READ deceleration NOTIFY controlsChanged)
    Q_PROPERTY(double jerk READ jerk NOTIFY controlsChanged)
    Q_PROPERTY(double minRate READ minRate CONSTANT)
    Q_PROPERTY(double maxRate READ maxRate CONSTANT)
    Q_PROPERTY(double minJerk READ minJerk CONSTANT)
    Q_PROPERTY(double maxJerk READ maxJerk CONSTANT)
    Q_PROPERTY(double extraLoad READ extraLoad NOTIFY controlsChanged)
    Q_PROPERTY(double ropeWear READ ropeWear NOTIFY controlsChanged)
    Q_PROPERTY(double brakeWear READ brakeWear NOTIFY controlsChanged)
    Q_PROPERTY(double wear READ wear NOTIFY controlsChanged)
    Q_PROPERTY(bool breakdowns READ breakdowns NOTIFY controlsChanged)
    // What has failed on the selected car that needs the mechanic: each
    // {kind: "lock" | "coil" | "brake", relay: the burnt coil's name}.
    Q_PROPERTY(QVariantList faults READ faults NOTIFY frame)
    Q_PROPERTY(bool passengersOn READ passengersOn NOTIFY controlsChanged)
    Q_PROPERTY(bool soundOn READ soundOn NOTIFY controlsChanged)
    Q_PROPERTY(bool soundWorks READ soundWorks NOTIFY controlsChanged)
    Q_PROPERTY(bool paused READ paused NOTIFY controlsChanged)
    Q_PROPERTY(double timeScale READ timeScale NOTIFY controlsChanged)
    Q_PROPERTY(bool clockRunning READ clockRunning NOTIFY controlsChanged)

public:
    explicit Backend(QObject *parent = nullptr);
    ~Backend() override;

    QVariantList profilesList() const;
    int profileIndex() const { return m_group.profileIndex(); }
    QString profileId() const { return QString::fromStdString(m_group.profile().id); }
    int carCount() const { return m_group.carCount(); }
    int selectedCar() const { return m_selected; }
    QList<QObject *> cars() const { return m_carViews; }
    int floors() const { return m_group.profile().floors; }
    int minFloors() const { return MinFloors; }
    int maxFloors() const { return MaxFloors; }
    // How many floors this machine was installed for, as it came.
    int builtFloors() const { return profiles()[m_group.profileIndex()].floors; }
    double floorHeight() const { return m_group.profile().floorHeight; }
    double slowdownDistance() const { return car().slowdownDistance(); }
    double levelingZone() const { return m_group.profile().levelingZone; }
    double contractSpeed() const { return m_group.profile().contractSpeed; }
    double minSpeed() const { return m_group.profile().minSpeed; }
    double maxSpeed() const { return m_group.profile().maxSpeed; }
    QVariantList dispatchRows() const { return m_dispatchRows; }
    double capacity() const { return m_group.profile().capacity; }
    QString driveKind() const;
    QString selectorKind() const;

    QVariantList relays() const { return m_relays[m_selected]; }
    QVariantList carCallRelays() const { return m_carCallRelays[m_selected]; }
    QVariantList floorRelays() const { return m_floorRelays[m_selected]; }
    QVariantList groupRelays() const { return m_groupRelays; }
    QVariantList hallUpRelays() const { return m_hallUpRelays; }
    QVariantList hallDownRelays() const { return m_hallDownRelays; }
    QVariantList relayPicked() const { return m_picked[m_selected]; }
    QVariantList relayCoil() const { return m_coil[m_selected]; }
    QVariantList groupPicked() const { return m_groupPicked; }
    QVariantList groupCoil() const { return m_groupCoil; }
    QVariantList relayForced() const { return m_forced[m_selected]; }
    QVariantList groupForced() const { return m_groupForced; }
    QVariantList log() const { return m_log; }

    double time() const { return m_group.time(); }
    double position() const { return car().position(); }
    double speed() const { return car().carSpeed(); }
    double generatorVoltage() const { return car().generatorVoltage(); }
    double mgSpeed() const { return car().mgSpeed(); }
    double door() const { return car().door(); }
    double carriage() const { return car().carriage(); }
    int advancerFloor() const { return car().advancerFloor(); }
    int indicatorFloor() const { return car().indicatorFloor(); }
    bool pawlEngaged() const { return car().pawlEngaged(); }
    int lantern() const { return car().lantern(); }
    double load() const { return car().load(); }
    int passengers() const { return car().passengers(); }
    double stretch() const { return car().stretch(); }
    double sillError() const;
    double motorCurrent() const { return car().motorCurrent(); }
    double motorHeat() const { return car().motorHeat(); }
    double fuseHeat() const { return car().fuseHeat(); }
    bool fusesBlown() const { return car().fusesBlown(); }
    bool overloadTripped() const { return car().overloadTripped(); }
    bool governorTripped() const { return car().governorTripped(); }
    bool safetiesSet() const { return car().safetiesSet(); }
    bool safetySwitchOpen() const { return car().safetySwitchOpen(); }
    bool finalLimit() const { return car().finalLimit(); }
    bool brakeSlipping() const { return car().brakeSlip() > 0; }
    QVariantList carPositions() const;
    QVariantList carDoors() const;
    QVariantList carLanterns() const;
    QVariantList carIndicators() const;
    QVariantList carDirections() const;
    QVariantList carPassengers() const;
    QVariantList waiting() const;

    bool stopSwitch() const { return car().stopSwitch(); }
    bool inspection() const { return car().inspection(); }
    int inspectionRun() const { return car().inspectionRun(); }
    double ratedSpeed() const { return m_group.ratedSpeed(); }
    double acceleration() const { return m_group.ride().acceleration; }
    double deceleration() const { return m_group.ride().deceleration; }
    double jerk() const { return m_group.ride().jerk; }
    double minRate() const { return MinRate; }
    double maxRate() const { return MaxRate; }
    double minJerk() const { return MinJerk; }
    double maxJerk() const { return MaxJerk; }
    double extraLoad() const { return m_extraLoad[m_selected]; }
    double ropeWear() const { return m_ropeWear[m_selected]; }
    double brakeWear() const { return m_brakeWear[m_selected]; }
    double wear() const { return m_wear[m_selected]; }
    bool breakdowns() const { return m_group.breakdowns(); }
    QVariantList faults() const;
    bool passengersOn() const { return m_group.passengers(); }
    bool soundOn() const { return m_soundOn; }
    bool soundWorks() const;
    bool paused() const { return m_paused; }
    double timeScale() const { return m_timeScale; }
    // Whether the window should drive the machine with its frames: while
    // anything moves, and not while paused.
    bool clockRunning() const { return m_running; }

    // What a relay, a machine is, in words (core/descriptions.h).
    Q_INVOKABLE QString describe(const QString &name, int floor) const;
    Q_INVOKABLE QString machineName(const QString &id) const;
    Q_INVOKABLE QString machineDescription(const QString &id) const;

    Q_INVOKABLE void carCall(int floor);
    Q_INVOKABLE void hallCall(int floor, int direction);
    Q_INVOKABLE void doorOpen();
    Q_INVOKABLE void doorClose();
    Q_INVOKABLE void toggleStopSwitch();
    Q_INVOKABLE void togglePause();
    Q_INVOKABLE void slower();
    Q_INVOKABLE void faster();
    Q_INVOKABLE void reset();
    // A few hall and car calls at random, like a building at a busy hour.
    Q_INVOKABLE void traffic();
    Q_INVOKABLE void setProfile(int index);
    Q_INVOKABLE void setFloors(int floors);
    Q_INVOKABLE void setCarCount(int cars);
    Q_INVOKABLE void selectCar(int car);
    Q_INVOKABLE void setExtraLoad(double kg);
    Q_INVOKABLE void setRopeWear(double wear);
    Q_INVOKABLE void setBrakeWear(double wear);
    Q_INVOKABLE void setWear(double wear);
    Q_INVOKABLE void toggleBreakdowns();
    // The mechanic, for whatever has failed on the selected car.
    Q_INVOKABLE void repair();
    // One fault seen to: its kind as faults() lists it, and a burnt coil's relay.
    Q_INVOKABLE void repairFault(const QString &kind, int relay = -1);
    Q_INVOKABLE void togglePassengers();
    Q_INVOKABLE void setSoundOn(bool on);
    // A hand on a relay's armature: hold it in (1), wedge it out (-1), or
    // let it go (0). The group's relays, or the selected car's.
    Q_INVOKABLE void forceRelay(bool group, int index, int how);
    Q_INVOKABLE void releaseRelays();
    Q_INVOKABLE void setRatedSpeed(double metersPerSecond);
    Q_INVOKABLE void setAcceleration(double rate);
    Q_INVOKABLE void setDeceleration(double rate);
    Q_INVOKABLE void setJerk(double jerk);
    Q_INVOKABLE void toggleInspection();
    // Holding the car-top UP (1) or DOWN (-1) button, or neither (0).
    Q_INVOKABLE void inspectionRunning(int direction);
    Q_INVOKABLE void replaceFuses();
    Q_INVOKABLE void resetOverload();
    Q_INVOKABLE void resetGovernor();
    Q_INVOKABLE void resetSafetySwitch();

    // The same, for a given car.
    void carCallOn(int car, int floor);
    void doorOpenOn(int car);
    void doorCloseOn(int car);
    void toggleStopSwitchOn(int car);
    void toggleInspectionOn(int car);
    void inspectionRunningOn(int car, int direction);
    void forceCarRelay(int car, int index, int how);

    // One frame of the display's, this many seconds after the last: the
    // window calls it once per frame it shows while the clock runs, so the
    // machine moves in step with the screen's refresh.
    Q_INVOKABLE void tick(double seconds);
    // Runs the machine for this many simulated seconds at once, for tests.
    void advance(double seconds);
    const Group &group() const { return m_group; }
    Group &group() { return m_group; }

signals:
    void frame();
    void configChanged();
    void relaysChanged();
    void logChanged();
    void controlsChanged();

private:
    friend class CarView;
    const Elevator &car() const { return m_group.car(m_selected); }
    Elevator &car() { return m_group.car(m_selected); }
    void wake();
    void rebuild();
    void publish();
    void sound(const std::vector<RelayEvent> &events);

    Group m_group;
    int m_selected = 0;
    std::array<double, 2> m_extraLoad{};
    std::array<double, 2> m_ropeWear{};
    std::array<double, 2> m_brakeWear{};
    std::array<double, 2> m_wear{};
    bool m_running = false;
    QList<QObject *> m_carViews;
    std::array<QVariantList, 2> m_relays, m_carCallRelays, m_floorRelays, m_floorRows;
    QVariantList m_groupRelays, m_hallUpRelays, m_hallDownRelays;
    std::array<QVariantList, 2> m_picked, m_coil, m_forced, m_burnt;
    QVariantList m_groupPicked, m_groupCoil, m_groupForced;
    QVariantList m_dispatchRows;
    std::array<int, 2> m_lanterns{};
    std::array<bool, 2> m_blown{};
    std::array<bool, 2> m_governors{};
    QVariantList m_log;
    bool m_paused = false;
    double m_timeScale = 1.0;
    bool m_soundOn = false;
    std::unique_ptr<Sound> m_sound;
};
