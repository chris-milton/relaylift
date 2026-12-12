import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3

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
    readonly property real meters: topPosition + backend.floorHeight * 1.15
    readonly property real pixelsPerMeter: (height - 12) / meters
    function yFor(position) { return 6 + (meters - position) * pixelsPerMeter - backend.floorHeight * 0.15 * pixelsPerMeter }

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
        color: Appearance.sunken
        border.color: Appearance.stroke
        radius: Math.min(4, Appearance.cornerRadius)
    }

    // The receiver motor at the head of the machine, turning with the car.
    Rectangle {
        x: root.syncX - 4
        y: 2
        width: 20
        height: 20
        radius: 10
        color: "transparent"
        border.color: Appearance.text
        border.width: 2
        Rectangle {
            anchors.centerIn: parent
            width: 2
            height: 16
            color: Appearance.text
            rotation: root.car.position * 40
        }
    }

    // The guide rail with a floor-stop unit at every floor.
    Rectangle {
        x: root.railX
        y: 24
        width: 4
        height: root.height - 30
        color: Appearance.textSecondary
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
                color: unit.caught ? Appearance.accent : unit.next ? Appearance.orange : Appearance.stroke
                border.color: Appearance.textSecondary
            }
            // The lug the pawl catches.
            Rectangle {
                x: root.railX + 10
                y: unit.level - 1
                width: root.advanceX - x
                height: 2
                color: unit.caught ? Appearance.accent : Appearance.stroke
            }
            Label {
                x: root.railX - 22
                y: unit.level - 8
                text: (unit.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: 10
                color: Appearance.textSecondary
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
        color: Appearance.textSecondary
    }
    Rectangle {
        visible: root.gap > 0.2
        x: root.advanceX - 13
        y: (root.yFor(root.car.position) + root.yFor(root.car.carriage)) / 2 - 8
        width: 12
        height: 16
        radius: 2
        color: root.car.pawlEngaged
               ? Qt.rgba(Appearance.orange.r, Appearance.orange.g, Appearance.orange.b,
                         0.3 + 0.7 * (1 - Math.min(1, root.gap / root.car.slowdownDistance)))
               : "transparent"
        border.color: Appearance.orange
    }

    // The synchronous carriage, in step with the car.
    Rectangle {
        objectName: "syncCarriage"
        x: root.syncX
        y: root.yFor(root.car.position) - 4
        width: root.advanceX - root.syncX - 10
        height: 8
        radius: 1
        color: Appearance.text
        Label {
            anchors.left: parent.left
            anchors.leftMargin: 4
            anchors.bottom: parent.top
            text: "sync"
            font.pixelSize: 9
            color: Appearance.text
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
        color: Appearance.accent
        Label {
            anchors.centerIn: parent
            text: "adv"
            font.pixelSize: 9
            font.bold: true
            color: Appearance.onAccent
        }
        // The stop pawl, projected toward the rail by its relay.
        Rectangle {
            anchors.right: parent.left
            anchors.verticalCenter: parent.verticalCenter
            width: root.pawlOut ? 10 : 3
            height: 4
            color: root.pawlOut ? Appearance.orange : Appearance.textSecondary
            Behavior on width { NumberAnimation { duration: 60 } }
        }
        Rectangle {
            anchors.left: parent.right
            anchors.leftMargin: 2
            anchors.verticalCenter: parent.verticalCenter
            width: 6
            height: 6
            radius: 3
            color: root.picked("AM") ? Appearance.orange : Appearance.stroke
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
        radius: Math.min(2, Appearance.cornerRadius)
        color: lit ? Appearance.yellow : "transparent"
        border.color: lit ? Appearance.yellow : Appearance.textSecondary
        Text {
            anchors.centerIn: parent
            text: contact.label
            font.pixelSize: 7
            font.bold: true
            color: contact.lit ? Appearance.window : Appearance.textSecondary
        }
    }
}
