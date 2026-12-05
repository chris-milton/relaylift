import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// The hoistway in elevation: the landings with their hall buttons and
// lanterns, the car with its doors, and the counterweight.
Item {
    id: root

    readonly property real topPosition: (backend.floors - 1) * backend.floorHeight
    // The car's floor sits on the landing line; the space above the top
    // landing is the overhead.
    readonly property real metres: topPosition + backend.floorHeight * 1.15
    readonly property real pixelsPerMetre: (height - 12) / metres
    function yFor(position) { return 6 + (metres - position) * pixelsPerMetre - backend.floorHeight * 0.15 * pixelsPerMetre }

    readonly property real shaftLeft: 76
    readonly property real shaftWidth: Math.max(60, width - shaftLeft - 8)

    // The shaft
    Rectangle {
        x: root.shaftLeft
        y: 0
        width: root.shaftWidth
        height: root.height
        color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
        border.color: theme.colors.selection
        radius: Math.min(4, theme.radius)
    }

    // Landings
    Repeater {
        model: backend.floors
        delegate: Item {
            id: landing
            required property int index
            readonly property real level: root.yFor(index * backend.floorHeight)
            readonly property bool here: Math.abs(backend.position - index * backend.floorHeight) < 0.02
            readonly property int upRelay: backend.hallUpRelays[index]
            readonly property int downRelay: backend.hallDownRelays[index]

            Rectangle {
                x: root.shaftLeft - 4
                y: landing.level
                width: root.shaftWidth + 8
                height: 2
                color: theme.colors.muted
            }
            Label {
                x: 4
                y: landing.level - 22
                text: (landing.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: 15
                font.bold: true
                color: landing.here ? theme.accent : theme.foreground
            }

            // Hall lanterns: lit over the doors of the landing the car stands
            // at, for the way it will leave.
            Column {
                x: 24
                y: landing.level - 42
                spacing: 2
                Text {
                    text: "▲"
                    font.pixelSize: 10
                    color: landing.here && backend.lantern > 0 ? theme.colors.green : theme.colors.selection
                }
                Text {
                    text: "▼"
                    font.pixelSize: 10
                    color: landing.here && backend.lantern < 0 ? theme.colors.red : theme.colors.selection
                }
            }

            // Hall buttons, lit by their call relays.
            Column {
                x: 42
                y: landing.level - 44
                spacing: 3
                HallButton {
                    objectName: "hallUp" + landing.index
                    visible: landing.upRelay >= 0
                    glyph: "▲"
                    lit: landing.upRelay >= 0 && backend.relayPicked[landing.upRelay] === true
                    onPressed: backend.hallCall(landing.index, 1)
                }
                HallButton {
                    objectName: "hallDown" + landing.index
                    visible: landing.downRelay >= 0
                    glyph: "▼"
                    lit: landing.downRelay >= 0 && backend.relayPicked[landing.downRelay] === true
                    onPressed: backend.hallCall(landing.index, -1)
                }
            }
        }
    }

    // Counterweight, travelling the other way.
    Rectangle {
        x: root.shaftLeft + root.shaftWidth - 16
        width: 10
        height: backend.floorHeight * root.pixelsPerMetre * 0.45
        y: root.yFor(root.topPosition - backend.position) - height
        color: theme.colors.muted
        radius: 1
    }

    // Hoist ropes from the overhead to the car.
    Rectangle {
        x: root.shaftLeft + (root.shaftWidth - 18) / 2 - 1
        y: 0
        width: 2
        height: car.y
        color: theme.colors.muted
    }

    // The car
    Rectangle {
        id: car
        objectName: "car"
        x: root.shaftLeft + 6
        width: root.shaftWidth - 30
        height: backend.floorHeight * root.pixelsPerMetre * 0.72
        y: root.yFor(backend.position) - height
        color: theme.colors.lighter_background || theme.colors.selection
        border.color: theme.foreground
        border.width: 1
        radius: Math.min(2, theme.radius)

        // The interior, seen through the doors.
        Rectangle {
            anchors.fill: parent
            anchors.margins: 4
            color: Qt.rgba(theme.colors.yellow.r, theme.colors.yellow.g, theme.colors.yellow.b, 0.35)

            Rectangle {
                width: parent.width / 2 * (1 - backend.door)
                height: parent.height
                color: theme.colors.muted
                border.color: theme.colors.selection
            }
            Rectangle {
                x: parent.width - width
                width: parent.width / 2 * (1 - backend.door)
                height: parent.height
                color: theme.colors.muted
                border.color: theme.colors.selection
            }
        }

        // The leveling inductors on the car top.
        Row {
            anchors.bottom: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 4
            Rectangle {
                width: 8; height: 5
                color: root.picked("LU") ? theme.accent : theme.colors.selection
            }
            Rectangle {
                width: 8; height: 5
                color: root.picked("LD") ? theme.accent : theme.colors.selection
            }
        }
    }

    function picked(name) {
        const relays = backend.relays
        for (let i = 0; i < relays.length; ++i)
            if (relays[i].name === name)
                return backend.relayPicked[i] === true
        return false
    }

    component HallButton: Rectangle {
        id: button
        property string glyph
        property bool lit
        signal pressed()
        width: 18
        height: 18
        radius: 9
        color: lit ? theme.colors.yellow : "transparent"
        border.color: lit ? theme.colors.yellow : theme.colors.muted
        Text {
            anchors.centerIn: parent
            text: button.glyph
            font.pixelSize: 9
            color: button.lit ? theme.background : theme.foreground
        }
        MouseArea {
            anchors.fill: parent
            cursorShape: Qt.PointingHandCursor
            onClicked: button.pressed()
        }
    }
}
