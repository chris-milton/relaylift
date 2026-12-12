import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3

// The two-speed AC car has no selector machine: cams on the hoistway wall,
// a slowdown distance short of each floor and at the floor itself, work a
// switch on the car top, and a row of floor relays on the controller remembers
// which floor the car is bound for, notched on by each cam it passes.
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

    readonly property int direction: picked("U") ? 1 : picked("D") ? -1 : 0
    readonly property real wallX: 36
    // Whether the car-top switch's roller is on a cam right now.
    readonly property bool onCam: {
        const s = root.car.slowdownDistance
        for (let f = 0; f < backend.floors; ++f) {
            const y = f * backend.floorHeight
            if (Math.abs(root.car.position - (y - s)) < 0.08 || Math.abs(root.car.position - (y + s)) < 0.08)
                return true
        }
        return false
    }

    Rectangle {
        x: 12
        width: root.width - 24
        height: root.height
        color: Appearance.sunken
        border.color: Appearance.stroke
        radius: Math.min(4, Appearance.cornerRadius)
    }

    // The hoistway wall with its cams.
    Rectangle {
        x: root.wallX
        y: 4
        width: 3
        height: root.height - 8
        color: Appearance.textSecondary
    }
    Repeater {
        model: backend.floors
        delegate: Item {
            id: floorCams
            required property int index
            readonly property real level: root.yFor(index * backend.floorHeight)
            readonly property bool bound: root.car.advancerFloor === index
            readonly property int floorRelay: root.car.floorRelays[index]
            readonly property int upRelay: backend.hallUpRelays[index]
            readonly property int downRelay: backend.hallDownRelays[index]
            readonly property int carRelay: root.car.carCallRelays[index]

            Label {
                x: 16
                y: floorCams.level - 8
                text: (floorCams.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: 10
                color: Appearance.textSecondary
            }
            // The stop cam at the floor.
            Rectangle {
                x: root.wallX + 3
                y: floorCams.level - 3
                width: 8
                height: 6
                color: floorCams.bound ? Appearance.accent : Appearance.textSecondary
            }
            // Slowdown cams, below for up travel and above for down.
            Rectangle {
                visible: floorCams.index > 0
                x: root.wallX + 3
                y: root.yFor(floorCams.index * backend.floorHeight - root.car.slowdownDistance) - 4
                width: 5
                height: 8
                radius: 2
                color: floorCams.bound && root.direction > 0 ? Appearance.orange : Appearance.stroke
            }
            Rectangle {
                visible: floorCams.index < backend.floors - 1
                x: root.wallX + 3
                y: root.yFor(floorCams.index * backend.floorHeight + root.car.slowdownDistance) - 4
                width: 5
                height: 8
                radius: 2
                color: floorCams.bound && root.direction < 0 ? Appearance.orange : Appearance.stroke
            }

            // The floor relay for this floor, and the calls it reads.
            Rectangle {
                x: root.width - 110
                y: floorCams.level - 9
                width: 36
                height: 18
                radius: Math.min(3, Appearance.cornerRadius)
                color: root.car.relayPicked[floorCams.floorRelay] === true ? Qt.rgba(Appearance.accent.r, Appearance.accent.g, Appearance.accent.b, 0.25) : "transparent"
                border.color: root.car.relayPicked[floorCams.floorRelay] === true ? Appearance.accent : Appearance.stroke
                Text {
                    anchors.centerIn: parent
                    text: (floorCams.index + 1) + "FL"
                    font.pixelSize: 9
                    font.bold: true
                    color: root.car.relayPicked[floorCams.floorRelay] === true ? Appearance.accent : Appearance.textSecondary
                }
            }
            Row {
                x: root.width - 68
                y: floorCams.level - 6
                spacing: 2
                Contact { label: "U"; shown: floorCams.upRelay >= 0; lit: floorCams.upRelay >= 0 && backend.groupPicked[floorCams.upRelay] === true }
                Contact { label: "C"; shown: true; lit: root.car.relayPicked[floorCams.carRelay] === true }
                Contact { label: "D"; shown: floorCams.downRelay >= 0; lit: floorCams.downRelay >= 0 && backend.groupPicked[floorCams.downRelay] === true }
            }
        }
    }

    // The car top with its switch, whose roller rides on the cams.
    Item {
        objectName: "carTopSwitch"
        x: root.wallX + 6
        y: root.yFor(root.car.position) - 10
        width: root.width - root.wallX - 130
        height: 20
        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            x: 14
            width: parent.width - 14
            height: 8
            radius: 1
            color: Appearance.text
            Label {
                anchors.centerIn: parent
                text: "car"
                font.pixelSize: 8
                color: Appearance.window
            }
        }
        // The switch arm and its roller.
        Rectangle {
            x: 4
            anchors.verticalCenter: parent.verticalCenter
            width: 14
            height: 2
            color: root.onCam ? Appearance.orange : Appearance.textSecondary
            transformOrigin: Item.Right
            rotation: root.onCam ? -20 : 0
        }
        Rectangle {
            x: 0
            anchors.verticalCenter: parent.verticalCenter
            width: 7
            height: 7
            radius: 3.5
            color: root.onCam ? Appearance.orange : Appearance.textSecondary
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
