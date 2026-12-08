import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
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
    color: theme.background

    Material.theme: theme.light ? Material.Light : Material.Dark
    Material.accent: theme.accent
    Material.background: theme.background
    Material.foreground: theme.foreground

    readonly property bool rightToLeft: Qt.application.layoutDirection === Qt.RightToLeft
    readonly property int headerHeight: 50
    readonly property var groups: [
        { key: "safety", title: qsTr("Safety and power") },
        { key: "drive", title: qsTr("Direction and drive") },
        { key: "selector", title: qsTr("Selector and stopping") },
        { key: "doors", title: qsTr("Doors") }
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
        case "lock": return qsTr("Door lock")
        case "coil": return qsTr("%1 coil").arg(fault.relay)
        case "brake": return qsTr("Brake")
        case "stepper": return qsTr("Stepper")
        }
        return qsTr("Breakdown")
    }
    function faultValue(fault) {
        switch (fault.kind) {
        case "lock": return qsTr("not making")
        case "coil": return qsTr("burnt out")
        case "brake": return qsTr("dragging")
        case "stepper": return fault.landings > 0 ? qsTr("%Ln landings high", "", fault.landings)
                                                  : qsTr("%Ln landings low", "", -fault.landings)
        }
        return qsTr("none")
    }
    function faultHint(fault) {
        switch (fault.kind) {
        case "lock": return qsTr("A door lock contact isn't making: the car won't start, and the doors reopen now and then to wipe it.")
        case "coil": return qsTr("The %1 coil has burnt out: energised, its armature stays out.").arg(fault.relay)
        case "brake": return qsTr("The brake isn't lifting clear: it drags, and the motor heats.")
        case "stepper": return qsTr("The stepper is out of step with the car, and the controller can't tell: the reset switch at the top or bottom landing puts it right, or the mechanic by hand.")
        }
        return ""
    }
    function faultAction(fault) {
        switch (fault.kind) {
        case "coil": return qsTr("Replace")
        case "stepper": return qsTr("Reset")
        }
        return qsTr("Repair")
    }

    function machineName(id) {
        switch (id) {
        case "otis": return qsTr("Otis, 1950s")
        case "westinghouse": return qsTr("Westinghouse, 1960s")
        case "ac": return qsTr("Two-speed AC")
        case "relay": return qsTr("Stepped selector, 1960s")
        }
        return id
    }
    function machineDescription(id) {
        switch (id) {
        case "otis": return qsTr("Tape-driven selector with a motor-driven advancer; Ward-Leonard drive with three accelerating contactors, notched back down by the selector; inductor leveling and releveling.")
        case "westinghouse": return qsTr("Selsyn-driven selector whose advance carriage is caught by a stop pawl, the closing gap shaping a smooth slowdown; regulated generator drive.")
        case "ac": return qsTr("No MG set: a two-speed AC motor, slowed and stopped by hoistway cams, with floor relays notched on by the cams. No releveling.")
        case "relay": return qsTr("A stepping switch on the controller for a selector, notched a floor at a time by vanes in the hoistway that are all alike, and reset at the top and bottom landings; relays for the rest, with floor, stop and lantern relays at every landing; Ward-Leonard drive with five accelerating contactors and a wye-delta MG starter.")
        }
        return ""
    }

    function describe(name, floor) {
        const floorName = number(floor + 1)
        if (/^[AB][0-9]+[UD]$/.test(name))
            return (name.endsWith("U") ? qsTr("Assignment relay: the dispatcher has given the up hall call at floor %1 to car %2")
                                       : qsTr("Assignment relay: the dispatcher has given the down hall call at floor %1 to car %2"))
                   .arg(floorName).arg(name[0])
        if (/^[0-9]+C$/.test(name))
            return qsTr("Car call relay for floor %1, latched by its button and released when the car answers it").arg(floorName)
        if (/^[0-9]+U$/.test(name))
            return qsTr("Up hall call relay for floor %1").arg(floorName)
        if (/^[0-9]+D$/.test(name))
            return qsTr("Down hall call relay for floor %1").arg(floorName)
        if (/^[0-9]+FL$/.test(name))
            return backend.selectorKind === "relay"
                   ? qsTr("Floor relay for floor %1: picked up through the stepping switch's floor deck while the stepper stands at floor %1; lights the position indicator").arg(floorName)
                   : qsTr("Floor relay for floor %1: notched on by the hoistway cams, it marks the floor the car is bound for").arg(floorName)
        if (/^[0-9]+US$/.test(name))
            return qsTr("Up stop relay for floor %1: a car call there, or an up hall call this car may answer; with the stepper notched to floor %1 going up, it picks up the stopping relay").arg(floorName)
        if (/^[0-9]+DS$/.test(name))
            return qsTr("Down stop relay for floor %1: a car call there, or a down hall call this car may answer; with the stepper notched to floor %1 going down, it picks up the stopping relay").arg(floorName)
        if (/^[0-9]+UL$/.test(name))
            return qsTr("Up lantern relay for floor %1: lights the up hall lantern there, and strikes its gong once, as the car stops to leave going up").arg(floorName)
        if (/^[0-9]+DL$/.test(name))
            return qsTr("Down lantern relay for floor %1: lights the down hall lantern there, and strikes its gong twice, as the car stops to leave going down").arg(floorName)
        switch (name) {
        case "PH": return qsTr("Phase relay: proves all three phases of the line are there, the right way round; the safety string runs through it")
        case "MGY": return qsTr("Wye starting contactor: starts the MG set's motor in wye, on reduced current")
        case "MGD": return qsTr("Delta running contactor: after a timed transfer, runs the MG set's motor in delta; the wye contactor drops out")
        case "RUN": return qsTr("Run relay: a direction switch is in; feeds the high-speed relay")
        case "BKX": return qsTr("Brake holding relay: once the brake has lifted on full voltage, cuts its coil to a holding voltage")
        case "HS": return qsTr("High-speed relay: in from the start of a run until the slowdown; the last accelerating contactor runs through it")
        case "4A": return qsTr("Fourth accelerating contactor: shorts the next step of field resistance; dropped by the first slowdown step relay")
        case "5A": return qsTr("Fifth accelerating contactor: full field, rated speed; drops with the high-speed relay at the slowdown")
        case "UV": return qsTr("Up notching relay: the car-top notching switch is on an up notching vane, about a slowdown distance below a landing; it notches the stepper up a landing. The vanes are all alike: only the stepper counts the landings")
        case "DV": return qsTr("Down notching relay: the car-top notching switch is on a down notching vane, about a slowdown distance above a landing; it notches the stepper down a landing. The vanes are all alike: only the stepper counts the landings")
        case "SNU": return qsTr("Up notching magnet: pulls the stepping switch's ratchet round one landing up; at the top landing the reset switch has it interrupt itself and pull again until the stepper is there too")
        case "SND": return qsTr("Down notching magnet: pulls the stepping switch's ratchet round one landing down; at the bottom landing the reset switch has it interrupt itself and pull again until the stepper is there too")
        case "UTR": return qsTr("Up terminal reset relay: the car is at the top landing; drives the stepper up to the top landing wherever it stands, and holds the car there until it is")
        case "DTR": return qsTr("Down terminal reset relay: the car is at the bottom landing; drives the stepper down to the bottom landing wherever it stands, and holds the car there until it is")
        case "HR": return qsTr("Homing relay: the car can't trust its stepper (moved on inspection, or left between landings); takes it down to the bottom landing, answering nothing, to have the stepper reset")
        case "SV4": return qsTr("First slowdown step relay: sealed in at its vane, most of a slowdown distance out; drops the fourth accelerating contactor")
        case "SV3": return qsTr("Second slowdown step relay: sealed in at three quarters of a slowdown distance out; drops the third accelerating contactor")
        case "SV2": return qsTr("Third slowdown step relay: sealed in nearer the floor; drops the second accelerating contactor")
        case "SV1": return qsTr("Last slowdown step relay: sealed in at half a slowdown distance out; drops the first accelerating contactor, down to leveling")
        case "CA": return qsTr("Calls above relay: a call waits above the car, through the chain of floor relay contacts; sets the up preference")
        case "CB": return qsTr("Calls below relay: a call waits below the car; sets the down preference")
        case "UTS": return qsTr("Up terminal slowdown switch: opens near the top of the hoistway, and slows the car for the top landing if the stepper hasn't, whatever the stepper says")
        case "DTS": return qsTr("Down terminal slowdown switch: opens near the bottom of the hoistway, and slows the car for the bottom landing if the stepper hasn't, whatever the stepper says")
        case "DZ": return qsTr("Door zone relay: the car is within a landing's leveling vane, where the doors may open")
        case "DOL": return qsTr("Door open limit relay: the doors are fully open; starts the dwell timer")
        case "PE": return qsTr("Light ray relay: someone is crossing the doorway; holds the dwell timer off, and a moment after they are through")
        case "SAF": return qsTr("Safety relay: the car stop switch, motor overload relay, governor switch, car safety switch and final limits in series")
        case "OL": return qsTr("Motor overload relay: a thermal element that trips on a long overloaded run and stays open until it has cooled and is reset by hand")
        case "GOV": return qsTr("Governor switch relay: the overspeed governor's switch, which opens a little below its tripping speed and stays open until reset by hand")
        case "INS": return qsTr("Inspection relay: the car-top switch is on inspection; automatic operation is cut out and the car moves only while a button is held")
        case "GS": return qsTr("Gate switch relay: the car door is fully closed")
        case "DL": return qsTr("Door lock relay: the hoistway door interlocks are proved locked")
        case "MG": return qsTr("Motor-generator starter: starts the MG set on demand and keeps it running on an idle timer")
        case "GR": return qsTr("Generator ready relay: the MG set is up to speed")
        case "UP": return qsTr("Up preference: there are calls above, or the lantern shows up, so the car will travel up")
        case "DP": return qsTr("Down preference: there are calls below, or the lantern shows down, so the car will travel down")
        case "U": return qsTr("Up direction switch: sets the drive for up travel and holds itself in until the stop")
        case "D": return qsTr("Down direction switch: sets the drive for down travel and holds itself in until the stop")
        case "BK": return qsTr("Brake contactor: lifts the brake while a direction switch is in")
        case "1A": return qsTr("First accelerating contactor: shorts a step of generator field resistance, timed by its dashpot; the last to drop on the slowdown")
        case "2A": return qsTr("Second accelerating contactor: shorts the next step of field resistance; dropped by a selector contact during the slowdown")
        case "3A": return qsTr("Third accelerating contactor: full field, rated speed; the first to drop at the slowdown point")
        case "F": return qsTr("Fast-winding contactor: runs the motor on its high-speed winding")
        case "S": return qsTr("Slow-winding contactor: the slow winding brakes the car to a quarter speed for the stop, and runs it on inspection")
        case "AM": return backend.selectorKind === "selsyn"
                   ? qsTr("Advance motor relay: runs the advance carriage out to its lead ahead of the synchronous carriage")
                   : qsTr("Advancer motor relay: drives the selector's advancer carriage to the next floor bar, once the doors are closed and locked and the car is ready to run")
        case "ST": return backend.selectorKind === "relay"
                   ? qsTr("Stopping relay: the stepper has notched to a floor whose stop relay is in, or with nothing beyond it, while the notching switch is still on its vane; the car will stop there")
                   : qsTr("Stopping relay: the advancer's brushes found a reason to stop at their floor; the lantern there lights")
        case "SD": return backend.selectorKind === "cams"
                   ? qsTr("Slowdown relay: the car-top switch met the slowdown cam of a floor with a call; transfers to the slow winding")
                   : backend.selectorKind === "relay"
                     ? qsTr("Slowdown relay: with the stopping relay in, the car reached the floor's slowdown point, or a terminal slowdown switch opened; drops the high-speed relay and arms the slowdown steps")
                     : qsTr("Slowdown relay: the crosshead's cam reached the floor bar's slowdown contact; starts notching the accelerating contactors out")
        case "UPL": return qsTr("Up pawl relay: projects the stop pawl to catch the next floor-stop unit going up")
        case "DPL": return qsTr("Down pawl relay: projects the stop pawl to catch the next floor-stop unit going down")
        case "LU": return qsTr("Up leveling inductor relay: the car is below the landing, inside the leveling zone")
        case "LD": return qsTr("Down leveling inductor relay: the car is above the landing, inside the leveling zone")
        case "RL": return qsTr("Releveling relay: the ropes have let the car off the sill; after a moment to settle, it levels the car back, doors open or not")
        case "DO": return qsTr("Door open relay: runs the door operator open")
        case "DT": return qsTr("Door dwell timer: holds the doors open, longer for a hall call, and while people cross the sill")
        case "DC": return qsTr("Door close relay: runs the door operator closed")
        case "ISA": return qsTr("Car A in service: on automatic operation with its safety string made up; the dispatcher may give it calls")
        case "ISB": return qsTr("Car B in service: on automatic operation with its safety string made up; the dispatcher may give it calls")
        case "PA": return qsTr("Car A parked at the lobby: it leaves hall calls to the free car")
        case "PB": return qsTr("Car B parked at the lobby: it leaves hall calls to the free car")
        case "HT": return qsTr("Hall call timer: when calls have waited 20 seconds with a car parked, the dispatcher brings the parked car in too")
        }
        return ""
    }

    // Single keys are free for shortcuts: nothing in the window takes typing.
    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; onActivated: backend.togglePause() }
    Shortcut { sequence: "O"; onActivated: backend.doorOpen() }
    Shortcut { sequence: "C"; onActivated: backend.doorClose() }
    Shortcut { sequence: "S"; onActivated: backend.toggleStopSwitch() }
    Shortcut { sequence: "I"; onActivated: backend.toggleInspection() }
    Shortcut { sequence: "T"; onActivated: backend.traffic() }
    Shortcut { sequence: "P"; onActivated: backend.togglePassengers() }
    Shortcut { sequence: "A"; onActivated: backend.setSoundOn(!backend.soundOn) }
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
    Shortcut { sequence: "H"; onActivated: backend.releaseRelays() }
    Shortcut { sequence: "["; onActivated: backend.slower() }
    Shortcut { sequence: "]"; onActivated: backend.faster() }
    Shortcut { sequence: "Ctrl+R"; onActivated: backend.reset() }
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
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true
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
                    title: qsTr("Hoistway")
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
                        hint: qsTr("Floors in the building; this machine was built for %1").arg(win.number(backend.builtFloors))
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
                                        color: indicator.direction < 0 ? theme.colors.red : theme.colors.selection
                                    }
                                    Label {
                                        objectName: "indicator" + indicator.index
                                        text: win.number((backend.carIndicators[indicator.index] || 0) + 1)
                                        font.pixelSize: 26
                                        font.bold: true
                                        color: theme.colors.orange
                                    }
                                    Label {
                                        text: "▲"
                                        font.pixelSize: 14
                                        color: indicator.direction > 0 ? theme.colors.green : theme.colors.selection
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
                            title: qsTr("Machine")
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
                                        Material.roundedScale: theme.radius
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
                                        text: backend.carCount > 1 ? qsTr("Two cars") : qsTr("One car")
                                        on: backend.carCount > 1
                                        onClicked: backend.setCarCount(backend.carCount === 1 ? 2 : 1)
                                    }
                                    Toggle {
                                        objectName: "passengers"
                                        text: qsTr("Passengers")
                                        on: backend.passengersOn
                                        onClicked: backend.togglePassengers()
                                    }
                                    Toggle {
                                        objectName: "breakdowns"
                                        text: qsTr("Breakdowns")
                                        on: backend.breakdowns
                                        onClicked: backend.toggleBreakdowns()
                                    }
                                    Toggle {
                                        objectName: "sound"
                                        text: backend.soundWorks ? qsTr("Sound") : qsTr("No sound device")
                                        on: backend.soundOn && backend.soundWorks
                                        onClicked: backend.setSoundOn(!backend.soundOn)
                                    }
                                }
                                SliderLine {
                                    id: speedSlider
                                    objectName: "speedSlider"
                                    label: qsTr("Rated speed")
                                    from: backend.minSpeed
                                    to: backend.maxSpeed
                                    stepSize: 25 / win.fpm
                                    reading: qsTr("%1 ft/min").arg(win.number(value * win.fpm))
                                    onMoved: backend.setRatedSpeed(value)
                                }
                                SliderLine {
                                    id: accelSlider
                                    objectName: "accelSlider"
                                    label: qsTr("Acceleration")
                                    hint: win.acDrive ? qsTr("Set by the starting reactor: how hard the fast winding pulls away.")
                                        : backend.driveKind === "pattern" ? qsTr("The pattern generator's acceleration.")
                                        : qsTr("Set by the accelerating dashpots: the average from rest to full speed.")
                                    from: backend.minRate
                                    to: backend.maxRate
                                    stepSize: 0.25 / win.feet
                                    reading: qsTr("%1 ft/s²").arg(win.number(value * win.feet, 1))
                                    onMoved: backend.setAcceleration(value)
                                }
                                SliderLine {
                                    id: decelSlider
                                    objectName: "decelSlider"
                                    label: qsTr("Deceleration")
                                    hint: win.acDrive ? qsTr("Set by the braking resistance on the slow winding, and the slowdown cams moved to suit.")
                                        : backend.driveKind === "pattern" ? qsTr("The slowdown curve's deceleration; the slowdown distance follows it.")
                                        : qsTr("Set by where the slowdown contacts sit on the floor bars: the average over the slowdown.")
                                    from: backend.minRate
                                    to: backend.maxRate
                                    stepSize: 0.25 / win.feet
                                    reading: qsTr("%1 ft/s²").arg(win.number(value * win.feet, 1))
                                    onMoved: backend.setDeceleration(value)
                                }
                                SliderLine {
                                    id: jerkSlider
                                    objectName: "jerkSlider"
                                    label: qsTr("Jerk")
                                    enabled: !win.acDrive
                                    hint: win.acDrive ? qsTr("The windings are thrown across the line: there is no jerk to adjust.")
                                        : backend.driveKind === "pattern" ? qsTr("How fast the pattern's acceleration builds up and falls away.")
                                        : qsTr("Set by the generator field's discharge resistor, which rounds every step. A soft field also holds back the acceleration and deceleration.")
                                    from: backend.minJerk
                                    to: backend.maxJerk
                                    stepSize: 0.5 / win.feet
                                    reading: win.acDrive ? qsTr("fixed") : qsTr("%1 ft/s³").arg(win.number(value * win.feet, 1))
                                    onMoved: backend.setJerk(value)
                                }
                            }
                        }

                        Panel {
                            title: backend.carCount > 1 ? qsTr("Load and wear, car %1").arg(win.carLetter(backend.selectedCar)) : qsTr("Load and wear")
                            Layout.preferredWidth: 290
                            Layout.preferredHeight: win.topHeight

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 0
                                SliderLine {
                                    id: loadSlider
                                    objectName: "loadSlider"
                                    label: qsTr("Freight")
                                    to: backend.capacity * 2.5
                                    stepSize: 50 / win.pounds
                                    reading: qsTr("%1 lb").arg(win.number(value * win.pounds))
                                    onMoved: backend.setExtraLoad(value)
                                }
                                SliderLine {
                                    id: wearSlider
                                    objectName: "wearSlider"
                                    label: qsTr("Rope wear")
                                    to: 1
                                    stepSize: 0.05
                                    reading: qsTr("%1 %").arg(win.number(value * 100))
                                    onMoved: backend.setRopeWear(value)
                                }
                                SliderLine {
                                    id: brakeSlider
                                    objectName: "brakeSlider"
                                    label: qsTr("Brake wear")
                                    to: 1
                                    stepSize: 0.05
                                    reading: qsTr("%1 %").arg(win.number(value * 100))
                                    onMoved: backend.setBrakeWear(value)
                                }
                                SliderLine {
                                    id: tearSlider
                                    objectName: "tearSlider"
                                    label: qsTr("Wear and tear")
                                    to: 1
                                    stepSize: 0.05
                                    reading: qsTr("%1 %").arg(win.number(value * 100))
                                    onMoved: backend.setWear(value)
                                }
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 10
                                    Label {
                                        objectName: "loadReading"
                                        text: qsTr("%1 of %2 lb").arg(win.number(backend.load * win.pounds)).arg(win.number(Math.round(backend.capacity * win.pounds / 50) * 50))
                                        font.pixelSize: 12
                                        color: backend.load > backend.capacity ? theme.colors.red : theme.foreground
                                    }
                                    Label {
                                        text: qsTr("%Ln riders", "", backend.passengers)
                                        font.pixelSize: 12
                                        color: theme.colors.muted
                                    }
                                    Label {
                                        text: qsTr("stretch %1 in").arg(win.number(backend.stretch * win.inches, 2))
                                        font.pixelSize: 12
                                        color: theme.colors.muted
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
                            title: qsTr("Machine room")
                            Layout.preferredWidth: 300
                            Layout.preferredHeight: win.topHeight

                            ColumnLayout {
                                anchors.fill: parent
                                spacing: 2
                                FaultLine {
                                    label: qsTr("Main fuses")
                                    value: backend.fusesBlown ? qsTr("blown") : qsTr("good")
                                    fault: backend.fusesBlown
                                    heat: backend.fusesBlown ? 0 : backend.fuseHeat
                                    action: qsTr("Replace")
                                    actionName: "replaceFuses"
                                    onTriggered: backend.replaceFuses()
                                }
                                FaultLine {
                                    label: qsTr("Overload")
                                    value: backend.overloadTripped ? qsTr("tripped") : qsTr("closed")
                                    fault: backend.overloadTripped
                                    heat: backend.motorHeat
                                    action: qsTr("Reset")
                                    actionName: "resetOverload"
                                    actionEnabled: backend.overloadTripped && backend.motorHeat <= 0.6
                                    onTriggered: backend.resetOverload()
                                }
                                FaultLine {
                                    label: qsTr("Governor")
                                    value: backend.governorTripped ? qsTr("tripped") : qsTr("set")
                                    fault: backend.governorTripped
                                    action: qsTr("Reset")
                                    actionName: "resetGovernor"
                                    actionEnabled: backend.governorTripped && Math.abs(backend.speed) < 0.01
                                    onTriggered: backend.resetGovernor()
                                }
                                FaultLine {
                                    label: qsTr("Car safeties")
                                    value: backend.safetiesSet ? qsTr("set on the rails") : backend.safetySwitchOpen ? qsTr("switch open") : qsTr("clear")
                                    fault: backend.safetiesSet || backend.safetySwitchOpen
                                    action: qsTr("Reset")
                                    actionName: "resetSafetySwitch"
                                    actionEnabled: backend.safetySwitchOpen
                                    hint: backend.safetiesSet ? qsTr("Reset the governor and the switch, then run up on inspection to free the safeties.") : ""
                                    onTriggered: backend.resetSafetySwitch()
                                }
                                FaultLine {
                                    label: qsTr("Final limits")
                                    value: backend.finalLimit ? qsTr("open") : qsTr("made")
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
                                        action: modelData.kind !== "" ? win.faultAction(modelData) : qsTr("Repair")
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
                                title: qsTr("Sequence")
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
                                            text: qsTr("%1 s").arg(win.number(entry.modelData.time, 3))
                                            font.family: "monospace"
                                            font.pixelSize: 12
                                            color: theme.colors.muted
                                        }
                                        Label {
                                            Layout.preferredWidth: 50
                                            text: (backend.carCount > 1 && entry.modelData.car >= 0 ? win.carLetter(entry.modelData.car) + "·" : "") + entry.relay
                                            font.bold: true
                                            font.pixelSize: 12
                                            color: entry.modelData.picked ? theme.accent : theme.foreground
                                        }
                                        Label {
                                            Layout.preferredWidth: 90
                                            text: entry.modelData.picked ? qsTr("picked up") : qsTr("dropped out")
                                            font.pixelSize: 12
                                        }
                                        Label {
                                            Layout.fillWidth: true
                                            text: win.describe(entry.relay, parseInt(entry.relay.replace(/^[AB]/, "")) - 1).split(":")[0]
                                            elide: Text.ElideRight
                                            font.pixelSize: 12
                                            color: theme.colors.muted
                                        }
                                    }
                                }
                                Label {
                                    anchors.centerIn: parent
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    visible: log.count === 0
                                    text: qsTr("Press a floor number to place a car call, T for some traffic, or P for passengers")
                                    color: theme.colors.muted
                                }
                            }
                        }

                        // The duplex's dispatcher panel: its supervisory relays, and a
                        // row for each floor with that floor's hall call relays and,
                        // for each car, the relays that give it those calls.
                        Panel {
                            objectName: "dispatcher"
                            visible: backend.carCount > 1
                            title: qsTr("Dispatcher")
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
                                        model: ["", qsTr("Hall"), "", "A▲", "A▼", "B▲", "B▼"]
                                        delegate: Label {
                                            required property string modelData
                                            required property int index
                                            width: index === 0 ? 20 : dispatcherColumn.slot
                                            horizontalAlignment: Text.AlignHCenter
                                            text: modelData
                                            font.pixelSize: dispatcherColumn.slot < 24 ? 9 : 10
                                            font.bold: true
                                            color: (index === 3 || index === 4) && backend.selectedCar === 0
                                                   || (index === 5 || index === 6) && backend.selectedCar === 1 ? theme.accent : theme.colors.muted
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


    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        onClosed: content.forceActiveFocus()
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        GridLayout {
            columns: 4
            rowSpacing: 5
            columnSpacing: 20
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "1 – 9, 0", action: qsTr("Car call to that floor") },
                    { keys: "Ctrl+1 – 0", action: qsTr("Up hall call at that floor") },
                    { keys: "Alt+1 – 0", action: qsTr("Down hall call at that floor") },
                    { keys: "T", action: qsTr("A few random calls") },
                    { keys: "P", action: qsTr("Passengers arrive on their own") },
                    { keys: "O", action: qsTr("Door open button") },
                    { keys: "C", action: qsTr("Door close button") },
                    { keys: "S", action: qsTr("Car stop switch") },
                    { keys: "I", action: qsTr("Inspection switch on the car top") },
                    { keys: "↑  ↓", action: qsTr("Hold to run on inspection") },
                    { keys: "+  −", action: qsTr("More or less freight, 200 lb") },
                    { keys: "W  Shift+W", action: qsTr("More or less rope wear") },
                    { keys: "L  Shift+L", action: qsTr("More or less brake wear") },
                    { keys: "Y  Shift+Y", action: qsTr("More or less wear and tear") },
                    { keys: "B", action: qsTr("Random breakdowns on or off") },
                    { keys: "K", action: qsTr("Repair every breakdown") },
                    { keys: ".  ,", action: qsTr("Rated speed up or down, 25 ft/min") },
                    { keys: "U  Shift+U", action: qsTr("More or less acceleration") },
                    { keys: "D  Shift+D", action: qsTr("More or less deceleration") },
                    { keys: "J  Shift+J", action: qsTr("More or less jerk") },
                    { keys: "F", action: qsTr("Replace the main fuses") },
                    { keys: "E", action: qsTr("Reset the motor overload relay") },
                    { keys: "R", action: qsTr("Reset the governor") },
                    { keys: "X", action: qsTr("Reset the car safety switch") },
                    { keys: "H", action: qsTr("Take your hands off every relay") },
                    { keys: "PgUp  PgDn", action: qsTr("One floor more or less") },
                    { keys: "M", action: qsTr("Next machine") },
                    { keys: "G", action: qsTr("One car or two") },
                    { keys: "Tab", action: qsTr("Select the other car") },
                    { keys: "A", action: qsTr("Sound on or off") },
                    { keys: "Space", action: qsTr("Pause or run the clock") },
                    { keys: "[  ]", action: qsTr("Slow motion, or faster") },
                    { keys: "Ctrl+R", action: qsTr("Reset the machine") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    Layout.columnSpan: 2
                    spacing: 16
                    Label {
                        Layout.preferredWidth: 86
                        text: modelData.keys
                        color: theme.accent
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
            const title = kind === "cams" ? qsTr("Hoistway cams") : kind === "relay" ? qsTr("Stepping selector") : qsTr("Floor selector")
            return backend.carCount > 1 ? qsTr("%1, car %2").arg(title).arg(win.carLetter(car.index)) : title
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
                color: theme.colors.muted
                text: backend.selectorKind === "tape"
                      ? qsTr("Tape-driven, to scale. The advancer runs ahead to the next floor the car can still stop at.")
                      : backend.selectorKind === "selsyn"
                        ? qsTr("Driven by a selsyn. The advance carriage leads by a slowdown distance; a pawl catches it at the stopping floor.")
                        : backend.selectorKind === "relay"
                          ? qsTr("A stepping switch, notched a floor at a time by vanes all alike; the top and bottom landings reset it.")
                          : qsTr("Cams on the hoistway wall work a car-top switch; floor relays remember the floor ahead.")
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
        function titled(title) { return backend.carCount > 1 ? qsTr("%1, car %2").arg(title).arg(win.carLetter(car.index)) : title }
        function picked(name) { return win.carPicked(car, name) }
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 12


            Panel {
                title: controls.titled(backend.driveKind === "ac" ? qsTr("Two-speed AC drive") : qsTr("Motor-generator drive"))
                marked: controls.marked
                Layout.fillWidth: true
                Layout.minimumWidth: 420
                Layout.preferredHeight: win.stationHeight

                RowLayout {
                    anchors.fill: parent
                    spacing: 10

                    DialMeter {
                        visible: !win.acDrive
                        label: qsTr("Generator")
                        value: controls.car.generatorVoltage
                        minimum: -1
                        maximum: 1
                        reading: qsTr("%1 V").arg(win.number(Math.round(controls.car.generatorVoltage * 240) || 0))
                    }
                    DialMeter {
                        visible: win.acDrive
                        label: qsTr("Winding")
                        value: controls.picked("F") ? 1 : controls.picked("S") ? 0.25 : 0
                        reading: controls.picked("F") ? qsTr("fast") : controls.picked("S") ? qsTr("slow") : qsTr("off")
                    }
                    DialMeter {
                        label: qsTr("Car")
                        value: Math.abs(controls.car.speed)
                        maximum: backend.ratedSpeed * 1.35
                        reading: qsTr("%1 ft/min").arg(win.number(Math.abs(controls.car.speed) * win.fpm))
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        StatusLine {
                            label: qsTr("Brake")
                            value: controls.car.brakeSlipping ? qsTr("slipping") : controls.picked("BK") ? qsTr("lifted") : qsTr("set")
                            lit: controls.picked("BK")
                            warn: controls.car.brakeSlipping
                        }
                        StatusLine {
                            label: qsTr("Current")
                            value: qsTr("%1 %").arg(win.number(controls.car.motorCurrent * 100))
                            lit: controls.car.motorCurrent > 0.05
                            warn: controls.car.motorCurrent > 2
                        }
                        StatusLine {
                            visible: !win.acDrive
                            label: qsTr("MG set")
                            value: qsTr("%1 rpm").arg(win.number(controls.car.mgSpeed * 1150))
                            lit: controls.car.mgSpeed > 0.92
                        }
                        StatusLine {
                            label: qsTr("Doors")
                            value: controls.car.door <= 0 ? qsTr("closed") : controls.car.door >= 1 ? qsTr("open")
                                   : controls.picked("DO") ? qsTr("opening") : qsTr("closing")
                            lit: controls.car.door > 0
                        }
                        StatusLine {
                            objectName: "leveling"
                            label: qsTr("Sill")
                            readonly property real error: controls.car.sillError * 1000
                            // Only means something near a landing.
                            value: Math.abs(error) > 300 || Math.abs(controls.car.speed) > 0.05 ? "–"
                                   : qsTr("%1 in").arg((error >= 0 ? "+" : "") + win.number(error * win.inches / 1000, 2))
                            lit: Math.abs(error) < 7
                        }
                        StatusLine {
                            label: qsTr("Clock")
                            value: backend.paused ? qsTr("paused")
                                   : qsTr("%1 × speed").arg(win.number(backend.timeScale, backend.timeScale < 1 ? 2 : 0))
                            lit: !backend.paused
                        }
                    }
                }
            }

            Panel {
                title: controls.titled(qsTr("Car station"))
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
                            text: qsTr("Stop")
                            implicitWidth: 64
                            lit: !controls.car.stopSwitch
                            litColor: theme.colors.red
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
                            text: qsTr("Inspection")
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
            title: controls.titled(qsTr("Relay panel"))
            marked: controls.marked
            Layout.fillWidth: true
            Layout.preferredHeight: relayFlow.implicitHeight + 44

            RowLayout {
                x: parent.width - width
                y: -26
                spacing: 8
                Label {
                    text: qsTr("Click a relay to hold it in by hand, right-click to wedge it out")
                    font.pixelSize: 11
                    color: theme.colors.muted
                }
                Toggle {
                    visible: win.anyForced
                    text: qsTr("Hands off")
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
                            color: theme.colors.muted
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
                        text: qsTr("Call registration")
                        font.pixelSize: 11
                        color: theme.colors.muted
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
        color: theme.colors.lighter_background || Qt.lighter(theme.background, 1.2)
        radius: theme.radius
        border.color: theme.colors.selection

        Label {
            x: 12
            y: 8
            text: panel.title
            font.pixelSize: 13
            font.bold: true
            color: panel.marked ? theme.accent : theme.foreground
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
            color: line.warn ? theme.colors.red : line.lit ? theme.colors.green : theme.colors.selection
        }
        Label {
            Layout.preferredWidth: 72
            text: line.label
            font.pixelSize: 12
            color: theme.colors.muted
        }
        Label {
            Layout.fillWidth: true
            // Set outright so that mirroring turns it for right-to-left text.
            horizontalAlignment: Text.AlignLeft
            text: line.value
            font.pixelSize: 12
            elide: Text.ElideRight
            color: line.warn ? theme.colors.red : theme.foreground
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
            color: faultLine.fault ? theme.colors.red : theme.colors.green
        }
        Label {
            Layout.preferredWidth: 92
            text: faultLine.label
            font.pixelSize: 12
            color: theme.colors.muted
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
                color: faultLine.fault ? theme.colors.red : theme.foreground
            }
            // Heat, as a thin bar under the reading.
            Rectangle {
                visible: faultLine.heat > 0.005
                anchors.bottom: parent.bottom
                width: parent.width * Math.min(1, faultLine.heat)
                height: 3
                radius: 1
                color: faultLine.heat > 0.6 ? theme.colors.red : theme.colors.orange
            }
        }
        Rectangle {
            visible: faultLine.action !== ""
            objectName: faultLine.actionName
            Layout.preferredWidth: Math.max(58, actionLabel.implicitWidth + 16)
            Layout.preferredHeight: 20
            radius: Math.min(10, theme.radius)
            color: "transparent"
            border.color: faultLine.actionEnabled ? theme.accent : theme.colors.selection
            Label {
                id: actionLabel
                anchors.centerIn: parent
                text: faultLine.action
                font.pixelSize: 11
                color: faultLine.actionEnabled ? theme.accent : theme.colors.muted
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
            color: theme.colors.muted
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
        property color litColor: theme.colors.yellow
        signal clicked()
        implicitWidth: 40
        implicitHeight: 28
        radius: Math.min(6, theme.radius)
        color: lit ? litColor : "transparent"
        border.color: lit ? litColor : theme.colors.muted
        Label {
            anchors.centerIn: parent
            text: button.text
            font.pixelSize: 13
            font.bold: true
            color: button.lit ? theme.background : theme.foreground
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
        radius: Math.min(6, theme.radius)
        opacity: enabled ? 1 : 0.4
        color: held ? theme.accent : "transparent"
        border.color: held ? theme.accent : theme.colors.muted
        Label {
            anchors.centerIn: parent
            text: hold.text
            font.pixelSize: 13
            font.bold: true
            color: hold.held ? theme.accentForeground : theme.foreground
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
        radius: Math.min(15, theme.radius)
        color: on ? theme.accent : "transparent"
        border.color: on ? theme.accent : theme.colors.muted
        Label {
            id: caption
            anchors.centerIn: parent
            text: toggle.text
            font.pixelSize: 12
            color: toggle.on ? theme.accentForeground : theme.foreground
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
            color: theme.colors.muted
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
