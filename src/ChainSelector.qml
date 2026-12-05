import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// Westinghouse's chain-driven floor selector of the 1930s (after Eames,
// US 2,057,480). Two carriages hang on the ends of a chain over a sprocket:
// the up carriage rises as the down carriage falls, each with fingers on a
// bank of segments, a row for every floor (the down bank is laid out top to
// bottom, since its carriage travels the other way). The chain is notched,
// not driven smoothly: a plate in the hoistway a slowdown distance short of
// each floor trips an inductor switch on the car top, and the selector motor
// steps the carriages on one floor.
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

    readonly property real margin: Math.max(0, (width - 212) / 2)
    readonly property real wallX: margin + 22
    readonly property real upBankX: margin + 52
    readonly property real upStrand: margin + 98
    readonly property real sprocketRadius: 22
    readonly property real downStrand: upStrand + 2 * sprocketRadius
    readonly property real downBankX: downStrand + 22
    readonly property real sprocketY: 4 + sprocketRadius
    // The carriages, in step: the up one at the car's selector floor, the
    // down one as far from the top as the up one is from the bottom.
    readonly property real upY: yFor(root.car.carriage)
    readonly property real downY: yFor(topPosition - root.car.carriage)
    readonly property int heading: picked("U") ? 1 : picked("D") ? -1 : 0
    readonly property bool stopping: picked("Y") || picked("Z")

    Rectangle {
        x: root.margin
        width: 212
        height: root.height
        color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
        border.color: theme.colors.selection
        radius: Math.min(4, theme.radius)
    }

    // The hoistway wall, with an up plate a slowdown distance below each
    // floor and a down plate as far above it.
    Rectangle {
        x: root.wallX
        y: 4
        width: 2
        height: root.height - 8
        color: theme.colors.muted
    }
    Repeater {
        model: backend.floors
        delegate: Item {
            id: plates
            required property int index
            readonly property bool next: root.car.advancerFloor === index
            Rectangle {
                visible: plates.index > 0
                x: root.wallX + 2
                y: root.yFor(plates.index * backend.floorHeight - root.car.slowdownDistance) - 3
                width: 5
                height: 6
                color: plates.next && root.heading > 0 ? theme.colors.orange : theme.colors.selection
            }
            Rectangle {
                visible: plates.index < backend.floors - 1
                x: root.wallX + 2
                y: root.yFor(plates.index * backend.floorHeight + root.car.slowdownDistance) - 3
                width: 5
                height: 6
                color: plates.next && root.heading < 0 ? theme.colors.orange : theme.colors.selection
            }
        }
    }

    // The car top's inductor switches, riding past the plates: NU and ND
    // notch the selector, E slows the car.
    Column {
        objectName: "carTopInductors"
        x: root.wallX + 9
        y: root.yFor(root.car.position) - height / 2
        spacing: 1
        Inductor { label: "NU"; lit: root.picked("NU") }
        Inductor { label: "E"; lit: root.picked("E") }
        Inductor { label: "ND"; lit: root.picked("ND") }
    }

    // The banks of segments: the up carriage's on the left, floors bottom
    // to top; the down carriage's on the right, top to bottom.
    Repeater {
        model: backend.floors
        delegate: Item {
            id: row
            required property int index
            readonly property int upRelay: backend.hallUpRelays[index]
            readonly property int downRelay: backend.hallDownRelays[index]
            readonly property bool carCall: root.car.relayPicked[root.car.carCallRelays[index]] === true
            readonly property bool here: root.car.advancerFloor === index

            Rectangle {
                x: root.upBankX - 2
                y: root.yFor(row.index * backend.floorHeight) - 8
                width: root.upStrand - 14 - x
                height: 16
                radius: 2
                color: row.here && root.stopping && root.heading > 0 ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.25) : "transparent"
                border.color: theme.colors.selection
                Row {
                    x: 2
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Contact { label: "U"; shown: row.upRelay >= 0; lit: row.upRelay >= 0 && backend.groupPicked[row.upRelay] === true }
                    Contact { label: "C"; shown: true; lit: row.carCall }
                }
            }
            Label {
                x: root.margin + 2
                y: root.yFor(row.index * backend.floorHeight) - 7
                text: (row.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: 9
                color: theme.colors.muted
            }

            Rectangle {
                x: root.downStrand + 14
                y: root.yFor(root.topPosition - row.index * backend.floorHeight) - 8
                width: root.downBankX + 30 - x
                height: 16
                radius: 2
                color: row.here && root.stopping && root.heading < 0 ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.25) : "transparent"
                border.color: theme.colors.selection
                Row {
                    anchors.right: parent.right
                    anchors.rightMargin: 2
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Contact { label: "D"; shown: row.downRelay >= 0; lit: row.downRelay >= 0 && backend.groupPicked[row.downRelay] === true }
                    Contact { label: "C"; shown: true; lit: row.carCall }
                }
            }
            Label {
                x: root.downBankX + 33
                y: root.yFor(root.topPosition - row.index * backend.floorHeight) - 7
                text: (row.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: 9
                color: theme.colors.muted
            }
        }
    }

    // The chain's two strands, from the sprocket down to each carriage, its
    // links moving as the selector motor steps it.
    Strand { x: root.upStrand - 1; from: root.sprocketY; to: root.upY; travel: root.car.carriage }
    Strand { x: root.downStrand - 1; from: root.sprocketY; to: root.downY; travel: -root.car.carriage }

    // The sprocket and its selector motor.
    Rectangle {
        x: root.upStrand - 1
        y: root.sprocketY - root.sprocketRadius
        width: 2 * root.sprocketRadius + 2
        height: width
        radius: width / 2
        color: "transparent"
        border.color: theme.foreground
        border.width: 2
        rotation: root.car.carriage * root.pixelsPerMetre / root.sprocketRadius * 57.3
        Repeater {
            model: 3
            delegate: Rectangle {
                required property int index
                anchors.centerIn: parent
                width: 2
                height: parent.height - 4
                color: theme.colors.muted
                rotation: index * 60
            }
        }
    }
    Rectangle {
        objectName: "selectorMotor"
        x: root.upStrand + root.sprocketRadius - 10
        y: root.sprocketY - 9
        width: 22
        height: 18
        radius: Math.min(3, theme.radius)
        color: root.picked("SM") ? theme.colors.orange : theme.colors.darker_background || Qt.darker(theme.background, 1.3)
        border.color: root.picked("SM") ? theme.colors.orange : theme.colors.muted
        Text {
            anchors.centerIn: parent
            text: "SM"
            font.pixelSize: 8
            font.bold: true
            color: root.picked("SM") ? theme.background : theme.colors.muted
        }
    }

    // The carriages, their fingers reaching out to the bank.
    Carriage {
        objectName: "upCarriage"
        x: root.upStrand - 13
        y: root.upY - 6
        label: "▲"
        active: root.heading > 0
        stop: root.picked("Y")
        fingersLeft: true
    }
    Carriage {
        objectName: "downCarriage"
        x: root.downStrand - 13
        y: root.downY - 6
        label: "▼"
        active: root.heading < 0
        stop: root.picked("Z")
        fingersLeft: false
    }

    component Strand: Item {
        id: strand
        property real from
        property real to
        property real travel
        y: from
        width: 3
        height: Math.max(0, to - from)
        clip: true
        Repeater {
            model: Math.ceil(strand.height / 6) + 1
            delegate: Rectangle {
                required property int index
                readonly property real offset: ((strand.travel * root.pixelsPerMetre) % 6 + 6) % 6
                y: index * 6 - offset
                width: 3
                height: 4
                radius: 1
                color: theme.colors.muted
            }
        }
    }

    component Carriage: Rectangle {
        id: carriage
        property string label
        property bool active
        property bool stop
        property bool fingersLeft
        width: 26
        height: 12
        radius: 2
        color: stop ? theme.colors.orange : active ? theme.accent : theme.foreground
        Text {
            anchors.centerIn: parent
            text: carriage.label
            font.pixelSize: 8
            color: theme.background
        }
        // The fingers that bear on the segments.
        Rectangle {
            x: carriage.fingersLeft ? -14 : carriage.width
            anchors.verticalCenter: parent.verticalCenter
            width: 14
            height: 2
            color: carriage.color
        }
    }

    component Inductor: Rectangle {
        id: inductor
        property string label
        property bool lit
        width: 18
        height: 9
        radius: 1
        color: lit ? theme.colors.orange : "transparent"
        border.color: lit ? theme.colors.orange : theme.colors.muted
        Text {
            anchors.centerIn: parent
            text: inductor.label
            font.pixelSize: 6
            font.bold: true
            color: inductor.lit ? theme.background : theme.colors.muted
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
