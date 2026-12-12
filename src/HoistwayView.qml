import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3

// The hoistway in elevation: the landings with their hall buttons and
// waiting passengers, and a shaft for each car, with its doors, lanterns and
// counterweight. Clicking a shaft selects that car.
Item {
    id: root

    readonly property real topPosition: (backend.floors - 1) * backend.floorHeight
    // The car's floor sits on the landing line; the space above the top
    // landing is the overhead.
    readonly property real meters: topPosition + backend.floorHeight * 1.15
    readonly property real pixelsPerMeter: (height - 12) / meters
    function yFor(position) { return 6 + (meters - position) * pixelsPerMeter - backend.floorHeight * 0.15 * pixelsPerMeter }

    // The hall buttons shrink to fit a tall building's landings.
    readonly property int buttonSize: Math.max(11, Math.min(18, Math.floor((backend.floorHeight * pixelsPerMeter - 7) / 2)))
    readonly property real shaftsLeft: 64
    readonly property real shaftGap: 6
    readonly property real shaftWidth: Math.max(44, (width - shaftsLeft - 4 - shaftGap * (backend.carCount - 1)) / backend.carCount)

    // Landings
    Repeater {
        model: backend.floors
        delegate: Item {
            id: landing
            required property int index
            readonly property real level: root.yFor(index * backend.floorHeight)
            readonly property int upRelay: backend.hallUpRelays[index]
            readonly property int downRelay: backend.hallDownRelays[index]
            readonly property int waiting: backend.waiting[index] || 0

            Rectangle {
                x: root.shaftsLeft - 4
                y: landing.level
                width: root.width - x
                height: 2
                color: theme.colors.muted
            }
            Label {
                x: 2
                y: landing.level - 20
                text: (landing.index + 1).toLocaleString(Qt.locale(), 'f', 0)
                font.pixelSize: 14
                font.bold: true
            }

            // Hall buttons, lit by their call relays.
            Column {
                x: 36
                y: landing.level - 2 * root.buttonSize - 6
                spacing: 3
                HallButton {
                    objectName: "hallUp" + landing.index
                    opacity: landing.upRelay >= 0 ? 1 : 0
                    enabled: landing.upRelay >= 0
                    glyph: "▲"
                    lit: landing.upRelay >= 0 && backend.groupPicked[landing.upRelay] === true
                    onPressed: backend.hallCall(landing.index, 1)
                }
                HallButton {
                    objectName: "hallDown" + landing.index
                    opacity: landing.downRelay >= 0 ? 1 : 0
                    enabled: landing.downRelay >= 0
                    glyph: "▼"
                    lit: landing.downRelay >= 0 && backend.groupPicked[landing.downRelay] === true
                    onPressed: backend.hallCall(landing.index, -1)
                }
            }

            // People waiting at the landing, one dot each.
            Row {
                x: 2
                y: landing.level - 6
                spacing: 2
                Repeater {
                    model: Math.min(landing.waiting, 8)
                    delegate: Rectangle {
                        width: 3
                        height: 3
                        radius: 1.5
                        color: theme.colors.yellow
                    }
                }
            }
        }
    }

    // A shaft for each car.
    Repeater {
        model: backend.carCount
        delegate: Item {
            id: shaft
            required property int index
            readonly property bool selected: index === backend.selectedCar
            readonly property real position: backend.carPositions[index] || 0
            readonly property real doorOpen: backend.carDoors[index] || 0
            readonly property int lantern: backend.carLanterns[index] || 0
            readonly property int riders: backend.carPassengers[index] || 0
            x: root.shaftsLeft + index * (root.shaftWidth + root.shaftGap)
            width: root.shaftWidth
            height: root.height

            Rectangle {
                anchors.fill: parent
                color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
                border.color: shaft.selected ? theme.accent : theme.colors.selection
                radius: Math.min(4, theme.radius)
            }
            MouseArea {
                anchors.fill: parent
                onClicked: backend.selectCar(shaft.index)
            }

            // The sills, so the car can be seen to stand level or not.
            Repeater {
                model: backend.floors
                delegate: Rectangle {
                    required property int index
                    x: 1
                    y: root.yFor(index * backend.floorHeight)
                    width: shaft.width - 12
                    height: 1
                    color: theme.colors.selection
                }
            }

            // Hall lanterns over this car's door at the landing it stands at.
            Repeater {
                model: backend.floors
                delegate: Row {
                    required property int index
                    // The lantern at the floor the car is stopping at (or
                    // standing at), lit from the selector as the car slows.
                    readonly property bool here: index === (backend.carIndicators[shaft.index] || 0)
                    x: 4
                    y: root.yFor(index * backend.floorHeight) - backend.floorHeight * root.pixelsPerMeter * 0.72 - 12
                    spacing: 2
                    Text {
                        text: "▲"
                        font.pixelSize: 8
                        color: parent.here && shaft.lantern > 0 ? theme.colors.green : theme.colors.selection
                    }
                    Text {
                        text: "▼"
                        font.pixelSize: 8
                        color: parent.here && shaft.lantern < 0 ? theme.colors.red : theme.colors.selection
                    }
                }
            }

            // Counterweight, traveling the other way.
            Rectangle {
                x: shaft.width - 9
                width: 6
                height: backend.floorHeight * root.pixelsPerMeter * 0.45
                y: root.yFor(root.topPosition - shaft.position) - height
                color: theme.colors.muted
                radius: 1
            }
            // Hoist ropes from the overhead to the car.
            Rectangle {
                x: (shaft.width - 12) / 2
                width: 2
                height: Math.max(0, car.y)
                color: theme.colors.muted
            }

            Rectangle {
                id: car
                objectName: "car" + shaft.index
                x: 3
                width: shaft.width - 15
                height: backend.floorHeight * root.pixelsPerMeter * 0.72
                y: root.yFor(shaft.position) - height
                color: theme.colors.lighter_background || theme.colors.selection
                border.color: shaft.selected ? theme.accent : theme.foreground
                radius: Math.min(2, theme.radius)

                Rectangle {
                    anchors.fill: parent
                    anchors.margins: 3
                    color: Qt.rgba(theme.colors.yellow.r, theme.colors.yellow.g, theme.colors.yellow.b, 0.35)

                    // Riders, one dot each.
                    Flow {
                        anchors.centerIn: parent
                        width: parent.width - 8
                        spacing: 2
                        Repeater {
                            model: Math.min(shaft.riders, 20)
                            delegate: Rectangle {
                                width: 3
                                height: 3
                                radius: 1.5
                                color: theme.foreground
                            }
                        }
                    }
                    Rectangle {
                        width: parent.width / 2 * (1 - shaft.doorOpen)
                        height: parent.height
                        color: theme.colors.muted
                        border.color: theme.colors.selection
                    }
                    Rectangle {
                        x: parent.width - width
                        width: parent.width / 2 * (1 - shaft.doorOpen)
                        height: parent.height
                        color: theme.colors.muted
                        border.color: theme.colors.selection
                    }
                }
                Label {
                    visible: backend.carCount > 1
                    anchors.centerIn: parent
                    text: shaft.index === 0 ? "A" : "B"
                    font.pixelSize: 11
                    font.bold: true
                    color: shaft.selected ? theme.accent : theme.foreground
                }
            }
        }
    }

    component HallButton: Rectangle {
        id: button
        property string glyph
        property bool lit
        signal pressed()
        width: root.buttonSize
        height: root.buttonSize
        radius: root.buttonSize / 2
        color: lit ? theme.colors.yellow : "transparent"
        border.color: lit ? theme.colors.yellow : theme.colors.muted
        Text {
            anchors.centerIn: parent
            text: button.glyph
            font.pixelSize: root.buttonSize > 14 ? 9 : 7
            color: button.lit ? theme.background : theme.foreground
        }
        MouseArea {
            anchors.fill: parent
            enabled: button.enabled
            cursorShape: Qt.PointingHandCursor
            onClicked: button.pressed()
        }
    }
}
