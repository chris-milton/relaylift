import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Otis's floor controller of about 1905 (Sundh, US 848,405): a chain from the
// hoisting drum's shaft turns a worm, and the worm a shaft of narrow drums,
// one for each floor, half a turn over the whole travel. Each drum is shown
// unrolled, as through a window at its brushes: the up ring above, the down
// ring below, each with the notch where its brush drops in and stops the car.
// The rows line up with the hoistway's landings.
Item {
    id: root

    // The car whose selector this is.
    required property var car

    readonly property real topPosition: (backend.floors - 1) * backend.floorHeight
    readonly property real metres: topPosition + backend.floorHeight * 1.15
    readonly property real pixelsPerMetre: (height - 12) / metres
    function yFor(position) { return 6 + (metres - position) * pixelsPerMetre - backend.floorHeight * 0.15 * pixelsPerMetre }

    readonly property real stripLeft: 20
    readonly property real stripWidth: width - stripLeft - 50
    readonly property real brushX: stripLeft + stripWidth / 2
    // The drum's surface passes the brushes a floor's travel to half the
    // window, so a notch comes into view a floor before its stop.
    readonly property real surfacePerMetre: stripWidth / 2 / backend.floorHeight
    readonly property real stripHeight: Math.max(10, Math.min(26, backend.floorHeight * pixelsPerMetre - 8))
    readonly property real shaftTurn: root.topPosition > 0 ? root.car.position / root.topPosition * 180 : 0

    Rectangle {
        width: root.width
        height: root.height
        color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
        border.color: theme.colors.selection
        radius: Math.min(4, theme.radius)
    }

    // The drum shaft, through every drum.
    Rectangle {
        x: root.brushX - 1
        y: 14
        width: 2
        height: root.height - 20
        color: theme.colors.muted
    }

    // The drive at the head of the shaft: the sprocket the chain from the
    // hoisting drum turns, and the worm, and the shaft's end turning its
    // half revolution.
    Item {
        objectName: "drumDrive"
        x: root.brushX - 46
        y: 2
        width: 92
        height: 24
        Rectangle {
            x: 0
            y: 3
            width: 18
            height: 18
            radius: 9
            color: "transparent"
            border.color: theme.foreground
            border.width: 2
            rotation: root.car.position * 40
            Rectangle { anchors.centerIn: parent; width: 2; height: 14; color: theme.colors.muted }
            Rectangle { anchors.centerIn: parent; width: 14; height: 2; color: theme.colors.muted }
        }
        // The chain, going up to the hoisting machine.
        Rectangle { x: 8; y: -2; width: 2; height: 6; color: theme.colors.muted }
        // The worm.
        Rectangle {
            x: 20
            y: 8
            width: 24
            height: 8
            radius: 2
            color: "transparent"
            border.color: theme.colors.muted
            Repeater {
                model: 4
                delegate: Rectangle {
                    required property int index
                    x: 3 + index * 5 + (root.car.position * 20) % 5
                    y: 1
                    width: 1
                    height: 6
                    rotation: 25
                    color: theme.colors.muted
                }
            }
        }
        Rectangle {
            x: 37
            y: 1
            width: 22
            height: 22
            radius: 11
            color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
            border.color: theme.foreground
            border.width: 2
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                y: 3
                width: 2
                height: 8
                color: theme.accent
                transformOrigin: Item.Bottom
                rotation: root.shaftTurn
            }
        }
        Text {
            x: 62
            y: 6
            text: Math.round(root.shaftTurn) + "°"
            font.pixelSize: 9
            color: theme.colors.muted
        }
    }

    Repeater {
        model: backend.floors
        delegate: Item {
            id: drum
            required property int index
            readonly property real centre: root.yFor(index * backend.floorHeight)
            readonly property var brushes: root.car.drumBrushes[index] || ({ up: false, down: false })
            readonly property real upNotch: index * backend.floorHeight - root.car.stopLead
            readonly property real downNotch: index * backend.floorHeight + root.car.stopLead
            readonly property int upRelay: backend.hallUpRelays[index]
            readonly property int downRelay: backend.hallDownRelays[index]
            readonly property int carRelay: root.car.carCallRelays[index]

            Label {
                x: 2
                y: drum.centre - 7
                text: (drum.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: 10
                color: theme.colors.muted
            }

            // The drum's face, seen at the brushes: two rings and their notches.
            Rectangle {
                id: face
                x: root.stripLeft
                y: drum.centre - root.stripHeight / 2
                width: root.stripWidth
                height: root.stripHeight
                radius: 2
                clip: true
                color: theme.colors.selection
                Ring {
                    y: 2
                    notchX: root.stripWidth / 2 + (drum.upNotch - root.car.position) * root.surfacePerMetre
                    // The drum is lit where its brush rides: the ring carrying current.
                    live: drum.brushes.up
                }
                Ring {
                    y: face.height / 2 + 1
                    notchX: root.stripWidth / 2 + (drum.downNotch - root.car.position) * root.surfacePerMetre
                    live: drum.brushes.down
                }
            }

            // The brushes, hanging over their rings, let down by the calls.
            Brush {
                x: root.brushX - 3
                y: face.y - (drum.brushes.up ? 2 : 6)
                down: drum.brushes.up
                inNotch: drum.brushes.up && Math.abs(root.car.position - drum.upNotch) < 0.03
            }
            Brush {
                x: root.brushX - 3
                y: face.y + face.height - (drum.brushes.down ? 6 : 2)
                down: drum.brushes.down
                inNotch: drum.brushes.down && Math.abs(root.car.position - drum.downNotch) < 0.03
            }

            Row {
                x: root.width - 46
                y: drum.centre - 6
                spacing: 2
                Contact { label: "U"; shown: drum.upRelay >= 0; lit: drum.upRelay >= 0 && backend.groupPicked[drum.upRelay] === true }
                Contact { label: "C"; shown: true; lit: root.car.relayPicked[drum.carRelay] === true }
                Contact { label: "D"; shown: drum.downRelay >= 0; lit: drum.downRelay >= 0 && backend.groupPicked[drum.downRelay] === true }
            }
        }
    }

    component Ring: Rectangle {
        id: ring
        property real notchX
        property bool live
        x: 2
        width: root.stripWidth - 4
        height: Math.max(3, root.stripHeight / 2 - 3)
        radius: 1
        color: live ? theme.colors.orange : Qt.rgba(theme.colors.orange.r, theme.colors.orange.g, theme.colors.orange.b, 0.35)
        // The insulated notch.
        Rectangle {
            x: ring.notchX - 3 - ring.x
            width: 6
            height: ring.height
            color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
        }
    }

    component Brush: Rectangle {
        property bool down
        property bool inNotch
        width: 6
        height: 8
        radius: 1
        color: inNotch ? theme.colors.red : down ? theme.accent : theme.colors.muted
        Behavior on y { NumberAnimation { duration: 80 } }
    }

    component Contact: Rectangle {
        id: contact
        property string label
        property bool shown
        property bool lit
        width: 12
        height: 11
        opacity: shown ? 1 : 0
        radius: Math.min(2, theme.radius)
        color: lit ? theme.colors.yellow : "transparent"
        border.color: lit ? theme.colors.yellow : theme.colors.muted
        Text {
            anchors.centerIn: parent
            text: contact.label
            font.pixelSize: 7
            font.bold: true
            color: contact.lit ? theme.background : theme.colors.muted
        }
    }
}
