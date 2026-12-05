import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts
import QtQml

ApplicationWindow {
    id: win
    width: 1440
    height: 900
    minimumWidth: 1180
    minimumHeight: 760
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

    function number(value, decimals) { return Number(value).toLocaleString(Qt.locale(), 'f', decimals || 0) }
    function carLetter(car) { return car === 0 ? "A" : "B" }
    function picked(name) {
        const relays = backend.relays
        for (let i = 0; i < relays.length; ++i)
            if (relays[i].name === name)
                return backend.relayPicked[i] === true
        return false
    }

    function machineName(id) {
        switch (id) {
        case "otis": return qsTr("Otis, 1950s")
        case "westinghouse": return qsTr("Westinghouse, 1960s")
        case "ac": return qsTr("Two-speed AC")
        }
        return id
    }
    function machineDescription(id) {
        switch (id) {
        case "otis": return qsTr("1950s. A steel tape from the car drives the selector; a motor-driven advancer runs ahead to the next floor the car can stop at. Ward-Leonard motor-generator drive with three timed accelerating contactors, inductor leveling and releveling. 8 floors, 350 ft/min.")
        case "westinghouse": return qsTr("Early 1960s. A self-synchronous motor drives the selector; the advance carriage leads on a lost-motion coupling until a stop pawl catches the floor's lug, and the closing gap shapes a smooth slowdown. Regulated generator drive. 10 floors, 500 ft/min.")
        case "ac": return qsTr("The low-rise car of any small builder. No MG set: a two-speed AC motor, slowed and stopped by cams in the hoistway, with floor relays notched on by the cams. No releveling, so where it stops depends on the load. 6 floors, 150 ft/min.")
        }
        return ""
    }

    function describe(name, floor) {
        const floorName = number(floor + 1)
        if (/^[0-9]+C$/.test(name))
            return qsTr("Car call relay for floor %1, latched by its button and released when the car answers it").arg(floorName)
        if (/^[0-9]+U$/.test(name))
            return qsTr("Up hall call relay for floor %1").arg(floorName)
        if (/^[0-9]+D$/.test(name))
            return qsTr("Down hall call relay for floor %1").arg(floorName)
        if (/^[0-9]+FL$/.test(name))
            return qsTr("Floor relay for floor %1: notched on by the hoistway cams, it marks the floor the car is bound for").arg(floorName)
        switch (name) {
        case "SAF": return qsTr("Safety relay: the car stop switch, final limits and governor switch in series")
        case "GS": return qsTr("Gate switch relay: the car door is fully closed")
        case "DL": return qsTr("Door lock relay: the hoistway door interlocks are proved locked")
        case "OL": return qsTr("Overload relay: the platform's load-weighing switch; holds the doors open and the car at the floor")
        case "LW": return qsTr("Load-weighing bypass relay: the car is over 80 % full and runs past hall calls")
        case "MG": return qsTr("Motor-generator starter: starts the MG set on demand and keeps it running on an idle timer")
        case "GR": return qsTr("Generator ready relay: the MG set is up to speed")
        case "UP": return qsTr("Up preference: there are calls above, so the car will travel up")
        case "DP": return qsTr("Down preference: there are calls below, so the car will travel down")
        case "U": return qsTr("Up direction switch: sets the drive for up travel and holds itself in until the stop")
        case "D": return qsTr("Down direction switch: sets the drive for down travel and holds itself in until the stop")
        case "BK": return qsTr("Brake contactor: lifts the brake while a direction switch is in")
        case "1A": return qsTr("First accelerating contactor: shorts a step of generator field resistance, timed by its dashpot")
        case "2A": return qsTr("Second accelerating contactor: shorts the next step of field resistance")
        case "3A": return qsTr("Third accelerating contactor: full field, contract speed")
        case "F": return qsTr("Fast-winding contactor: runs the motor on its high-speed winding")
        case "S": return qsTr("Slow-winding contactor: the slow winding brakes the car to a quarter speed for the stop")
        case "AM": return backend.selectorKind === "selsyn"
                   ? qsTr("Advance motor relay: runs the advance carriage out to its lead ahead of the synchronous carriage")
                   : qsTr("Advancer motor relay: drives the selector's advancer carriage to the next floor bar")
        case "ST": return qsTr("Stopping relay: the advancer's brushes found a reason to stop at their floor")
        case "SD": return backend.selectorKind === "cams"
                   ? qsTr("Slowdown relay: the car-top switch met the slowdown cam of a floor with a call; transfers to the slow winding")
                   : qsTr("Slowdown relay: the crosshead's cam reached the floor bar's slowdown contact; drops the accelerating contactors")
        case "UPL": return qsTr("Up pawl relay: projects the stop pawl to catch the next floor-stop unit going up")
        case "DPL": return qsTr("Down pawl relay: projects the stop pawl to catch the next floor-stop unit going down")
        case "LU": return qsTr("Up leveling inductor relay: the car is below the landing, inside the leveling zone")
        case "LD": return qsTr("Down leveling inductor relay: the car is above the landing, inside the leveling zone")
        case "RL": return qsTr("Releveling relay: the ropes have let the car off the sill; after a moment to settle, it levels the car back, doors open or not")
        case "DO": return qsTr("Door open relay: runs the door operator open")
        case "DT": return qsTr("Door dwell timer: holds the doors open, longer for a hall call, and while people cross the sill")
        case "DC": return qsTr("Door close relay: runs the door operator closed")
        case "PA": return qsTr("Car A parked at the lobby: it leaves hall calls to the free car")
        case "PB": return qsTr("Car B parked at the lobby: it leaves hall calls to the free car")
        case "HT": return qsTr("Hall call timer: when calls have waited with the free car standing, the parked car goes too")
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
    Shortcut { sequence: "T"; onActivated: backend.traffic() }
    Shortcut { sequence: "P"; onActivated: backend.togglePassengers() }
    Shortcut { sequence: "A"; onActivated: backend.setSoundOn(!backend.soundOn) }
    Shortcut { sequence: "M"; onActivated: backend.setProfile((backend.profileIndex + 1) % backend.profiles.length) }
    Shortcut { sequence: "G"; onActivated: backend.setCarCount(backend.carCount === 1 ? 2 : 1) }
    Shortcut { sequence: "Tab"; enabled: backend.carCount > 1; onActivated: backend.selectCar(1 - backend.selectedCar) }
    Shortcut { sequence: "="; onActivated: backend.setExtraLoad(backend.extraLoad + 100) }
    Shortcut { sequence: "+"; onActivated: backend.setExtraLoad(backend.extraLoad + 100) }
    Shortcut { sequence: "-"; onActivated: backend.setExtraLoad(backend.extraLoad - 100) }
    Shortcut { sequence: "W"; onActivated: backend.setRopeWear(backend.ropeWear + 0.1) }
    Shortcut { sequence: "Shift+W"; onActivated: backend.setRopeWear(backend.ropeWear - 0.1) }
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
        anchors.fill: parent
        LayoutMirroring.enabled: win.rightToLeft
        LayoutMirroring.childrenInherit: true

        RowLayout {
            anchors.fill: parent
            anchors.margins: 12
            spacing: 12

            Panel {
                title: qsTr("Hoistway")
                Layout.preferredWidth: backend.carCount > 1 ? 250 : 200
                Layout.fillHeight: true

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

            Panel {
                title: backend.selectorKind === "cams" ? qsTr("Hoistway cams") : qsTr("Floor selector")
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
                                : qsTr("Cams on the hoistway wall work a car-top switch; floor relays remember the floor ahead.")
                    }
                    Loader {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        sourceComponent: backend.selectorKind === "tape" ? tapeSelector
                                         : backend.selectorKind === "selsyn" ? selsynSelector : camSelector
                    }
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
                        Layout.preferredHeight: 150

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 4
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8
                                ComboBox {
                                    id: machine
                                    objectName: "machine"
                                    Layout.preferredWidth: 220
                                    Material.roundedScale: theme.radius
                                    focusPolicy: Qt.NoFocus
                                    model: backend.profiles.map(p => win.machineName(p.id))
                                    currentIndex: backend.profileIndex
                                    onActivated: index => backend.setProfile(index)
                                }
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
                                    objectName: "sound"
                                    text: backend.soundWorks ? qsTr("Sound") : qsTr("No sound device")
                                    on: backend.soundOn && backend.soundWorks
                                    onClicked: backend.setSoundOn(!backend.soundOn)
                                }
                                Item { Layout.fillWidth: true }
                            }
                            Label {
                                Layout.fillWidth: true
                                Layout.fillHeight: true
                                text: win.machineDescription(backend.profileId)
                                wrapMode: Text.Wrap
                                elide: Text.ElideRight
                                font.pixelSize: 12
                                color: theme.colors.muted
                            }
                        }
                    }

                    Panel {
                        title: backend.carCount > 1 ? qsTr("Load and ropes, car %1").arg(win.carLetter(backend.selectedCar)) : qsTr("Load and ropes")
                        Layout.preferredWidth: 330
                        Layout.preferredHeight: 150

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 0
                            SliderLine {
                                id: loadSlider
                                objectName: "loadSlider"
                                label: qsTr("Freight")
                                to: backend.capacity * 1.3
                                stepSize: 25
                                reading: qsTr("%1 kg").arg(win.number(value))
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
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 12
                                Label {
                                    objectName: "loadReading"
                                    text: qsTr("%1 of %2 kg").arg(win.number(backend.load)).arg(win.number(backend.capacity))
                                    font.pixelSize: 12
                                    color: backend.load > backend.capacity ? theme.colors.red : theme.foreground
                                }
                                Label {
                                    text: qsTr("%Ln riders", "", backend.passengers)
                                    font.pixelSize: 12
                                    color: theme.colors.muted
                                }
                                Label {
                                    text: qsTr("stretch %1 mm").arg(win.number(backend.stretch * 1000))
                                    font.pixelSize: 12
                                    color: theme.colors.muted
                                }
                            }
                        }
                        Connections {
                            target: backend
                            function onControlsChanged() {
                                loadSlider.value = backend.extraLoad
                                wearSlider.value = backend.ropeWear
                            }
                            function onConfigChanged() {
                                loadSlider.value = backend.extraLoad
                                wearSlider.value = backend.ropeWear
                            }
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 12

                    Panel {
                        title: backend.driveKind === "ac" ? qsTr("Two-speed AC drive") : qsTr("Motor-generator drive")
                        Layout.fillWidth: true
                        Layout.preferredHeight: 160

                        RowLayout {
                            anchors.fill: parent
                            spacing: 10

                            DialMeter {
                                visible: backend.driveKind !== "ac"
                                label: qsTr("Generator")
                                value: backend.generatorVoltage
                                minimum: -1
                                maximum: 1
                                reading: qsTr("%1 V").arg(win.number(Math.round(backend.generatorVoltage * 240) || 0))
                            }
                            DialMeter {
                                label: qsTr("Car")
                                value: Math.abs(backend.speed)
                                maximum: backend.contractSpeed * 1.15
                                reading: qsTr("%1 ft/min").arg(win.number(Math.abs(backend.speed) * 196.85))
                            }
                            DialMeter {
                                visible: backend.driveKind !== "ac"
                                label: qsTr("MG set")
                                value: backend.mgSpeed
                                reading: qsTr("%1 rpm").arg(win.number(backend.mgSpeed * 1150))
                            }
                            DialMeter {
                                visible: backend.driveKind === "ac"
                                label: qsTr("Winding")
                                value: win.picked("F") ? 1 : win.picked("S") ? 0.25 : 0
                                reading: win.picked("F") ? qsTr("fast") : win.picked("S") ? qsTr("slow") : qsTr("off")
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 3
                                StatusLine {
                                    label: qsTr("Brake")
                                    value: win.picked("BK") ? qsTr("lifted") : qsTr("set")
                                    lit: win.picked("BK")
                                }
                                StatusLine {
                                    label: qsTr("Doors")
                                    value: backend.door <= 0 ? qsTr("closed") : backend.door >= 1 ? qsTr("open")
                                           : win.picked("DO") ? qsTr("opening") : qsTr("closing")
                                    lit: backend.door > 0
                                }
                                StatusLine {
                                    objectName: "leveling"
                                    label: qsTr("Sill")
                                    readonly property real error: backend.sillError * 1000
                                    // Only means something near a landing.
                                    value: Math.abs(error) > 300 || Math.abs(backend.speed) > 0.05 ? "–"
                                           : qsTr("%1 mm").arg((error >= 0 ? "+" : "") + win.number(error))
                                    lit: Math.abs(error) < 7
                                }
                                StatusLine {
                                    label: qsTr("Load")
                                    value: win.picked("OL") ? qsTr("overloaded") : win.picked("LW") ? qsTr("full, bypassing") : qsTr("normal")
                                    lit: !win.picked("OL")
                                    warn: win.picked("OL")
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
                        title: backend.carCount > 1 ? qsTr("Car station, car %1").arg(win.carLetter(backend.selectedCar)) : qsTr("Car station")
                        Layout.preferredWidth: 260
                        Layout.preferredHeight: 160

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 6

                            GridLayout {
                                Layout.alignment: Qt.AlignHCenter
                                columns: 5
                                rowSpacing: 5
                                columnSpacing: 5
                                Repeater {
                                    // Highest floor first, the way a car station reads.
                                    model: backend.floors
                                    delegate: CarButton {
                                        required property int index
                                        readonly property int floor: backend.floors - 1 - index
                                        objectName: "carButton" + floor
                                        text: win.number(floor + 1)
                                        lit: backend.relayPicked[backend.carCallRelays[floor]] === true
                                        onClicked: backend.carCall(floor)
                                    }
                                }
                            }
                            RowLayout {
                                Layout.alignment: Qt.AlignHCenter
                                spacing: 5
                                CarButton { text: "◀▶"; onClicked: backend.doorOpen() }
                                CarButton { text: "▶◀"; onClicked: backend.doorClose() }
                                CarButton {
                                    objectName: "stopSwitch"
                                    text: qsTr("Stop")
                                    implicitWidth: 64
                                    lit: !backend.stopSwitch
                                    litColor: theme.colors.red
                                    onClicked: backend.toggleStopSwitch()
                                }
                            }
                        }
                    }
                }

                Panel {
                    title: backend.carCount > 1 ? qsTr("Relay panel, car %1").arg(win.carLetter(backend.selectedCar)) : qsTr("Relay panel")
                    Layout.fillWidth: true
                    Layout.preferredHeight: relayFlow.implicitHeight + 44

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
                                        for (const relay of backend.relays)
                                            if (relay.group === group.modelData.key) ++n
                                        return n * 55
                                    }
                                    spacing: 5
                                    Repeater {
                                        model: backend.relays
                                        delegate: RelayCard {
                                            required property var modelData
                                            required property int index
                                            visible: modelData.group === group.modelData.key
                                            objectName: "relay_" + modelData.name
                                            name: modelData.name
                                            description: win.describe(modelData.name, modelData.floor)
                                            coil: backend.relayCoil[index] === true
                                            picked: backend.relayPicked[index] === true
                                        }
                                    }
                                }
                            }
                        }

                        // The duplex's supervisory relays.
                        Column {
                            visible: backend.carCount > 1
                            spacing: 4
                            Label {
                                text: qsTr("Group supervision")
                                font.pixelSize: 11
                                color: theme.colors.muted
                            }
                            Row {
                                spacing: 5
                                Repeater {
                                    model: backend.groupRelays
                                    delegate: RelayCard {
                                        required property var modelData
                                        required property int index
                                        visible: modelData.group === "supervisory"
                                        name: modelData.name
                                        description: win.describe(modelData.name, modelData.floor)
                                        coil: backend.groupCoil[index] === true
                                        picked: backend.groupPicked[index] === true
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
                                model: [
                                    { relays: backend.carCallRelays, hall: false },
                                    { relays: backend.hallUpRelays, hall: true },
                                    { relays: backend.hallDownRelays, hall: true }
                                ]
                                delegate: Row {
                                    id: callRow
                                    required property var modelData
                                    spacing: 3
                                    Repeater {
                                        model: callRow.modelData.relays
                                        delegate: Item {
                                            id: slot
                                            required property var modelData
                                            readonly property bool hall: callRow.modelData.hall
                                            readonly property var info: modelData >= 0 ? (hall ? backend.groupRelays : backend.relays)[modelData] : null
                                            implicitWidth: 38
                                            implicitHeight: 40
                                            RelayCard {
                                                visible: slot.info !== null
                                                compact: true
                                                name: slot.info ? slot.info.name : ""
                                                description: slot.info ? win.describe(slot.info.name, slot.info.floor) : ""
                                                coil: slot.info !== null && (slot.hall ? backend.groupCoil : backend.relayCoil)[slot.modelData] === true
                                                picked: slot.info !== null && (slot.hall ? backend.groupPicked : backend.relayPicked)[slot.modelData] === true
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                Panel {
                    title: qsTr("Sequence")
                    Layout.fillWidth: true
                    Layout.fillHeight: true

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
                                Layout.preferredWidth: 44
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
                                text: win.describe(entry.relay, parseInt(entry.relay) - 1).split(":")[0]
                                elide: Text.ElideRight
                                font.pixelSize: 12
                                color: theme.colors.muted
                            }
                        }
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: log.count === 0
                        text: qsTr("Press a floor number to place a car call, T for some traffic, or P for passengers")
                        color: theme.colors.muted
                    }
                }
            }
        }
    }

    Component { id: tapeSelector; TapeSelector {} }
    Component { id: selsynSelector; SelsynSelector {} }
    Component { id: camSelector; CamSelector {} }

    Popup {
        id: help
        objectName: "help"
        anchors.centerIn: Overlay.overlay
        modal: true
        focus: true
        padding: 24
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        GridLayout {
            columns: 2
            rowSpacing: 6
            columnSpacing: 24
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
                    { keys: "+  −", action: qsTr("More or less freight, 100 kg") },
                    { keys: "W  Shift+W", action: qsTr("More or less rope wear") },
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
                    spacing: 16
                    Label {
                        Layout.preferredWidth: 90
                        text: modelData.keys
                        color: theme.accent
                        font.bold: true
                    }
                    Label { text: modelData.action }
                }
            }
        }
    }

    component Panel: Rectangle {
        id: panel
        property string title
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
            Layout.preferredWidth: 54
            text: line.label
            font.pixelSize: 12
            color: theme.colors.muted
        }
        Label {
            Layout.fillWidth: true
            text: line.value
            font.pixelSize: 12
            elide: Text.ElideRight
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
        property alias to: slider.to
        property alias stepSize: slider.stepSize
        signal moved()
        Layout.fillWidth: true
        spacing: 6
        Label {
            Layout.preferredWidth: 70
            text: sliderLine.label
            font.pixelSize: 12
            color: theme.colors.muted
        }
        Slider {
            id: slider
            Layout.fillWidth: true
            focusPolicy: Qt.NoFocus
            from: 0
            onMoved: sliderLine.moved()
        }
        Label {
            Layout.preferredWidth: 58
            text: sliderLine.reading
            font.pixelSize: 12
            horizontalAlignment: Text.AlignRight
        }
    }
}
