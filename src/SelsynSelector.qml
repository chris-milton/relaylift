import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Westinghouse's floor selector of the early 1960s (Savage, US 3,160,232): a
// self-synchronous receiver motor, driven electrically from a transmitter on
// the machine, moves the synchronous carriage in step with the car. The
// advance carriage rides ahead of it by the lost motion of their coupling,
// run out by its own advance motor. At each floor a floor-stop unit on the
// guide rail carries a lug; with the pawl relay in, the advance carriage's
// pawl catches the lug and holds the carriage at that floor, and as the
// synchronous carriage closes on it, a solenoid unit between the two brings
// the speed pattern down.
Item {
    id: root

    // The car whose selector this is.
    required property var car

    readonly property real topPosition: (backend.floors - 1) * backend.floorHeight
    readonly property real metres: topPosition + backend.floorHeight * 1.15
    readonly property real pixelsPerMetre: (height - 12) / metres
    function yFor(position) { return 6 + (metres - position) * pixelsPerMetre - backend.floorHeight * 0.15 * pixelsPerMetre }

    function picked(name) {
        const relays = root.car.relays
        for (let i = 0; i < relays.length; ++i)
            if (relays[i].name === name)
                return root.car.relayPicked[i] === true
        return false
    }

    readonly property bool pawlOut: picked("UPL") || picked("DPL")
    readonly property real railX: 26
    readonly property real syncX: railX + 14
    readonly property real advanceX: width - 74
    readonly property real gap: Math.abs(root.car.carriage - root.car.position)

    Rectangle {
        x: 12
        width: root.width - 24
        height: root.height
        color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
        border.color: theme.colors.selection
        radius: Math.min(4, theme.radius)
    }

    // The receiver motor at the head of the machine, turning with the car.
    Rectangle {
        x: root.syncX - 4
        y: 2
        width: 20
        height: 20
        radius: 10
        color: "transparent"
        border.color: theme.foreground
        border.width: 2
        Rectangle {
            anchors.centerIn: parent
            width: 2
            height: 16
            color: theme.foreground
            rotation: root.car.position * 40
        }
    }

    // The guide rail with a floor-stop unit at every floor.
    Rectangle {
        x: root.railX
        y: 24
        width: 4
        height: root.height - 30
        color: theme.colors.muted
    }
    Repeater {
        model: backend.floors
        delegate: Item {
            id: unit
            required property int index
            readonly property real level: root.yFor(index * backend.floorHeight)
            readonly property bool caught: root.car.pawlEngaged && root.car.advancerFloor === index
            readonly property bool next: !root.car.pawlEngaged && root.car.advancerFloor === index && root.pawlOut
            readonly property int upRelay: backend.hallUpRelays[index]
            readonly property int downRelay: backend.hallDownRelays[index]
            readonly property int carRelay: root.car.carCallRelays[index]

            Rectangle {
                x: root.railX - 6
                y: unit.level - 4
                width: 16
                height: 8
                radius: 1
                color: unit.caught ? theme.accent : unit.next ? theme.colors.orange : theme.colors.selection
                border.color: theme.colors.muted
            }
            // The lug the pawl catches.
            Rectangle {
                x: root.railX + 10
                y: unit.level - 1
                width: root.advanceX - x
                height: 2
                color: unit.caught ? theme.accent : theme.colors.selection
            }
            Label {
                x: root.railX - 22
                y: unit.level - 8
                text: (unit.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: 10
                color: theme.colors.muted
            }
            Row {
                x: root.width - width - 16
                y: unit.level - 15
                spacing: 2
                Contact { label: "U"; shown: unit.upRelay >= 0; lit: unit.upRelay >= 0 && backend.groupPicked[unit.upRelay] === true }
                Contact { label: "C"; shown: true; lit: root.car.relayPicked[unit.carRelay] === true }
                Contact { label: "D"; shown: unit.downRelay >= 0; lit: unit.downRelay >= 0 && backend.groupPicked[unit.downRelay] === true }
            }
        }
    }

    // The lost-motion link between the two carriages, with the solenoid unit
    // on it: the closer the carriages, the lower the speed pattern.
    Rectangle {
        readonly property real upper: Math.min(root.yFor(root.car.position), root.yFor(root.car.carriage))
        readonly property real lower: Math.max(root.yFor(root.car.position), root.yFor(root.car.carriage))
        x: root.advanceX - 8
        y: upper
        width: 2
        height: lower - upper
        color: theme.colors.muted
    }
    Rectangle {
        visible: root.gap > 0.2
        x: root.advanceX - 13
        y: (root.yFor(root.car.position) + root.yFor(root.car.carriage)) / 2 - 8
        width: 12
        height: 16
        radius: 2
        color: root.car.pawlEngaged
               ? Qt.rgba(theme.colors.orange.r, theme.colors.orange.g, theme.colors.orange.b,
                         0.3 + 0.7 * (1 - Math.min(1, root.gap / root.car.slowdownDistance)))
               : "transparent"
        border.color: theme.colors.orange
    }

    // The synchronous carriage, in step with the car.
    Rectangle {
        objectName: "syncCarriage"
        x: root.syncX
        y: root.yFor(root.car.position) - 4
        width: root.advanceX - root.syncX - 10
        height: 8
        radius: 1
        color: theme.foreground
        Label {
            anchors.left: parent.left
            anchors.leftMargin: 4
            anchors.bottom: parent.top
            text: qsTr("sync")
            font.pixelSize: 9
            color: theme.foreground
        }
    }

    // The advance carriage, with its pawl and the advance motor.
    Rectangle {
        objectName: "advanceCarriage"
        x: root.advanceX
        y: root.yFor(root.car.carriage) - 5
        width: 44
        height: 10
        radius: 2
        color: theme.accent
        Label {
            anchors.centerIn: parent
            text: qsTr("adv")
            font.pixelSize: 9
            font.bold: true
            color: theme.accentForeground
        }
        // The stop pawl, projected toward the rail by its relay.
        Rectangle {
            anchors.right: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: root.pawlOut ? 10 : 3
            height: 4
            color: root.pawlOut ? theme.colors.orange : theme.colors.muted
            Behavior on width { NumberAnimation { duration: 60 } }
        }
        Rectangle {
            anchors.left: parent.right
            anchors.leftMargin: 2
            anchors.verticalCenter: parent.verticalCenter
            width: 6
            height: 6
            radius: 3
            color: root.picked("AM") ? theme.colors.orange : theme.colors.selection
        }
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
