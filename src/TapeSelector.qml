import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3

// Otis's floor selector in the machine room: a scale model of the hoistway. A
// steel tape from the car turns the sheave and the lead screw, which carry the
// car crosshead past a floor bar for every landing. The advancer carriage,
// on its own motor, runs ahead to the next floor the car could still stop at;
// its brushes read that floor bar's call contacts, and the crosshead's cam
// closes the bar's slowdown contact.
Item {
    id: root

    // The car whose selector this is.
    required property var car

    readonly property real topPosition: (backend.floors - 1) * backend.floorHeight
    readonly property real meters: topPosition + backend.floorHeight * 1.15
    readonly property real pixelsPerMeter: (height - 12) / meters
    function yFor(position) { return 6 + (meters - position) * pixelsPerMeter - backend.floorHeight * 0.15 * pixelsPerMeter }

    readonly property int direction: picked("U") ? 1 : picked("D") ? -1 : 0
    readonly property real railLeft: 12
    readonly property real railRight: width - 12
    readonly property real screwX: railLeft + 16
    readonly property real barLeft: screwX + 14
    readonly property real barRight: railRight - 6

    function picked(name) {
        const relays = root.car.relays
        for (let i = 0; i < relays.length; ++i)
            if (relays[i].name === name)
                return root.car.relayPicked[i] === true
        return false
    }

    // The machine's frame
    Rectangle {
        x: root.railLeft
        width: root.railRight - root.railLeft
        height: root.height
        color: Appearance.sunken
        border.color: Appearance.stroke
        radius: Math.min(4, Appearance.cornerRadius)
    }

    // The slowdown band of the floor the advancer stands at: from the bar's
    // slowdown contact to the landing.
    Rectangle {
        visible: root.direction !== 0
        readonly property real from: root.yFor(root.car.advancerFloor * backend.floorHeight - root.direction * root.car.slowdownDistance)
        readonly property real to: root.yFor(root.car.advancerFloor * backend.floorHeight)
        x: root.barLeft
        width: root.barRight - root.barLeft
        y: Math.min(from, to)
        height: Math.abs(to - from)
        color: Qt.rgba(Appearance.accent.r, Appearance.accent.g, Appearance.accent.b, root.picked("SD") ? 0.22 : 0.08)
    }

    // The lead screw, its thread running past as the tape turns it.
    Item {
        x: root.screwX - 4
        y: 18
        width: 8
        height: root.height - 30
        clip: true
        Rectangle { anchors.fill: parent; color: Appearance.stroke }
        Repeater {
            model: Math.max(0, Math.ceil((root.height - 30) / 6) + 2)
            delegate: Rectangle {
                required property int index
                x: -2
                width: 12
                height: 2
                rotation: -25
                color: Appearance.textSecondary
                y: index * 6 - 6 + ((root.car.position * root.pixelsPerMeter * 0.5) % 6 + 6) % 6
            }
        }
    }

    // The tape sheave at the head of the machine.
    Rectangle {
        x: root.screwX - 11
        y: 2
        width: 22
        height: 22
        radius: 11
        color: "transparent"
        border.color: Appearance.text
        border.width: 2
        Rectangle {
            anchors.centerIn: parent
            width: 2
            height: 18
            color: Appearance.text
            rotation: root.car.position * 40
        }
    }

    // Floor bars, one for each landing, with their contacts.
    Repeater {
        model: backend.floors
        delegate: Item {
            id: bar
            required property int index
            readonly property real level: root.yFor(index * backend.floorHeight)
            readonly property bool atAdvancer: index === root.car.advancerFloor
            readonly property int upRelay: backend.hallUpRelays[index]
            readonly property int downRelay: backend.hallDownRelays[index]
            readonly property int carRelay: root.car.carCallRelays[index]

            // The slowdown contacts, a slowdown distance either side.
            Rectangle {
                visible: bar.index > 0
                x: root.barLeft
                y: root.yFor(bar.index * backend.floorHeight - root.car.slowdownDistance) - 1
                width: 8
                height: 2
                color: bar.atAdvancer && root.direction > 0 ? Appearance.accent : Appearance.textSecondary
            }
            Rectangle {
                visible: bar.index < backend.floors - 1
                x: root.barLeft
                y: root.yFor(bar.index * backend.floorHeight + root.car.slowdownDistance) - 1
                width: 8
                height: 2
                color: bar.atAdvancer && root.direction < 0 ? Appearance.accent : Appearance.textSecondary
            }

            Rectangle {
                x: root.barLeft
                y: bar.level - 2
                width: root.barRight - root.barLeft
                height: 4
                color: bar.atAdvancer ? Appearance.text : Appearance.textSecondary
                radius: 1
            }
            Label {
                x: root.barLeft + 2
                y: bar.level - 18
                text: (bar.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: 11
                color: Appearance.textSecondary
            }

            // The call contacts the advancer's brushes sweep: up, car, down.
            Row {
                x: root.barRight - width - 4
                y: bar.level - 15
                spacing: 3
                Contact { label: "U"; shown: bar.upRelay >= 0; lit: bar.upRelay >= 0 && backend.groupPicked[bar.upRelay] === true }
                Contact { label: "C"; shown: true; lit: root.car.relayPicked[bar.carRelay] === true }
                Contact { label: "D"; shown: bar.downRelay >= 0; lit: bar.downRelay >= 0 && backend.groupPicked[bar.downRelay] === true }
            }
        }
    }

    // The car crosshead, carried by the lead screw.
    Rectangle {
        objectName: "crosshead"
        x: root.screwX - 6
        y: root.yFor(root.car.position) - 4
        width: (root.barRight - root.barLeft) * 0.55 + 20
        height: 8
        color: Appearance.text
        radius: 1
        Label {
            anchors.left: parent.right
            anchors.leftMargin: 4
            anchors.verticalCenter: parent.verticalCenter
            text: "car"
            font.pixelSize: 10
            color: Appearance.text
        }
    }

    // The advancer carriage, running ahead on its own motor.
    Rectangle {
        objectName: "advancer"
        readonly property real carriageY: root.yFor(root.car.carriage)
        x: root.barRight - width
        y: carriageY - 5
        width: 54
        height: 10
        color: Appearance.accent
        radius: 2
        Label {
            anchors.centerIn: parent
            text: "adv"
            font.pixelSize: 9
            font.bold: true
            color: Appearance.onAccent
        }
        // The advancer motor's armature turns while AM is in.
        Rectangle {
            anchors.right: parent.left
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
        width: 14
        height: 12
        opacity: shown ? 1 : 0
        radius: Math.min(2, Appearance.cornerRadius)
        color: lit ? Appearance.yellow : "transparent"
        border.color: lit ? Appearance.yellow : Appearance.textSecondary
        Text {
            anchors.centerIn: parent
            text: contact.label
            font.pixelSize: 8
            font.bold: true
            color: contact.lit ? Appearance.window : Appearance.textSecondary
        }
    }
}
