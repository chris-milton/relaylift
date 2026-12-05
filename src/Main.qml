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

    function relayIndex(name) {
        const relays = backend.relays
        for (let i = 0; i < relays.length; ++i)
            if (relays[i].name === name)
                return i
        return -1
    }
    function picked(name) { return backend.relayPicked[relayIndex(name)] === true }

    function describe(name, floor) {
        const floorName = (floor + 1).toLocaleString(Qt.locale(), 'f', 0)
        if (/^[0-9]+C$/.test(name))
            return qsTr("Car call relay for floor %1, latched by its button and released when the car answers it").arg(floorName)
        if (/^[0-9]+U$/.test(name))
            return qsTr("Up hall call relay for floor %1").arg(floorName)
        if (/^[0-9]+D$/.test(name))
            return qsTr("Down hall call relay for floor %1").arg(floorName)
        switch (name) {
        case "SAF": return qsTr("Safety relay: the car stop switch, final limits and governor switch in series")
        case "GS": return qsTr("Gate switch relay: the car door is fully closed")
        case "DL": return qsTr("Door lock relay: the hoistway door interlocks are proved locked")
        case "MG": return qsTr("Motor-generator starter: starts the MG set on demand and keeps it running on an idle timer")
        case "GR": return qsTr("Generator ready relay: the MG set is up to speed")
        case "UP": return qsTr("Up preference: there are calls above, so the car will travel up")
        case "DP": return qsTr("Down preference: there are calls below, so the car will travel down")
        case "U": return qsTr("Up direction switch: feeds the generator field for up travel and holds itself in until the stop")
        case "D": return qsTr("Down direction switch: feeds the generator field for down travel and holds itself in until the stop")
        case "BK": return qsTr("Brake contactor: lifts the brake while a direction switch is in")
        case "1A": return qsTr("First accelerating contactor: shorts a step of generator field resistance, timed by its dashpot")
        case "2A": return qsTr("Second accelerating contactor: shorts the next step of field resistance")
        case "3A": return qsTr("Third accelerating contactor: full field, contract speed")
        case "AM": return qsTr("Advancer motor relay: drives the selector's advancer carriage to the next floor bar")
        case "ST": return qsTr("Stopping relay: the advancer's brushes found a reason to stop at their floor")
        case "SD": return qsTr("Slowdown relay: the crosshead's cam reached the floor bar's slowdown contact; drops the accelerating contactors")
        case "LU": return qsTr("Up leveling inductor relay: the car is below the landing, inside the leveling zone")
        case "LD": return qsTr("Down leveling inductor relay: the car is above the landing, inside the leveling zone")
        case "DO": return qsTr("Door open relay: runs the door operator open")
        case "DT": return qsTr("Door dwell timer: holds the doors open, longer for a hall call")
        case "DC": return qsTr("Door close relay: runs the door operator closed")
        }
        return ""
    }

    Shortcut { sequence: "?"; onActivated: help.opened ? help.close() : help.open() }
    Shortcut { sequence: "Q"; onActivated: Qt.quit() }
    Shortcut { sequence: "Space"; onActivated: backend.togglePause() }
    Shortcut { sequence: "O"; onActivated: backend.doorOpen() }
    Shortcut { sequence: "C"; onActivated: backend.doorClose() }
    Shortcut { sequence: "S"; onActivated: backend.toggleStopSwitch() }
    Shortcut { sequence: "T"; onActivated: backend.traffic() }
    Shortcut { sequence: "["; onActivated: backend.slower() }
    Shortcut { sequence: "]"; onActivated: backend.faster() }
    Shortcut { sequence: "Ctrl+R"; onActivated: backend.reset() }
    Instantiator {
        model: backend.floors
        delegate: QtObject {
            required property int index
            property Shortcut car: Shortcut { sequence: String(index + 1); onActivated: backend.carCall(index) }
            property Shortcut up: Shortcut { sequence: "Ctrl+" + (index + 1); onActivated: backend.hallCall(index, 1) }
            property Shortcut down: Shortcut { sequence: "Alt+" + (index + 1); onActivated: backend.hallCall(index, -1) }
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
                Layout.preferredWidth: 220
                Layout.fillHeight: true

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 8

                    // The car position indicator, driven from the selector.
                    // Its header is as tall as the selector's, so the landings
                    // and the floor bars line up across the two panels.
                    RowLayout {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.preferredHeight: win.headerHeight
                        spacing: 10
                        Label {
                            text: "▼"
                            font.pixelSize: 18
                            color: win.picked("D") ? theme.colors.red : theme.colors.selection
                        }
                        Label {
                            objectName: "indicator"
                            text: (backend.indicatorFloor + 1).toLocaleString(Qt.locale(), 'f', 0)
                            font.pixelSize: 30
                            font.bold: true
                            color: theme.colors.orange
                        }
                        Label {
                            text: "▲"
                            font.pixelSize: 18
                            color: win.picked("U") ? theme.colors.green : theme.colors.selection
                        }
                    }
                    HoistwayView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                    }
                }
            }

            Panel {
                title: qsTr("Floor selector")
                Layout.preferredWidth: 230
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
                        text: qsTr("Tape-driven, to scale. The advancer runs ahead to the next floor the car can still stop at.")
                        wrapMode: Text.Wrap
                        font.pixelSize: 11
                        color: theme.colors.muted
                    }
                    SelectorView {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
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
                        title: qsTr("Motor-generator drive")
                        Layout.fillWidth: true
                        Layout.preferredHeight: 170

                        RowLayout {
                            anchors.fill: parent
                            spacing: 10

                            DialMeter {
                                label: qsTr("Generator")
                                value: backend.generatorVoltage
                                minimum: -1
                                maximum: 1
                                reading: qsTr("%1 V").arg(Math.round(backend.generatorVoltage * 240).toLocaleString(Qt.locale(), 'f', 0))
                            }
                            DialMeter {
                                label: qsTr("Car")
                                value: Math.abs(backend.speed)
                                maximum: backend.contractSpeed * 1.12
                                reading: qsTr("%1 ft/min").arg(Math.round(Math.abs(backend.speed) * 196.85).toLocaleString(Qt.locale(), 'f', 0))
                            }
                            DialMeter {
                                label: qsTr("MG set")
                                value: backend.mgSpeed
                                reading: qsTr("%1 rpm").arg(Math.round(backend.mgSpeed * 1150).toLocaleString(Qt.locale(), 'f', 0))
                            }

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 4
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
                                    readonly property real error: (backend.position - Math.round(backend.position / backend.floorHeight) * backend.floorHeight) * 1000
                                    // Only means something near a landing.
                                    value: Math.abs(error) > backend.levelingZone * 1000 ? "–"
                                           : qsTr("%1 mm").arg((error >= 0 ? "+" : "") + Math.round(error).toLocaleString(Qt.locale(), 'f', 0))
                                    lit: Math.abs(error) < 10
                                }
                                StatusLine {
                                    label: qsTr("Clock")
                                    value: backend.paused ? qsTr("paused")
                                           : qsTr("%1 × speed").arg(backend.timeScale.toLocaleString(Qt.locale(), 'f', backend.timeScale < 1 ? 2 : 0))
                                    lit: !backend.paused
                                }
                            }
                        }
                    }

                    Panel {
                        title: qsTr("Car station")
                        Layout.preferredWidth: 248
                        Layout.preferredHeight: 170

                        ColumnLayout {
                            anchors.fill: parent
                            spacing: 6

                            GridLayout {
                                Layout.alignment: Qt.AlignHCenter
                                columns: 4
                                rowSpacing: 6
                                columnSpacing: 6
                                Repeater {
                                    // Highest floor first, the way a car station reads.
                                    model: backend.floors
                                    delegate: CarButton {
                                        required property int index
                                        readonly property int floor: backend.floors - 1 - index
                                        objectName: "carButton" + floor
                                        text: (floor + 1).toLocaleString(Qt.locale(), 'f', 0)
                                        lit: backend.relayPicked[backend.carCallRelays[floor]] === true
                                        onClicked: backend.carCall(floor)
                                    }
                                }
                            }
                            RowLayout {
                                Layout.alignment: Qt.AlignHCenter
                                spacing: 6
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
                    title: qsTr("Relay panel")
                    Layout.fillWidth: true
                    Layout.preferredHeight: relayFlow.implicitHeight + 44

                    // Each group of relays is a box of its own, and the boxes
                    // sit side by side as far as the panel is wide.
                    Flow {
                        id: relayFlow
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 16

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
                                Row {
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
                                model: [backend.carCallRelays, backend.hallUpRelays, backend.hallDownRelays]
                                delegate: Row {
                                    id: callRow
                                    required property var modelData
                                    spacing: 3
                                    Repeater {
                                        model: callRow.modelData
                                        delegate: Item {
                                            id: slot
                                            required property var modelData
                                            implicitWidth: 38
                                            implicitHeight: 40
                                            RelayCard {
                                                visible: slot.modelData >= 0
                                                compact: true
                                                name: visible ? backend.relays[slot.modelData].name : ""
                                                description: visible ? win.describe(name, backend.relays[slot.modelData].floor) : ""
                                                coil: visible && backend.relayCoil[slot.modelData] === true
                                                picked: visible && backend.relayPicked[slot.modelData] === true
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
                            width: ListView.view.width
                            spacing: 12
                            Label {
                                Layout.preferredWidth: 70
                                text: qsTr("%1 s").arg(entry.modelData.time.toLocaleString(Qt.locale(), 'f', 3))
                                font.family: "monospace"
                                font.pixelSize: 12
                                color: theme.colors.muted
                            }
                            Label {
                                Layout.preferredWidth: 34
                                text: entry.modelData.name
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
                                text: win.describe(entry.modelData.name, parseInt(entry.modelData.name) - 1).split(":")[0]
                                elide: Text.ElideRight
                                font.pixelSize: 12
                                color: theme.colors.muted
                            }
                        }
                    }
                    Label {
                        anchors.centerIn: parent
                        visible: log.count === 0
                        text: qsTr("Press a floor number to place a car call, or T for some traffic")
                        color: theme.colors.muted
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
        background: Rectangle {
            color: theme.background
            border.color: theme.colors.selection
            radius: theme.radius
        }

        ColumnLayout {
            spacing: 8
            LayoutMirroring.enabled: win.rightToLeft
            LayoutMirroring.childrenInherit: true

            Repeater {
                model: [
                    { keys: "1 – 8", action: qsTr("Car call to that floor") },
                    { keys: "Ctrl+1 – 8", action: qsTr("Up hall call at that floor") },
                    { keys: "Alt+1 – 8", action: qsTr("Down hall call at that floor") },
                    { keys: "T", action: qsTr("A few random calls") },
                    { keys: "O", action: qsTr("Door open button") },
                    { keys: "C", action: qsTr("Door close button") },
                    { keys: "S", action: qsTr("Car stop switch") },
                    { keys: "Space", action: qsTr("Pause or run the clock") },
                    { keys: "[  ]", action: qsTr("Slow motion, or faster") },
                    { keys: "Ctrl+R", action: qsTr("Reset the machine") },
                    { keys: "?", action: qsTr("Show or hide the shortcuts") },
                    { keys: "Q", action: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    spacing: 24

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
            id: heading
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
        spacing: 8
        Rectangle {
            Layout.preferredWidth: 8
            Layout.preferredHeight: 8
            radius: 4
            color: line.lit ? theme.colors.green : theme.colors.selection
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
        implicitWidth: 44
        implicitHeight: 32
        radius: Math.min(6, theme.radius)
        color: lit ? litColor : "transparent"
        border.color: lit ? litColor : theme.colors.muted
        border.width: 1
        Label {
            anchors.centerIn: parent
            text: button.text
            font.pixelSize: 14
            font.bold: true
            color: button.lit ? theme.background : theme.foreground
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: button.clicked()
        }
    }
}
