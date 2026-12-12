import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3
import QtQuick.Layouts
import QtQml

ApplicationWindow {
    id: win
    width: 1480
    height: 940
    minimumWidth: 1200
    minimumHeight: 800
    visible: true
    title: "Relay Lift"
    color: Appearance.window
    palette.accent: Appearance.accent

    menuBar: MenuBar {
        Menu {
            title: "&File"
            Action { text: "&Reset the Machine"; shortcut: "Ctrl+R"; onTriggered: backend.reset() }
            MenuSeparator {}
            Action { text: "E&xit"; onTriggered: win.close() }
        }
        Menu {
            title: "&Machine"
            Action { text: "&Pause or Resume"; shortcut: "Space"; onTriggered: backend.togglePause() }
            Action { text: "&Sound"; shortcut: "A"; checkable: true; checked: backend.soundOn; onTriggered: backend.setSoundOn(checked) }
            MenuSeparator {}
            Action { text: "Take Your &Hands Off Every Relay"; shortcut: "H"; onTriggered: backend.releaseRelays() }
        }
        Menu {
            title: "&Help"
            Action { text: "&Keyboard Shortcuts"; shortcut: "F1"; onTriggered: help.opened ? help.close() : help.open() }
            MenuSeparator {}
            Action { text: "&About Relay Lift"; onTriggered: about.open() }
        }
    }

    // Opens where it was last closed, at the same size, maximized if it was.
    WindowState { window: win }

    // The machine steps once for every frame the screen shows, timed by its
    // refresh rather than a clock of its own, so each frame moves the cars
    // by the same amount at 60 Hz, 70 Hz or 144 Hz alike.
    FrameAnimation {
        running: backend.clockRunning
        onTriggered: backend.tick(frameTime)
    }

    AboutDialog {
        id: about
        appName: win.title
        description: "A relay-logic elevator and its mechanical floor selector, simulated relay by relay, from the hall buttons to the motor-generator drive."
        onClosed: content.forceActiveFocus()
    }

    readonly property int headerHeight: 50
    readonly property var groups: [
        { key: "safety", title: "Safety and power" },
        { key: "drive", title: "Direction and drive" },
        { key: "selector", title: "Selector and stopping" },
        { key: "doors", title: "Doors" }
    ]
    readonly property bool anyForced: backend.groupForced.some(f => f !== 0)
                                      || backend.cars.slice(0, backend.carCount).some(car => car.relayForced.some(f => f !== 0))
    // Two cars' selectors and controllers side by side need a wide window
    // (a 2560-pixel screen holds them); in a narrower one the window scrolls.
    readonly property int duplexWidth: 2440
    // Feet per minute, the way these machines were rated.
    readonly property real fpm: 196.85
    readonly property real feet: 3.28084
    readonly property real inches: 39.3701
    readonly property real pounds: 2.20462
    readonly property bool acDrive: backend.driveKind === "ac"
    // The all-relay car's panel holds half as many relays again: the
    // smallest cards, so the sequence log keeps its room.
    readonly property bool manyRelays: backend.selectorKind === "relay"
    // The car station's buttons: up to ten floors in rows of five, then in
    // three rows as the building grows, narrower and lower to fit.
    readonly property int stationColumns: backend.floors <= 10 ? 5 : backend.floors <= 12 ? 6 : Math.ceil(backend.floors / 3)
    readonly property int stationButtonWidth: backend.floors <= 10 ? 40 : Math.min(40, Math.floor((226 - 4 * (stationColumns - 1)) / stationColumns))
    readonly property int stationButtonHeight: backend.floors > 12 ? 22 : 28
    readonly property int stationHeight: backend.floors > 12 ? 188 : 176

    function number(value, decimals) { return Number(value).toLocaleString(Qt.locale(), 'f', decimals || 0) }
    function carLetter(car) { return car === 0 ? "A" : "B" }
    function carPicked(car, name) {
        const relays = car.relays
        for (let i = 0; i < relays.length; ++i)
            if (relays[i].name === name)
                return car.relayPicked[i] === true
        return false
    }

    // The top row's panels: the machine, load and wear, and the machine room.
    readonly property int topHeight: 262

    // A breakdown as the machine room lists it: what has failed, how, in
    // full, and the mechanic's remedy.
    function faultLabel(fault) {
        switch (fault.kind) {
        case "lock": return "Door lock"
        case "coil": return "%1 coil".arg(fault.relay)
        case "brake": return "Brake"
        case "stepper": return "Stepper"
        }
        return "Breakdown"
    }
    function faultValue(fault) {
        switch (fault.kind) {
        case "lock": return "not making"
        case "coil": return "burnt out"
        case "brake": return "dragging"
        case "stepper": return fault.landings > 0 ? fault.landings + (fault.landings === 1 ? " landing high" : " landings high")
                                                  : -fault.landings + (fault.landings === -1 ? " landing low" : " landings low")
        }
        return "none"
    }
    function faultHint(fault) {
        switch (fault.kind) {
        case "lock": return "A door lock contact isn't making: the car won't start, and the doors reopen now and then to wipe it."
        case "coil": return "The %1 coil has burnt out: energized, its armature stays out.".arg(fault.relay)
        case "brake": return "The brake isn't lifting clear: it drags, and the motor heats."
        case "stepper": return "The stepper is out of step with the car, and the controller can't tell: the reset switch at the top or bottom landing puts it right, or the mechanic by hand."
        }
        return ""
    }
    function faultAction(fault) {
        switch (fault.kind) {
        case "coil": return "Replace"
        case "stepper": return "Reset"
        }
        return "Repair"
    }

    function machineName(id) {
        switch (id) {
        case "otis": return "Otis, 1950s"
        case "westinghouse": return "Westinghouse, 1960s"
        case "ac": return "Two-speed AC"
        case "relay": return "Stepped selector, 1960s"
        }
        return id
    }
    function machineDescription(id) {
        switch (id) {
        case "otis": return "Tape-driven selector with a motor-driven advancer; Ward-Leonard drive with three accelerating contactors, notched back down by the selector; inductor leveling and releveling."
        case "westinghouse": return "Selsyn-driven selector whose advance carriage is caught by a stop pawl, the closing gap shaping a smooth slowdown; regulated generator drive."
        case "ac": return "No MG set: a two-speed AC motor, slowed and stopped by hoistway cams, with floor relays notched on by the cams. No releveling."
        case "relay": return "A stepping switch on the controller for a selector, notched a floor at a time by vanes in the hoistway that are all alike, and reset at the top and bottom landings; relays for the rest, with floor, stop and lantern relays at every landing; Ward-Leonard drive with five accelerating contactors and a wye-delta MG starter."
        }
        return ""
    }

    function describe(name, floor) {
        const floorName = number(floor + 1)
        if (/^[AB][0-9]+[UD]$/.test(name))
            return (name.endsWith("U") ? "Assignment relay: the dispatcher has given the up hall call at floor %1 to car %2"
                                       : "Assignment relay: the dispatcher has given the down hall call at floor %1 to car %2")
                   .arg(floorName).arg(name[0])
        if (/^[0-9]+C$/.test(name))
            return "Car call relay for floor %1, latched by its button and released when the car answers it".arg(floorName)
        if (/^[0-9]+U$/.test(name))
            return "Up hall call relay for floor %1".arg(floorName)
        if (/^[0-9]+D$/.test(name))
            return "Down hall call relay for floor %1".arg(floorName)
        if (/^[0-9]+FL$/.test(name))
            return backend.selectorKind === "relay"
                   ? "Floor relay for floor %1: picked up through the stepping switch's floor deck while the stepper stands at floor %1; lights the position indicator".arg(floorName)
                   : "Floor relay for floor %1: notched on by the hoistway cams, it marks the floor the car is bound for".arg(floorName)
        if (/^[0-9]+US$/.test(name))
            return "Up stop relay for floor %1: a car call there, or an up hall call this car may answer; with the stepper notched to floor %1 going up, it picks up the stopping relay".arg(floorName)
        if (/^[0-9]+DS$/.test(name))
            return "Down stop relay for floor %1: a car call there, or a down hall call this car may answer; with the stepper notched to floor %1 going down, it picks up the stopping relay".arg(floorName)
        if (/^[0-9]+UL$/.test(name))
            return "Up lantern relay for floor %1: lights the up hall lantern there, and strikes its gong once, as the car stops to leave going up".arg(floorName)
        if (/^[0-9]+DL$/.test(name))
            return "Down lantern relay for floor %1: lights the down hall lantern there, and strikes its gong twice, as the car stops to leave going down".arg(floorName)
        switch (name) {
        case "PH": return "Phase relay: proves all three phases of the line are there, the right way round; the safety string runs through it"
        case "MGY": return "Wye starting contactor: starts the MG set's motor in wye, on reduced current"
        case "MGD": return "Delta running contactor: after a timed transfer, runs the MG set's motor in delta; the wye contactor drops out"
        case "RUN": return "Run relay: a direction switch is in; feeds the high-speed relay"
        case "BKX": return "Brake holding relay: once the brake has lifted on full voltage, cuts its coil to a holding voltage"
        case "HS": return "High-speed relay: in from the start of a run until the slowdown; the last accelerating contactor runs through it"
        case "4A": return "Fourth accelerating contactor: shorts the next step of field resistance; dropped by the first slowdown step relay"
        case "5A": return "Fifth accelerating contactor: full field, rated speed; drops with the high-speed relay at the slowdown"
        case "UV": return "Up notching relay: the car-top notching switch is on an up notching vane, about a slowdown distance below a landing; it notches the stepper up a landing. The vanes are all alike: only the stepper counts the landings"
        case "DV": return "Down notching relay: the car-top notching switch is on a down notching vane, about a slowdown distance above a landing; it notches the stepper down a landing. The vanes are all alike: only the stepper counts the landings"
        case "SNU": return "Up notching magnet: pulls the stepping switch's ratchet round one landing up; at the top landing the reset switch has it interrupt itself and pull again until the stepper is there too"
        case "SND": return "Down notching magnet: pulls the stepping switch's ratchet round one landing down; at the bottom landing the reset switch has it interrupt itself and pull again until the stepper is there too"
        case "UTR": return "Up terminal reset relay: the car is at the top landing; drives the stepper up to the top landing wherever it stands, and holds the car there until it is"
        case "DTR": return "Down terminal reset relay: the car is at the bottom landing; drives the stepper down to the bottom landing wherever it stands, and holds the car there until it is"
        case "HR": return "Homing relay: the car can't trust its stepper (moved on inspection, or left between landings); takes it down to the bottom landing, answering nothing, to have the stepper reset"
        case "SV4": return "First slowdown step relay: sealed in at its vane, most of a slowdown distance out; drops the fourth accelerating contactor"
        case "SV3": return "Second slowdown step relay: sealed in at three quarters of a slowdown distance out; drops the third accelerating contactor"
        case "SV2": return "Third slowdown step relay: sealed in nearer the floor; drops the second accelerating contactor"
        case "SV1": return "Last slowdown step relay: sealed in at half a slowdown distance out; drops the first accelerating contactor, down to leveling"
        case "CA": return "Calls above relay: a call waits above the car, through the chain of floor relay contacts; sets the up preference"
        case "CB": return "Calls below relay: a call waits below the car; sets the down preference"
        case "UTS": return "Up terminal slowdown switch: opens near the top of the hoistway, and slows the car for the top landing if the stepper hasn't, whatever the stepper says"
        case "DTS": return "Down terminal slowdown switch: opens near the bottom of the hoistway, and slows the car for the bottom landing if the stepper hasn't, whatever the stepper says"
        case "DZ": return "Door zone relay: the car is within a landing's leveling vane, where the doors may open"
        case "DOL": return "Door open limit relay: the doors are fully open; starts the dwell timer"
        case "PE": return "Light ray relay: someone is crossing the doorway; holds the dwell timer off, and a moment after they are through"
        case "SAF": return "Safety relay: the car stop switch, motor overload relay, governor switch, car safety switch and final limits in series"
        case "OL": return "Motor overload relay: a thermal element that trips on a long overloaded run and stays open until it has cooled and is reset by hand"
        case "GOV": return "Governor switch relay: the overspeed governor's switch, which opens a little below its tripping speed and stays open until reset by hand"
        case "INS": return "Inspection relay: the car-top switch is on inspection; automatic operation is cut out and the car moves only while a button is held"
        case "GS": return "Gate switch relay: the car door is fully closed"
        case "DL": return "Door lock relay: the hoistway door interlocks are proved locked"
        case "MG": return "Motor-generator starter: starts the MG set on demand and keeps it running on an idle timer"
        case "GR": return "Generator ready relay: the MG set is up to speed"
        case "UP": return "Up preference: there are calls above, or the lantern shows up, so the car will travel up"
        case "DP": return "Down preference: there are calls below, or the lantern shows down, so the car will travel down"
        case "U": return "Up direction switch: sets the drive for up travel and holds itself in until the stop"
        case "D": return "Down direction switch: sets the drive for down travel and holds itself in until the stop"
        case "BK": return "Brake contactor: lifts the brake while a direction switch is in"
        case "1A": return "First accelerating contactor: shorts a step of generator field resistance, timed by its dashpot; the last to drop on the slowdown"
        case "2A": return "Second accelerating contactor: shorts the next step of field resistance; dropped by a selector contact during the slowdown"
        case "3A": return "Third accelerating contactor: full field, rated speed; the first to drop at the slowdown point"
        case "F": return "Fast-winding contactor: runs the motor on its high-speed winding"
        case "S": return "Slow-winding contactor: the slow winding brakes the car to a quarter speed for the stop, and runs it on inspection"
        case "AM": return backend.selectorKind === "selsyn"
                   ? "Advance motor relay: runs the advance carriage out to its lead ahead of the synchronous carriage"
                   : "Advancer motor relay: drives the selector's advancer carriage to the next floor bar, once the doors are closed and locked and the car is ready to run"
        case "ST": return backend.selectorKind === "relay"
                   ? "Stopping relay: the stepper has notched to a floor whose stop relay is in, or with nothing beyond it, while the notching switch is still on its vane; the car will stop there"
                   : "Stopping relay: the advancer's brushes found a reason to stop at their floor; the lantern there lights"
        case "SD": return backend.selectorKind === "cams"
                   ? "Slowdown relay: the car-top switch met the slowdown cam of a floor with a call; transfers to the slow winding"
                   : backend.selectorKind === "relay"
                     ? "Slowdown relay: with the stopping relay in, the car reached the floor's slowdown point, or a terminal slowdown switch opened; drops the high-speed relay and arms the slowdown steps"
                     : "Slowdown relay: the crosshead's cam reached the floor bar's slowdown contact; starts notching the accelerating contactors out"
        case "UPL": return "Up pawl relay: projects the stop pawl to catch the next floor-stop unit going up"
        case "DPL": return "Down pawl relay: projects the stop pawl to catch the next floor-stop unit going down"
        case "LU": return "Up leveling inductor relay: the car is below the landing, inside the leveling zone"
        case "LD": return "Down leveling inductor relay: the car is above the landing, inside the leveling zone"
        case "RL": return "Releveling relay: the ropes have let the car off the sill; after a moment to settle, it levels the car back, doors open or not"
        case "DO": return "Door open relay: runs the door operator open"
        case "DT": return "Door dwell timer: holds the doors open, longer for a hall call, and while people cross the sill"
        case "DC": return "Door close relay: runs the door operator closed"
        case "ISA": return "Car A in service: on automatic operation with its safety string made up; the dispatcher may give it calls"
        case "ISB": return "Car B in service: on automatic operation with its safety string made up; the dispatcher may give it calls"
        case "PA": return "Car A parked at the lobby: it leaves hall calls to the free car"
        case "PB": return "Car B parked at the lobby: it leaves hall calls to the free car"
        case "HT": return "Hall call timer: when calls have waited 20 seconds with a car parked, the dispatcher brings the parked car in too"
        }
        return ""
    }

    // Single keys are free for shortcuts: nothing in the window takes typing.
    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "O"; onActivated: backend.doorOpen() }
    Shortcut { sequence: "C"; onActivated: backend.doorClose() }
    Shortcut { sequence: "S"; onActivated: backend.toggleStopSwitch() }
    Shortcut { sequence: "I"; onActivated: backend.toggleInspection() }
    Shortcut { sequence: "T"; onActivated: backend.traffic() }
    Shortcut { sequence: "P"; onActivated: backend.togglePassengers() }
    Shortcut { sequence: "PgUp"; onActivated: backend.setFloors(backend.floors + 1) }
    Shortcut { sequence: "PgDown"; onActivated: backend.setFloors(backend.floors - 1) }
    Shortcut { sequence: "M"; onActivated: backend.setProfile((backend.profileIndex + 1) % backend.profiles.length) }
    Shortcut { sequence: "G"; onActivated: backend.setCarCount(backend.carCount === 1 ? 2 : 1) }
    Shortcut { sequence: "Tab"; enabled: backend.carCount > 1; onActivated: backend.selectCar(1 - backend.selectedCar) }
    Shortcut { sequence: "="; onActivated: backend.setExtraLoad(backend.extraLoad + 200 / win.pounds) }
    Shortcut { sequence: "+"; onActivated: backend.setExtraLoad(backend.extraLoad + 200 / win.pounds) }
    Shortcut { sequence: "-"; onActivated: backend.setExtraLoad(backend.extraLoad - 200 / win.pounds) }
    Shortcut { sequence: "W"; onActivated: backend.setRopeWear(backend.ropeWear + 0.1) }
    Shortcut { sequence: "Shift+W"; onActivated: backend.setRopeWear(backend.ropeWear - 0.1) }
    Shortcut { sequence: "L"; onActivated: backend.setBrakeWear(backend.brakeWear + 0.1) }
    Shortcut { sequence: "Shift+L"; onActivated: backend.setBrakeWear(backend.brakeWear - 0.1) }
    Shortcut { sequence: "Y"; onActivated: backend.setWear(backend.wear + 0.1) }
    Shortcut { sequence: "Shift+Y"; onActivated: backend.setWear(backend.wear - 0.1) }
    Shortcut { sequence: "B"; onActivated: backend.toggleBreakdowns() }
    Shortcut { sequence: "U"; onActivated: backend.setAcceleration(backend.acceleration + 0.25 / win.feet) }
    Shortcut { sequence: "Shift+U"; onActivated: backend.setAcceleration(backend.acceleration - 0.25 / win.feet) }
    Shortcut { sequence: "D"; onActivated: backend.setDeceleration(backend.deceleration + 0.25 / win.feet) }
    Shortcut { sequence: "Shift+D"; onActivated: backend.setDeceleration(backend.deceleration - 0.25 / win.feet) }
    Shortcut { sequence: "J"; enabled: !win.acDrive; onActivated: backend.setJerk(backend.jerk + 0.5 / win.feet) }
    Shortcut { sequence: "Shift+J"; enabled: !win.acDrive; onActivated: backend.setJerk(backend.jerk - 0.5 / win.feet) }
    Shortcut { sequence: "K"; onActivated: backend.repair() }
    Shortcut { sequence: "."; onActivated: backend.setRatedSpeed(backend.ratedSpeed + 25 / win.fpm) }
    Shortcut { sequence: ","; onActivated: backend.setRatedSpeed(backend.ratedSpeed - 25 / win.fpm) }
    Shortcut { sequence: "F"; onActivated: backend.replaceFuses() }
    Shortcut { sequence: "E"; onActivated: backend.resetOverload() }
    Shortcut { sequence: "R"; onActivated: backend.resetGovernor() }
    Shortcut { sequence: "X"; onActivated: backend.resetSafetySwitch() }
    Shortcut { sequence: "["; onActivated: backend.slower() }
    Shortcut { sequence: "]"; onActivated: backend.faster() }
    Instantiator {
        model: 10
        delegate: QtObject {
            required property int index
            readonly property string key: String((index + 1) % 10)
            property Shortcut car: Shortcut {
                sequence: key
                enabled: index < backend.floors
                onActivated: backend.carCall(index)
            }
            property Shortcut up: Shortcut {
                sequence: "Ctrl+" + key
                enabled: index < backend.floors
                onActivated: backend.hallCall(index, 1)
            }
            property Shortcut down: Shortcut {
                sequence: "Alt+" + key
                enabled: index < backend.floors
                onActivated: backend.hallCall(index, -1)
            }
        }
    }

    Item {
        id: content
        anchors.fill: parent
        focus: true

        // The car-top inspection buttons are held down: a Shortcut only knows
        // a press, so the arrow keys are read here, press and release.
        Keys.onPressed: event => {
            if (event.isAutoRepeat)
                return
            if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                backend.inspectionRunning(event.key === Qt.Key_Up ? 1 : -1)
                event.accepted = true
            }
        }
        Keys.onReleased: event => {
            if (event.isAutoRepeat)
                return
            if (event.key === Qt.Key_Up || event.key === Qt.Key_Down) {
                backend.inspectionRunning(0)
                event.accepted = true
            }
        }

        Flickable {
            id: scroller
            anchors.fill: parent
            contentWidth: Math.max(width, backend.carCount > 1 ? win.duplexWidth : 0)
            contentHeight: height
            interactive: contentWidth > width
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            ScrollBar.horizontal: ScrollBar { policy: scroller.interactive ? ScrollBar.AlwaysOn : ScrollBar.AsNeeded }

            RowLayout {
                x: 12
                y: 12
                width: scroller.contentWidth - 24
                height: scroller.contentHeight - 24 - (scroller.interactive ? 8 : 0)
                spacing: 12

                Panel {
                    title: "Hoistway"
                    Layout.preferredWidth: backend.carCount > 1 ? 250 : 200
                    Layout.fillHeight: true

                    // How many floors the building has, beside the hoistway.
                    Stepper {
                        objectName: "floors"
                        x: parent.width - width
                        y: -29
                        value: backend.floors
                        from: backend.minFloors
                        to: backend.maxFloors
                        hint: "Floors in the building; this machine was built for %1".arg(win.number(backend.builtFloors))
                        onChanged: wanted => backend.setFloors(wanted)
                    }

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 8

                        // The car position indicators, driven from the selector.
                        // The header is as tall as the selector's, so the landings
                        // and the floor bars line up across the two panels.
                        RowLayout {
                            Layout.alignment: Qt.AlignHCenter
                            Layout.preferredHeight: win.headerHeight
                            spacing: 16
                            Repeater {
                                model: backend.carCount
                                delegate: RowLayout {
                                    id: indicator
                                    required property int index
                                    readonly property int direction: backend.carDirections[index] || 0
                                    spacing: 4
                                    Label {
                                        text: "▼"
                                        font.pixelSize: 14
                                        color: indicator.direction < 0 ? Appearance.red : Appearance.stroke
                                    }
                                    Label {
                                        objectName: "indicator" + indicator.index
                                        text: win.number((backend.carIndicators[indicator.index] || 0) + 1)
                                        font.pixelSize: 26
                                        font.bold: true
                                        color: Appearance.orange
                                    }
                                    Label {
                                        text: "▲"
                                        font.pixelSize: 14
                                        color: indicator.direction > 0 ? Appearance.green : Appearance.stroke
                                    }
                                }
                            }
                        }
                        HoistwayView {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                        }
                    }
                }

                Repeater {
                    model: backend.carCount
                    delegate: SelectorPanel {
                        required property int index
                        car: backend.cars[index]
                    }
                }


                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 12

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 12

                        Panel {
                            title: "Machine"
                            Layout.fillWidth: true
                            Layout.minimumWidth: 330
                            Layout.preferredHeight: win.topHeight

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 4
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8
                                    ComboBox {
                                        id: machine
                                        objectName: "machine"
                                        Layout.fillWidth: true
                                        Layout.maximumWidth: 300
                                        implicitHeight: 40
                                        focusPolicy: Qt.NoFocus
                                        model: backend.profiles.map(p => win.machineName(p.id))
                                        currentIndex: backend.profileIndex
                                        onActivated: index => backend.setProfile(index)
                                        hoverEnabled: true
                                        ToolTip.visible: hovered && !popup.visible
                                        ToolTip.delay: 400
                                        ToolTip.text: win.machineDescription(backend.profileId)
                                    }
                                }
                                RowLayout {
                                    spacing: 6
                                    Toggle {
                                        objectName: "twoCars"
                                        text: backend.carCount > 1 ? "Two cars" : "One car"
                                        on: backend.carCount > 1
                                        onClicked: backend.setCarCount(backend.carCount === 1 ? 2 : 1)
                                    }
                                    Toggle {
                                        objectName: "passengers"
                                        text: "Passengers"
                                        on: backend.passengersOn
                                        onClicked: backend.togglePassengers()
                                    }
                                    Toggle {
                                        objectName: "breakdowns"
                                        text: "Breakdowns"
                                        on: backend.breakdowns
                                        onClicked: backend.toggleBreakdowns()
                                    }
                                    Toggle {
                                        objectName: "sound"
                                        text: backend.soundWorks ? "Sound" : "No sound device"
                                        on: backend.soundOn && backend.soundWorks
                                        onClicked: backend.setSoundOn(!backend.soundOn)
                                    }
                                }
                                SliderLine {
                                    id: speedSlider
                                    objectName: "speedSlider"
                                    label: "Rated speed"
                                    from: backend.minSpeed
                                    to: backend.maxSpeed
                                    stepSize: 25 / win.fpm
                                    reading: "%1 ft/min".arg(win.number(value * win.fpm))
                                    onMoved: backend.setRatedSpeed(value)
                                }
                                SliderLine {
                                    id: accelSlider
                                    objectName: "accelSlider"
                                    label: "Acceleration"
                                    hint: win.acDrive ? "Set by the starting reactor: how hard the fast winding pulls away."
                                        : backend.driveKind === "pattern" ? "The pattern generator's acceleration."
                                        : "Set by the accelerating dashpots: the average from rest to full speed."
                                    from: backend.minRate
                                    to: backend.maxRate
                                    stepSize: 0.25 / win.feet
                                    reading: "%1 ft/s²".arg(win.number(value * win.feet, 1))
                                    onMoved: backend.setAcceleration(value)
                                }
                                SliderLine {
                                    id: decelSlider
                                    objectName: "decelSlider"
                                    label: "Deceleration"
                                    hint: win.acDrive ? "Set by the braking resistance on the slow winding, and the slowdown cams moved to suit."
                                        : backend.driveKind === "pattern" ? "The slowdown curve's deceleration; the slowdown distance follows it."
                                        : "Set by where the slowdown contacts sit on the floor bars: the average over the slowdown."
                                    from: backend.minRate
                                    to: backend.maxRate
                                    stepSize: 0.25 / win.feet
                                    reading: "%1 ft/s²".arg(win.number(value * win.feet, 1))
                                    onMoved: backend.setDeceleration(value)
                                }
                                SliderLine {
                                    id: jerkSlider
                                    objectName: "jerkSlider"
                                    label: "Jerk"
                                    enabled: !win.acDrive
                                    hint: win.acDrive ? "The windings are thrown across the line: there is no jerk to adjust."
                                        : backend.driveKind === "pattern" ? "How fast the pattern's acceleration builds up and falls away."
                                        : "Set by the generator field's discharge resistor, which rounds every step. A soft field also holds back the acceleration and deceleration."
                                    from: backend.minJerk
                                    to: backend.maxJerk
                                    stepSize: 0.5 / win.feet
                                    reading: win.acDrive ? "fixed" : "%1 ft/s³".arg(win.number(value * win.feet, 1))
                                    onMoved: backend.setJerk(value)
                                }
                            }
                        }

                        Panel {
                            title: backend.carCount > 1 ? "Load and wear, car %1".arg(win.carLetter(backend.selectedCar)) : "Load and wear"
                            Layout.preferredWidth: 290
                            Layout.preferredHeight: win.topHeight

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 0
                                SliderLine {
                                    id: loadSlider
                                    objectName: "loadSlider"
                                    label: "Freight"
                                    to: backend.capacity * 2.5
                                    stepSize: 50 / win.pounds
                                    reading: "%1 lb".arg(win.number(value * win.pounds))
                                    onMoved: backend.setExtraLoad(value)
                                }
                                SliderLine {
                                    id: wearSlider
                                    objectName: "wearSlider"
                                    label: "Rope wear"
                                    to: 1
                                    stepSize: 0.05
                                    reading: "%1 %".arg(win.number(value * 100))
                                    onMoved: backend.setRopeWear(value)
                                }
                                SliderLine {
                                    id: brakeSlider
                                    objectName: "brakeSlider"
                                    label: "Brake wear"
                                    to: 1
                                    stepSize: 0.05
                                    reading: "%1 %".arg(win.number(value * 100))
                                    onMoved: backend.setBrakeWear(value)
                                }
                                SliderLine {
                                    id: tearSlider
                                    objectName: "tearSlider"
                                    label: "Wear and tear"
                                    to: 1
                                    stepSize: 0.05
                                    reading: "%1 %".arg(win.number(value * 100))
                                    onMoved: backend.setWear(value)
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10
                                    Label {
                                        objectName: "loadReading"
                                        text: "%1 of %2 lb".arg(win.number(backend.load * win.pounds)).arg(win.number(Math.round(backend.capacity * win.pounds / 50) * 50))
                                        font.pixelSize: 12
                                        color: backend.load > backend.capacity ? Appearance.red : Appearance.text
                                    }
                                    Label {
                                        text: backend.passengers.toLocaleString(Qt.locale(), "f", 0) + (backend.passengers === 1 ? " rider" : " riders")
                                        font.pixelSize: 12
                                        color: Appearance.textSecondary
                                    }
                                    Label {
                                        text: "stretch %1 in".arg(win.number(backend.stretch * win.inches, 2))
                                        font.pixelSize: 12
                                        color: Appearance.textSecondary
                                    }
                                }
                            }
                            Connections {
                                target: backend
                                function onControlsChanged() { panelsFollow() }
                                function onConfigChanged() { panelsFollow() }
                                function panelsFollow() {
                                    loadSlider.value = backend.extraLoad
                                    wearSlider.value = backend.ropeWear
                                    brakeSlider.value = backend.brakeWear
                                    tearSlider.value = backend.wear
                                    speedSlider.value = backend.ratedSpeed
                                    accelSlider.value = backend.acceleration
                                    decelSlider.value = backend.deceleration
                                    jerkSlider.value = backend.jerk
                                }
                            }
                            Component.onCompleted: {
                                loadSlider.value = backend.extraLoad
                                wearSlider.value = backend.ropeWear
                                brakeSlider.value = backend.brakeWear
                                tearSlider.value = backend.wear
                                speedSlider.value = backend.ratedSpeed
                                accelSlider.value = backend.acceleration
                                decelSlider.value = backend.deceleration
                                jerkSlider.value = backend.jerk
                            }
                        }

                        Panel {
                            objectName: "machineRoom"
                            title: "Machine room"
                            Layout.preferredWidth: 300
                            Layout.preferredHeight: win.topHeight

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 2
                                FaultLine {
                                    label: "Main fuses"
                                    value: backend.fusesBlown ? "blown" : "good"
                                    fault: backend.fusesBlown
                                    heat: backend.fusesBlown ? 0 : backend.fuseHeat
                                    action: "Replace"
                                    actionName: "replaceFuses"
                                    onTriggered: backend.replaceFuses()
                                }
                                FaultLine {
                                    label: "Overload"
                                    value: backend.overloadTripped ? "tripped" : "closed"
                                    fault: backend.overloadTripped
                                    heat: backend.motorHeat
                                    action: "Reset"
                                    actionName: "resetOverload"
                                    actionEnabled: backend.overloadTripped && backend.motorHeat <= 0.6
                                    onTriggered: backend.resetOverload()
                                }
                                FaultLine {
                                    label: "Governor"
                                    value: backend.governorTripped ? "tripped" : "set"
                                    fault: backend.governorTripped
                                    action: "Reset"
                                    actionName: "resetGovernor"
                                    actionEnabled: backend.governorTripped && Math.abs(backend.speed) < 0.01
                                    onTriggered: backend.resetGovernor()
                                }
                                FaultLine {
                                    label: "Car safeties"
                                    value: backend.safetiesSet ? "set on the rails" : backend.safetySwitchOpen ? "switch open" : "clear"
                                    fault: backend.safetiesSet || backend.safetySwitchOpen
                                    action: "Reset"
                                    actionName: "resetSafetySwitch"
                                    actionEnabled: backend.safetySwitchOpen
                                    hint: backend.safetiesSet ? "Reset the governor and the switch, then run up on inspection to free the safeties." : ""
                                    onTriggered: backend.resetSafetySwitch()
                                }
                                FaultLine {
                                    label: "Final limits"
                                    value: backend.finalLimit ? "open" : "made"
                                    fault: backend.finalLimit
                                    action: ""
                                }
                                // Each breakdown on its own line, with its
                                // remedy (K sees to them all); the list
                                // scrolls if more have gone than it shows.
                                ListView {
                                    objectName: "breakdowns"
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    clip: true
                                    spacing: 2
                                    interactive: contentHeight > height
                                    boundsBehavior: Flickable.StopAtBounds
                                    ScrollIndicator.vertical: ScrollIndicator { active: true }
                                    model: backend.faults.length > 0 ? backend.faults : [{ kind: "" }]
                                    delegate: FaultLine {
                                        required property var modelData
                                        required property int index
                                        width: ListView.view.width
                                        objectName: "breakdown" + index
                                        label: win.faultLabel(modelData)
                                        value: win.faultValue(modelData)
                                        fault: modelData.kind !== ""
                                        action: modelData.kind !== "" ? win.faultAction(modelData) : "Repair"
                                        actionName: "repair" + index
                                        hint: win.faultHint(modelData)
                                        onTriggered: backend.repairFault(modelData.kind, modelData.index !== undefined ? modelData.index : -1)
                                    }
                                }
                            }
                        }

                    }

                    RowLayout {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        spacing: 12

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 12

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                Repeater {
                                    model: backend.carCount
                                    delegate: CarControls {
                                        required property int index
                                        car: backend.cars[index]
                                        Layout.fillWidth: true
                                        Layout.preferredWidth: 700
                                        Layout.alignment: Qt.AlignTop
                                    }
                                }
                            }

                            Panel {
                                title: "Sequence"
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                Layout.minimumHeight: 70

                                ListView {
                                    id: log
                                    objectName: "log"
                                    anchors.fill: parent
                                    clip: true
                                    model: backend.log
                                    spacing: 1
                                    delegate: RowLayout {
                                        id: entry
                                        required property var modelData
                                        readonly property string relay: entry.modelData.name
                                        width: ListView.view.width
                                        spacing: 12
                                        Label {
                                            Layout.preferredWidth: 70
                                            text: "%1 s".arg(win.number(entry.modelData.time, 3))
                                            font.family: "Consolas"
                                            font.pixelSize: 12
                                            color: Appearance.textSecondary
                                        }
                                        Label {
                                            Layout.preferredWidth: 50
                                            text: (backend.carCount > 1 && entry.modelData.car >= 0 ? win.carLetter(entry.modelData.car) + "·" : "") + entry.relay
                                            font.bold: true
                                            font.pixelSize: 12
                                            color: entry.modelData.picked ? Appearance.accent : Appearance.text
                                        }
                                        Label {
                                            Layout.preferredWidth: 90
                                            text: entry.modelData.picked ? "picked up" : "dropped out"
                                            font.pixelSize: 12
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: win.describe(entry.relay, parseInt(entry.relay.replace(/^[AB]/, "")) - 1).split(":")[0]
                                            elide: Text.ElideRight
                                            font.pixelSize: 12
                                            color: Appearance.textSecondary
                                        }
                                    }
                                }
                                Label {
                                    anchors.centerIn: parent
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    visible: log.count === 0
                                    text: "Press a floor number to place a car call, T for some traffic, or P for passengers"
                                    color: Appearance.textSecondary
                                }
                            }
                        }

                        // The duplex's dispatcher panel: its supervisory relays, and a
                        // row for each floor with that floor's hall call relays and,
                        // for each car, the relays that give it those calls.
                        Panel {
                            objectName: "dispatcher"
                            visible: backend.carCount > 1
                            title: "Dispatcher"
                            Layout.preferredWidth: 252
                            Layout.fillHeight: true

                            Column {
                                id: dispatcherColumn
                                // Each floor's row as tall as fits the panel, up to full size.
                                readonly property int slot: Math.max(14, Math.min(30, Math.floor((parent.height - 66) / backend.floors) - 3))
                                spacing: 3
                                Flow {
                                    width: 228
                                    spacing: 3
                                    Repeater {
                                        model: backend.groupRelays
                                        delegate: RelayCard {
                                            required property var modelData
                                            required property int index
                                            visible: modelData.group === "supervisory"
                                            compact: true
                                            name: modelData.name
                                            description: win.describe(modelData.name, modelData.floor)
                                            coil: backend.groupCoil[index] === true
                                            picked: backend.groupPicked[index] === true
                                            forced: backend.groupForced[index] || 0
                                            onForce: how => backend.forceRelay(true, index, how)
                                        }
                                    }
                                }
                                Item { width: 1; height: 4 }
                                Row {
                                    spacing: 3
                                    Repeater {
                                        model: ["", "Hall", "", "A▲", "A▼", "B▲", "B▼"]
                                        delegate: Label {
                                            required property string modelData
                                            required property int index
                                            width: index === 0 ? 20 : dispatcherColumn.slot
                                            horizontalAlignment: Text.AlignHCenter
                                            text: modelData
                                            font.pixelSize: dispatcherColumn.slot < 24 ? 9 : 10
                                            font.bold: true
                                            color: (index === 3 || index === 4) && backend.selectedCar === 0
                                                   || (index === 5 || index === 6) && backend.selectedCar === 1 ? Appearance.accent : Appearance.textSecondary
                                        }
                                    }
                                }
                                Repeater {
                                    // Highest floor first, like the hoistway.
                                    model: backend.floors
                                    delegate: Row {
                                        id: floorRow
                                        required property int index
                                        readonly property int floor: backend.floors - 1 - index
                                        readonly property var relays: [backend.hallUpRelays[floor], backend.hallDownRelays[floor]]
                                            .concat(backend.dispatchRows.map(row => row.relays[floor]))
                                        spacing: 3
                                        Label {
                                            width: 20
                                            height: dispatcherColumn.slot
                                            verticalAlignment: Text.AlignVCenter
                                            text: win.number(floorRow.floor + 1)
                                            font.pixelSize: 11
                                            font.bold: true
                                        }
                                        Repeater {
                                            model: floorRow.relays
                                            delegate: Item {
                                                id: dispatchSlot
                                                required property var modelData
                                                required property int index
                                                readonly property bool present: modelData !== undefined && modelData >= 0
                                                width: dispatcherColumn.slot
                                                height: dispatcherColumn.slot
                                                RelayCard {
                                                    // Drawn small enough for every floor to fit.
                                                    scale: dispatcherColumn.slot / 30
                                                    transformOrigin: Item.TopLeft
                                                    objectName: dispatchSlot.present ? "dispatch_" + backend.groupRelays[dispatchSlot.modelData].name : ""
                                                    visible: dispatchSlot.present
                                                    tiny: true
                                                    name: dispatchSlot.present ? backend.groupRelays[dispatchSlot.modelData].name.replace(/^[AB]/, "") : ""
                                                    description: dispatchSlot.present ? win.describe(backend.groupRelays[dispatchSlot.modelData].name, backend.groupRelays[dispatchSlot.modelData].floor) : ""
                                                    coil: dispatchSlot.present && backend.groupCoil[dispatchSlot.modelData] === true
                                                    picked: dispatchSlot.present && backend.groupPicked[dispatchSlot.modelData] === true
                                                    forced: dispatchSlot.present ? (backend.groupForced[dispatchSlot.modelData] || 0) : 0
                                                    onForce: how => backend.forceRelay(true, dispatchSlot.modelData, how)
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }


    Dialog {
        id: help
        objectName: "help"
        title: "Keyboard Shortcuts"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        standardButtons: Dialog.Close
        onClosed: content.forceActiveFocus()

        GridLayout {
            columns: 4
            rowSpacing: 5
            columnSpacing: 20

            Repeater {
                model: [
                    { keys: "1 – 9, 0", action: "Car call to that floor" },
                    { keys: "Ctrl+1 – 0", action: "Up hall call at that floor" },
                    { keys: "Alt+1 – 0", action: "Down hall call at that floor" },
                    { keys: "T", action: "A few random calls" },
                    { keys: "P", action: "Passengers arrive on their own" },
                    { keys: "O", action: "Door open button" },
                    { keys: "C", action: "Door close button" },
                    { keys: "S", action: "Car stop switch" },
                    { keys: "I", action: "Inspection switch on the car top" },
                    { keys: "↑  ↓", action: "Hold to run on inspection" },
                    { keys: "+  −", action: "More or less freight, 200 lb" },
                    { keys: "W  Shift+W", action: "More or less rope wear" },
                    { keys: "L  Shift+L", action: "More or less brake wear" },
                    { keys: "Y  Shift+Y", action: "More or less wear and tear" },
                    { keys: "B", action: "Random breakdowns on or off" },
                    { keys: "K", action: "Repair every breakdown" },
                    { keys: ".  ,", action: "Rated speed up or down, 25 ft/min" },
                    { keys: "U  Shift+U", action: "More or less acceleration" },
                    { keys: "D  Shift+D", action: "More or less deceleration" },
                    { keys: "J  Shift+J", action: "More or less jerk" },
                    { keys: "F", action: "Replace the main fuses" },
                    { keys: "E", action: "Reset the motor overload relay" },
                    { keys: "R", action: "Reset the governor" },
                    { keys: "X", action: "Reset the car safety switch" },
                    { keys: "H", action: "Take your hands off every relay" },
                    { keys: "PgUp  PgDn", action: "One floor more or less" },
                    { keys: "M", action: "Next machine" },
                    { keys: "G", action: "One car or two" },
                    { keys: "Tab", action: "Select the other car" },
                    { keys: "A", action: "Sound on or off" },
                    { keys: "Space", action: "Pause or run the clock" },
                    { keys: "[  ]", action: "Slow motion, or faster" },
                    { keys: "Ctrl+R", action: "Reset the machine" },
                    { keys: "F1, ?", action: "Show or hide the shortcuts" },
                    { keys: "Alt+F4", action: "Exit" }
                ]
                delegate: RowLayout {
                    required property var modelData
                    Layout.columnSpan: 2
                    spacing: 16
                    Label {
                        Layout.preferredWidth: 86
                        text: modelData.keys
                        color: Appearance.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }

    // A car's selector, the rows lined up with the hoistway's landings.
    component SelectorPanel: Panel {
        id: selectorPanel
        required property var car
        readonly property string kind: backend.selectorKind
        title: {
            const title = kind === "cams" ? "Hoistway cams" : kind === "relay" ? "Stepping selector" : "Floor selector"
            return backend.carCount > 1 ? "%1, car %2".arg(title).arg(win.carLetter(car.index)) : title
        }
        marked: backend.carCount > 1 && car.selected
        objectName: "selectorPanel" + (car.index > 0 ? car.index : "")

        Layout.preferredWidth: 240
        Layout.fillHeight: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 8
            Label {
                Layout.fillWidth: true
                Layout.preferredHeight: win.headerHeight
                maximumLineCount: 3
                elide: Text.ElideRight
                verticalAlignment: Text.AlignVCenter
                wrapMode: Text.Wrap
                font.pixelSize: 11
                color: Appearance.textSecondary
                text: backend.selectorKind === "tape"
                      ? "Tape-driven, to scale. The advancer runs ahead to the next floor the car can still stop at."
                      : backend.selectorKind === "selsyn"
                        ? "Driven by a selsyn. The advance carriage leads by a slowdown distance; a pawl catches it at the stopping floor."
                        : backend.selectorKind === "relay"
                          ? "A stepping switch, notched a floor at a time by vanes all alike; the top and bottom landings reset it."
                          : "Cams on the hoistway wall work a car-top switch; floor relays remember the floor ahead."
            }
            Loader {
                Layout.fillWidth: true
                Layout.fillHeight: true
                sourceComponent: selectorPanel.kind === "tape" ? tapeSelector
                                 : selectorPanel.kind === "selsyn" ? selsynSelector
                                 : selectorPanel.kind === "relay" ? steppingSelector : camSelector
            }
        }

        Component { id: tapeSelector; TapeSelector { car: selectorPanel.car } }
        Component { id: selsynSelector; SelsynSelector { car: selectorPanel.car } }
        Component { id: camSelector; CamSelector { car: selectorPanel.car } }
        Component { id: steppingSelector; SteppingSelector { car: selectorPanel.car } }
    }

    // One car's drive, car station and relay panel. With two cars the window
    // shows a set for each, side by side; the selected car's titles are lit.
    component CarControls: ColumnLayout {
        id: controls
        required property var car
        readonly property bool marked: backend.carCount > 1 && car.selected
        function titled(title) { return backend.carCount > 1 ? "%1, car %2".arg(title).arg(win.carLetter(car.index)) : title }
        function picked(name) { return win.carPicked(car, name) }
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 12


            Panel {
                title: controls.titled(backend.driveKind === "ac" ? "Two-speed AC drive" : "Motor-generator drive")
                marked: controls.marked
                Layout.fillWidth: true
                Layout.minimumWidth: 420
                Layout.preferredHeight: win.stationHeight

                RowLayout {
                    anchors.fill: parent
                    spacing: 10

                    DialMeter {
                        visible: !win.acDrive
                        label: "Generator"
                        value: controls.car.generatorVoltage
                        minimum: -1
                        maximum: 1
                        reading: "%1 V".arg(win.number(Math.round(controls.car.generatorVoltage * 240) || 0))
                    }
                    DialMeter {
                        visible: win.acDrive
                        label: "Winding"
                        value: controls.picked("F") ? 1 : controls.picked("S") ? 0.25 : 0
                        reading: controls.picked("F") ? "fast" : controls.picked("S") ? "slow" : "off"
                    }
                    DialMeter {
                        label: "Car"
                        value: Math.abs(controls.car.speed)
                        maximum: backend.ratedSpeed * 1.35
                        reading: "%1 ft/min".arg(win.number(Math.abs(controls.car.speed) * win.fpm))
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        StatusLine {
                            label: "Brake"
                            value: controls.car.brakeSlipping ? "slipping" : controls.picked("BK") ? "lifted" : "set"
                            lit: controls.picked("BK")
                            warn: controls.car.brakeSlipping
                        }
                        StatusLine {
                            label: "Current"
                            value: "%1 %".arg(win.number(controls.car.motorCurrent * 100))
                            lit: controls.car.motorCurrent > 0.05
                            warn: controls.car.motorCurrent > 2
                        }
                        StatusLine {
                            visible: !win.acDrive
                            label: "MG set"
                            value: "%1 rpm".arg(win.number(controls.car.mgSpeed * 1150))
                            lit: controls.car.mgSpeed > 0.92
                        }
                        StatusLine {
                            label: "Doors"
                            value: controls.car.door <= 0 ? "closed" : controls.car.door >= 1 ? "open"
                                   : controls.picked("DO") ? "opening" : "closing"
                            lit: controls.car.door > 0
                        }
                        StatusLine {
                            objectName: "leveling"
                            label: "Sill"
                            readonly property real error: controls.car.sillError * 1000
                            // Only means something near a landing.
                            value: Math.abs(error) > 300 || Math.abs(controls.car.speed) > 0.05 ? "–"
                                   : "%1 in".arg((error >= 0 ? "+" : "") + win.number(error * win.inches / 1000, 2))
                            lit: Math.abs(error) < 7
                        }
                        StatusLine {
                            label: "Clock"
                            value: backend.paused ? "paused"
                                   : "%1 × speed".arg(win.number(backend.timeScale, backend.timeScale < 1 ? 2 : 0))
                            lit: !backend.paused
                        }
                    }
                }
            }

            Panel {
                title: controls.titled("Car station")
                marked: controls.marked
                Layout.preferredWidth: 250
                Layout.minimumWidth: 250
                Layout.preferredHeight: win.stationHeight

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6

                    GridLayout {
                        Layout.alignment: Qt.AlignHCenter
                        columns: win.stationColumns
                        rowSpacing: backend.floors > 12 ? 4 : 5
                        columnSpacing: backend.floors > 10 ? 4 : 5
                        Repeater {
                            // Highest floor first, the way a car station reads.
                            model: backend.floors
                            delegate: CarButton {
                                required property int index
                                implicitWidth: win.stationButtonWidth
                                implicitHeight: win.stationButtonHeight
                                readonly property int floor: backend.floors - 1 - index
                                objectName: "carButton" + floor
                                text: win.number(floor + 1)
                                lit: controls.car.relayPicked[controls.car.carCallRelays[floor]] === true
                                onClicked: controls.car.carCall(floor)
                            }
                        }
                    }
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 5
                        CarButton { text: "◀▶"; onClicked: controls.car.doorOpen() }
                        CarButton { text: "▶◀"; onClicked: controls.car.doorClose() }
                        CarButton {
                            objectName: "stopSwitch"
                            text: "Stop"
                            implicitWidth: 64
                            lit: !controls.car.stopSwitch
                            litColor: Appearance.red
                            onClicked: controls.car.toggleStopSwitch()
                        }
                    }
                    // The car-top inspection station: its switch, and
                    // the UP and DOWN buttons, live only while held.
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        spacing: 5
                        Toggle {
                            objectName: "inspection"
                            text: "Inspection"
                            on: controls.car.inspection
                            implicitHeight: 28
                            onClicked: controls.car.toggleInspection()
                        }
                        HoldButton {
                            objectName: "inspectUp"
                            text: "▲"
                            enabled: controls.car.inspection
                            held: controls.car.inspectionRun > 0
                            onPressChanged: controls.car.inspectionRunning(pressedNow ? 1 : 0)
                        }
                        HoldButton {
                            objectName: "inspectDown"
                            text: "▼"
                            enabled: controls.car.inspection
                            held: controls.car.inspectionRun < 0
                            onPressChanged: controls.car.inspectionRunning(pressedNow ? -1 : 0)
                        }
                    }
                }
            }
        }

        Panel {
            title: controls.titled("Relay panel")
            marked: controls.marked
            Layout.fillWidth: true
            Layout.preferredHeight: relayFlow.implicitHeight + 44

            RowLayout {
                x: parent.width - width
                y: -26
                spacing: 8
                Label {
                    text: "Click a relay to hold it in by hand, right-click to wedge it out"
                    font.pixelSize: 11
                    color: Appearance.textSecondary
                }
                Toggle {
                    visible: win.anyForced
                    text: "Hands off"
                    implicitHeight: 22
                    on: true
                    onClicked: backend.releaseRelays()
                }
            }

            // Each group of relays is a box of its own, and the boxes
            // sit side by side as far as the panel is wide.
            Flow {
                id: relayFlow
                anchors.left: parent.left
                anchors.right: parent.right
                spacing: 14

                Repeater {
                    model: win.groups
                    delegate: Column {
                        id: group
                        required property var modelData
                        // A group with no relays on this machine gets no empty heading.
                        visible: controls.car.relays.some(relay => relay.group === modelData.key)
                        spacing: 4
                        Label {
                            text: group.modelData.title
                            font.pixelSize: 11
                            color: Appearance.textSecondary
                        }
                        Flow {
                            width: Math.min(implicitWidthHint, relayFlow.width)
                            readonly property real implicitWidthHint: {
                                let n = 0
                                for (const relay of controls.car.relays)
                                    if (relay.group === group.modelData.key) ++n
                                return n * (win.manyRelays ? 33 : 55)
                            }
                            spacing: win.manyRelays ? 3 : 5
                            Repeater {
                                model: controls.car.relays
                                delegate: RelayCard {
                                    required property var modelData
                                    required property int index
                                    visible: modelData.group === group.modelData.key
                                    tiny: win.manyRelays
                                    objectName: "relay_" + modelData.name
                                    name: modelData.name
                                    description: win.describe(modelData.name, modelData.floor)
                                    coil: controls.car.relayCoil[index] === true
                                    picked: controls.car.relayPicked[index] === true
                                    forced: controls.car.relayForced[index] || 0
                                    burnt: controls.car.relayBurnt[index] === true
                                    onForce: how => controls.car.forceRelay(index, how)
                                }
                            }
                        }
                    }
                }

                // The call relays, a row each for car, up and down
                // calls, with the floors in columns.
                Column {
                    spacing: 4
                    Label {
                        text: "Call registration"
                        font.pixelSize: 11
                        color: Appearance.textSecondary
                    }
                    Repeater {
                        // With two cars the hall call relays are the
                        // dispatcher's, and sit on its panel.
                        model: backend.carCount > 1
                               ? [{ relays: controls.car.carCallRelays, hall: false }]
                               : [{ relays: controls.car.carCallRelays, hall: false },
                                  { relays: backend.hallUpRelays, hall: true },
                                  { relays: backend.hallDownRelays, hall: true }]
                        delegate: Flow {
                            id: callRow
                            required property var modelData
                            // Wraps in a narrow panel; the rows line up when they don't.
                            width: Math.min(relayFlow.width, modelData.relays.length * (win.manyRelays ? 33 : 41) - 3)
                            spacing: 3
                            Repeater {
                                model: callRow.modelData.relays
                                delegate: Item {
                                    id: slot
                                    required property var modelData
                                    readonly property bool hall: callRow.modelData.hall
                                    readonly property var info: modelData >= 0 ? (hall ? backend.groupRelays : controls.car.relays)[modelData] : null
                                    implicitWidth: win.manyRelays ? 30 : 38
                                    implicitHeight: win.manyRelays ? 30 : 40
                                    RelayCard {
                                        visible: slot.info !== null
                                        compact: !win.manyRelays
                                        tiny: win.manyRelays
                                        name: slot.info ? slot.info.name : ""
                                        description: slot.info ? win.describe(slot.info.name, slot.info.floor) : ""
                                        coil: slot.info !== null && (slot.hall ? backend.groupCoil : controls.car.relayCoil)[slot.modelData] === true
                                        picked: slot.info !== null && (slot.hall ? backend.groupPicked : controls.car.relayPicked)[slot.modelData] === true
                                        forced: slot.info !== null ? ((slot.hall ? backend.groupForced : controls.car.relayForced)[slot.modelData] || 0) : 0
                                        onForce: how => slot.hall ? backend.forceRelay(true, slot.modelData, how) : controls.car.forceRelay(slot.modelData, how)
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    component Panel: Rectangle {
        id: panel
        property string title
        // The selected car's panels, when there are two.
        property bool marked
        default property alias content: inner.data
        color: Appearance.card
        radius: Appearance.cornerRadius
        border.color: Appearance.stroke

        Label {
            x: 12
            y: 8
            text: panel.title
            font.pixelSize: 13
            font.bold: true
            color: panel.marked ? Appearance.accent : Appearance.text
        }
        Item {
            id: inner
            anchors.fill: parent
            anchors.topMargin: 32
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            anchors.bottomMargin: 10
        }
    }

    component StatusLine: RowLayout {
        id: line
        property string label
        property string value
        property bool lit
        property bool warn
        spacing: 8
        Rectangle {
            Layout.preferredWidth: 8
            Layout.preferredHeight: 8
            radius: 4
            color: line.warn ? Appearance.red : line.lit ? Appearance.green : Appearance.stroke
        }
        Label {
            Layout.preferredWidth: 72
            text: line.label
            font.pixelSize: 12
            color: Appearance.textSecondary
        }
        Label {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignLeft
            text: line.value
            font.pixelSize: 12
            elide: Text.ElideRight
            color: line.warn ? Appearance.red : Appearance.text
        }
    }

    // A protective device in the machine room: its state, how hot it is
    // running where that matters, and the hand reset it needs.
    component FaultLine: RowLayout {
        id: faultLine
        property string label
        property string value
        property bool fault
        property real heat: -1
        property string action
        property string actionName
        property bool actionEnabled: faultLine.fault
        property string hint
        signal triggered()
        Layout.fillWidth: true
        spacing: 6
        Rectangle {
            Layout.preferredWidth: 8
            Layout.preferredHeight: 8
            radius: 4
            color: faultLine.fault ? Appearance.red : Appearance.green
        }
        Label {
            Layout.preferredWidth: 92
            text: faultLine.label
            font.pixelSize: 12
            color: Appearance.textSecondary
            elide: Text.ElideRight
        }
        Item {
            Layout.fillWidth: true
            implicitHeight: 22
            HoverHandler { id: faultHover }
            ToolTip.visible: faultHover.hovered && faultLine.hint !== ""
            ToolTip.text: faultLine.hint
            Label {
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width
                text: faultLine.value
                font.pixelSize: 12
                elide: Text.ElideRight
                color: faultLine.fault ? Appearance.red : Appearance.text
            }
            // Heat, as a thin bar under the reading.
            Rectangle {
                visible: faultLine.heat > 0.005
                anchors.bottom: parent.bottom
                width: parent.width * Math.min(1, faultLine.heat)
                height: 3
                radius: 1
                color: faultLine.heat > 0.6 ? Appearance.red : Appearance.orange
            }
        }
        Rectangle {
            visible: faultLine.action !== ""
            objectName: faultLine.actionName
            Layout.preferredWidth: Math.max(58, actionLabel.implicitWidth + 16)
            Layout.preferredHeight: 20
            radius: Math.min(10, Appearance.cornerRadius)
            color: "transparent"
            border.color: faultLine.actionEnabled ? Appearance.accent : Appearance.stroke
            Label {
                id: actionLabel
                anchors.centerIn: parent
                text: faultLine.action
                font.pixelSize: 11
                color: faultLine.actionEnabled ? Appearance.accent : Appearance.textSecondary
            }
            MouseArea {
                anchors.fill: parent
                enabled: faultLine.actionEnabled
                cursorShape: Qt.PointingHandCursor
                onClicked: faultLine.triggered()
            }
        }
    }

    // A number with a button either side to step it, for the floor count.
    component Stepper: RowLayout {
        id: stepper
        property string label
        property string hint
        property int value
        property int from
        property int to
        signal changed(int wanted)
        spacing: 2
        Label {
            visible: stepper.label !== ""
            text: stepper.label
            font.pixelSize: 12
            color: Appearance.textSecondary
            rightPadding: 4
        }
        CarButton {
            objectName: "fewerFloors"
            text: "−"
            implicitWidth: 24
            opacity: stepper.value > stepper.from ? 1 : 0.4
            onClicked: stepper.changed(stepper.value - 1)
        }
        Label {
            Layout.preferredWidth: 22
            horizontalAlignment: Text.AlignHCenter
            text: win.number(stepper.value)
            font.pixelSize: 14
            font.bold: true
            HoverHandler { id: stepperHover }
            ToolTip.visible: stepperHover.hovered
            ToolTip.text: stepper.hint
        }
        CarButton {
            objectName: "moreFloors"
            text: "+"
            implicitWidth: 24
            opacity: stepper.value < stepper.to ? 1 : 0.4
            onClicked: stepper.changed(stepper.value + 1)
        }
    }

    component CarButton: Rectangle {
        id: button
        property string text
        property bool lit
        property color litColor: Appearance.yellow
        signal clicked()
        implicitWidth: 40
        implicitHeight: 28
        radius: Math.min(6, Appearance.cornerRadius)
        color: lit ? litColor : "transparent"
        border.color: lit ? litColor : Appearance.textSecondary
        Label {
            anchors.centerIn: parent
            text: button.text
            font.pixelSize: 13
            font.bold: true
            color: button.lit ? Appearance.window : Appearance.text
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }

    // A button that does its work only while it is held down.
    component HoldButton: Rectangle {
        id: hold
        property string text
        property bool held
        readonly property bool pressedNow: area.pressed
        signal pressChanged()
        implicitWidth: 40
        implicitHeight: 28
        radius: Math.min(6, Appearance.cornerRadius)
        opacity: enabled ? 1 : 0.4
        color: held ? Appearance.accent : "transparent"
        border.color: held ? Appearance.accent : Appearance.textSecondary
        Label {
            anchors.centerIn: parent
            text: hold.text
            font.pixelSize: 13
            font.bold: true
            color: hold.held ? Appearance.onAccent : Appearance.text
        }
        MouseArea {
            id: area
            anchors.fill: parent
            enabled: hold.enabled
            preventStealing: true
            cursorShape: Qt.PointingHandCursor
            onPressedChanged: hold.pressChanged()
        }
    }

    // A pill that is on or off, for the machine's options.
    component Toggle: Rectangle {
        id: toggle
        property string text
        property bool on
        signal clicked()
        implicitWidth: caption.implicitWidth + 24
        implicitHeight: 30
        radius: Math.min(15, Appearance.cornerRadius)
        color: on ? Appearance.accent : "transparent"
        border.color: on ? Appearance.accent : Appearance.textSecondary
        Label {
            id: caption
            anchors.centerIn: parent
            text: toggle.text
            font.pixelSize: 12
            color: toggle.on ? Appearance.onAccent : Appearance.text
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: toggle.clicked()
        }
    }

    component SliderLine: RowLayout {
        id: sliderLine
        property string label
        property string reading
        property alias value: slider.value
        property alias from: slider.from
        property alias to: slider.to
        property alias stepSize: slider.stepSize
        property string hint
        signal moved()
        Layout.fillWidth: true
        spacing: 6
        Label {
            Layout.preferredWidth: 80
            text: sliderLine.label
            font.pixelSize: 12
            color: Appearance.textSecondary
        }
        Slider {
            id: slider
            Layout.fillWidth: true
            implicitHeight: 30
            focusPolicy: Qt.NoFocus
            from: 0
            onMoved: sliderLine.moved()
            hoverEnabled: true
            ToolTip.visible: hovered && sliderLine.hint !== ""
            ToolTip.delay: 400
            ToolTip.text: sliderLine.hint
        }
        Label {
            Layout.preferredWidth: 72
            text: sliderLine.reading
            font.pixelSize: 12
            horizontalAlignment: Text.AlignRight
        }
    }
}
