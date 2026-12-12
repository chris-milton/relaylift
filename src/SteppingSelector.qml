import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3

// The all-relay car's selector is a stepping switch on the controller: a
// bank of contacts, one for every landing, and a wiper on a ratchet that two
// magnets notch a landing up or down. Notching vanes in the hoistway, one for
// each landing each way and all alike, work it as the car-top switch meets
// them; at each landing a leveling vane stops the car level. Nothing tells
// the controller which landing a vane belongs to: the stepper is put right
// only by the reset switches at the top and bottom landings. Each landing's
// floor, stop and lantern relays are drawn level with it beside the
// hoistway; the landing the stepper names is the one marked.
Item {
    id: root

    // The car whose selector this is.
    required property var car

    // The stepping switch above, the hoistway below.
    readonly property int stepperHeight: 172
    readonly property real rowsTop: stepperHeight + 8
    readonly property real topPosition: (backend.floors - 1) * backend.floorHeight
    readonly property real meters: topPosition + backend.floorHeight * 1.15
    readonly property real pixelsPerMeter: (height - rowsTop - 12) / meters
    function yFor(position) {
        return rowsTop + 6 + (meters - position) * pixelsPerMeter - backend.floorHeight * 0.15 * pixelsPerMeter
    }

    function indexOf(name) {
        const relays = root.car.relays
        for (let i = 0; i < relays.length; ++i)
            if (relays[i].name === name)
                return i
        return -1
    }
    function picked(name) {
        const i = indexOf(name)
        return i >= 0 && root.car.relayPicked[i] === true
    }

    readonly property int direction: picked("U") ? 1 : picked("D") ? -1 : 0
    readonly property real wallX: 22
    readonly property real cardsX: 44
    readonly property int cardWidth: 30
    readonly property int cardHeight: Math.max(18, Math.min(30, Math.floor(backend.floorHeight * pixelsPerMeter) - 3))
    readonly property var headings: ["FL", "US", "DS", "UL", "DL"]

    // The stepping switch.
    Rectangle {
        x: 4
        width: root.width - 8
        height: root.stepperHeight
        color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
        border.color: theme.colors.selection
        radius: Math.min(4, theme.radius)
    }
    Item {
        id: stepper
        objectName: "stepper"
        x: 4
        width: root.width - 8
        height: root.stepperHeight

        readonly property real cx: width / 2
        readonly property real cy: 78
        readonly property real radius: 54
        readonly property int count: backend.floors
        // The bank's contacts run clockwise over the top, from the first
        // landing at the lower left to the top landing at the lower right.
        function angle(i) { return count > 1 ? 210 - i * 240 / (count - 1) : 90 }

        Repeater {
            model: stepper.count
            delegate: Item {
                id: contact
                required property int index
                readonly property real rad: stepper.angle(index) * Math.PI / 180
                readonly property bool engaged: index === root.car.advancerFloor
                Rectangle {
                    x: stepper.cx + stepper.radius * Math.cos(contact.rad) - width / 2
                    y: stepper.cy - stepper.radius * Math.sin(contact.rad) - height / 2
                    width: 7
                    height: 4
                    radius: 1
                    rotation: -stepper.angle(contact.index)
                    color: contact.engaged ? theme.colors.yellow : theme.colors.muted
                }
                Label {
                    x: stepper.cx + (stepper.radius + 12) * Math.cos(contact.rad) - width / 2
                    y: stepper.cy - (stepper.radius + 12) * Math.sin(contact.rad) - height / 2
                    text: (contact.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                    font.pixelSize: 9
                    font.bold: contact.engaged
                    color: contact.engaged ? theme.accent : theme.colors.muted
                }
            }
        }

        // The ratchet wheel, turning with the wipers.
        Item {
            x: stepper.cx - 13
            y: stepper.cy - 13
            width: 26
            height: 26
            rotation: wiper.rotation
            Repeater {
                model: 16
                delegate: Rectangle {
                    required property int index
                    x: 13 - 1.5
                    y: 0
                    width: 3
                    height: 13
                    transformOrigin: Item.Bottom
                    rotation: index * 360 / 16
                    color: theme.colors.muted
                }
            }
            Rectangle {
                anchors.centerIn: parent
                width: 18
                height: 18
                radius: 9
                color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
                border.color: theme.colors.muted
            }
        }
        // The wiper, on the engaged contact.
        Rectangle {
            id: wiper
            objectName: "wiper"
            x: stepper.cx - 1.5
            y: stepper.cy - (stepper.radius - 3)
            width: 3
            height: stepper.radius - 3
            transformOrigin: Item.Bottom
            rotation: 90 - stepper.angle(root.car.advancerFloor)
            color: theme.foreground
            Behavior on rotation { NumberAnimation { duration: 40 } }
        }
        Rectangle {
            x: stepper.cx - 4
            y: stepper.cy - 4
            width: 8
            height: 8
            radius: 4
            color: theme.foreground
        }

        // The notching magnets under the ratchet, each with its pawl.
        Repeater {
            model: [{ name: "SNU", side: -1 }, { name: "SND", side: 1 }]
            delegate: Item {
                id: magnet
                required property var modelData
                readonly property int relay: root.indexOf(modelData.name)
                readonly property bool pulled: relay >= 0 && root.car.relayPicked[relay] === true
                Rectangle {
                    x: stepper.cx + magnet.modelData.side * 9 - 1
                    y: stepper.cy + 12 - (magnet.pulled ? 3 : 0)
                    width: 2
                    height: 14
                    rotation: magnet.modelData.side * -25
                    color: magnet.pulled ? theme.accent : theme.colors.muted
                }
                Card {
                    relay: magnet.relay
                    x: magnet.modelData.side < 0 ? stepper.cx - 36 : stepper.cx + 6
                    y: stepper.cy + 24
                    width: 30
                    height: 30
                }
            }
        }

        // The reset switches' relays, which drive the stepper home at the
        // top and bottom landings, and the homing relay, which sends the car
        // down to have it reset.
        Row {
            objectName: "stepperRelays"
            anchors.horizontalCenter: parent.horizontalCenter
            y: root.stepperHeight - 36
            spacing: 3
            Repeater {
                model: ["UTR", "DTR", "HR"]
                delegate: Card {
                    required property string modelData
                    relay: root.indexOf(modelData)
                    width: 30
                    height: 30
                }
            }
        }
    }

    // What each column of relays is.
    Row {
        x: root.cardsX
        y: root.rowsTop
        spacing: 2
        Repeater {
            model: root.headings
            delegate: Label {
                required property string modelData
                width: root.cardWidth
                horizontalAlignment: Text.AlignHCenter
                text: modelData
                font.pixelSize: 9
                color: theme.colors.muted
            }
        }
    }

    // The hoistway wall.
    Rectangle {
        x: 4
        y: root.rowsTop - 2
        width: root.width - 8
        height: root.height - y
        color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
        border.color: theme.colors.selection
        radius: Math.min(4, theme.radius)
        z: -1
    }
    Rectangle {
        x: root.wallX
        y: root.yFor(root.topPosition) - 8
        width: 2
        height: root.yFor(0) - y + 8
        color: theme.colors.muted
    }

    Repeater {
        model: backend.floors
        delegate: Item {
            id: landing
            required property int index
            readonly property real level: root.yFor(index * backend.floorHeight)
            readonly property var row: root.car.floorRows[index] || [-1, -1, -1, -1, -1]
            readonly property bool engaged: root.car.advancerFloor === index
            readonly property real out: root.car.slowdownDistance
            // How far the car is below the landing, or above it, and so
            // whether its notching switch is on this landing's vanes.
            readonly property real below: index * backend.floorHeight - root.car.position
            readonly property bool onUpVane: below <= out + root.car.notchingLead && below >= out - root.car.notchingTail
            readonly property bool onDownVane: -below <= out + root.car.notchingLead && -below >= out - root.car.notchingTail
            readonly property bool terminal: index === 0 || index === backend.floors - 1

            Label {
                x: 6
                y: landing.level - height / 2
                text: (landing.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: 10
                font.bold: landing.engaged
                color: landing.engaged ? theme.accent : theme.colors.muted
            }
            // The notching vanes: below the landing for up travel, above it
            // for down, each from a little beyond the slowdown distance to a
            // little within it.
            Rectangle {
                visible: landing.index > 0
                x: root.wallX + 2
                y: root.yFor(landing.index * backend.floorHeight - landing.out + root.car.notchingTail)
                width: 3
                height: Math.max(2, (root.car.notchingLead + root.car.notchingTail) * root.pixelsPerMeter)
                color: landing.onUpVane && root.picked("UV") ? theme.colors.orange : theme.colors.selection
            }
            Rectangle {
                visible: landing.index < backend.floors - 1
                x: root.wallX + 2
                y: root.yFor(landing.index * backend.floorHeight + landing.out + root.car.notchingLead)
                width: 3
                height: Math.max(2, (root.car.notchingLead + root.car.notchingTail) * root.pixelsPerMeter)
                color: landing.onDownVane && root.picked("DV") ? theme.colors.orange : theme.colors.selection
            }
            // The leveling vane at the landing; and at the top and bottom
            // landings, the cam that makes the reset switch.
            Rectangle {
                x: root.wallX + 7
                y: landing.level - 4
                width: 4
                height: 8
                color: Math.abs(landing.below) < backend.floorHeight / 2 && root.picked("DZ") ? theme.colors.green
                                                                                            : theme.colors.selection
            }
            Rectangle {
                visible: landing.terminal
                x: root.wallX + 13
                y: landing.level - 6
                width: 3
                height: 12
                color: root.picked(landing.index === 0 ? "DTR" : "UTR") ? theme.colors.green : theme.colors.selection
            }

            Row {
                objectName: "floorRelays" + landing.index
                x: root.cardsX
                y: landing.level - root.cardHeight / 2
                spacing: 2
                Repeater {
                    model: landing.row
                    delegate: Item {
                        id: slot
                        required property var modelData
                        width: root.cardWidth
                        height: root.cardHeight
                        Card {
                            anchors.fill: parent
                            relay: slot.modelData
                        }
                    }
                }
            }
        }
    }

    // The car top, its notching switch lit on a notching vane and its
    // leveling switches inside the leveling vane.
    Rectangle {
        objectName: "carInductors"
        x: root.wallX + 5
        y: root.yFor(root.car.position) - 5
        width: 12
        height: 10
        radius: 1
        color: theme.foreground
        Rectangle {
            x: -4
            anchors.verticalCenter: parent.verticalCenter
            width: 5
            height: 6
            radius: 1
            color: root.picked("UV") || root.picked("DV") ? theme.colors.orange
                   : root.picked("LU") || root.picked("LD") ? theme.colors.yellow
                   : theme.colors.muted
        }
    }

    // A relay drawn on the selector, by its index in the car's bank; none
    // where the index is -1.
    component Card: RelayCard {
        id: card
        required property int relay
        readonly property var info: relay >= 0 ? root.car.relays[relay] : null
        visible: info !== null
        tiny: true
        name: info ? info.name : ""
        description: info ? win.describe(info.name, info.floor) : ""
        coil: relay >= 0 && root.car.relayCoil[relay] === true
        picked: relay >= 0 && root.car.relayPicked[relay] === true
        forced: relay >= 0 ? (root.car.relayForced[relay] || 0) : 0
        burnt: relay >= 0 && root.car.relayBurnt[relay] === true
        onForce: how => root.car.forceRelay(relay, how)
    }
}
