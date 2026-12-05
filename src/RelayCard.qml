import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

// One relay on the controller panel: its coil, glowing while energised, and
// its armature, pulled in against the pole face while picked up. Between the
// two, the relay is timing: the coil is on and the armature hasn't followed
// yet, or the other way round.
Item {
    id: card
    property string name
    property string description
    property bool coil
    property bool picked
    property bool compact: false

    implicitWidth: compact ? 38 : 50
    implicitHeight: compact ? 40 : 62

    Rectangle {
        anchors.fill: parent
        radius: Math.min(4, theme.radius)
        color: card.picked ? Qt.rgba(theme.accent.r, theme.accent.g, theme.accent.b, 0.14) : "transparent"
        border.color: card.picked ? theme.accent : theme.colors.selection
    }

    // The coil and its pole face.
    Rectangle {
        id: coilShape
        x: 8
        y: 8
        width: card.compact ? 10 : 14
        height: card.compact ? 14 : 24
        radius: 2
        color: card.coil ? theme.colors.orange : "transparent"
        border.color: card.coil ? theme.colors.orange : theme.colors.muted
        Column {
            anchors.centerIn: parent
            spacing: 2
            Repeater {
                model: card.compact ? 3 : 5
                delegate: Rectangle {
                    width: coilShape.width - 4
                    height: 1
                    color: card.coil ? theme.background : theme.colors.muted
                }
            }
        }
    }

    // The armature, hinged at its foot, and the contact it carries.
    Item {
        x: coilShape.x + coilShape.width + 3
        y: coilShape.y
        width: card.width - x - 6
        height: coilShape.height

        Rectangle {
            id: armature
            width: 3
            height: parent.height + 2
            color: card.picked ? theme.accent : theme.foreground
            transformOrigin: Item.Bottom
            rotation: card.picked ? 0 : 22
            Behavior on rotation { NumberAnimation { duration: 40 } }
        }
        // The fixed contact the armature closes onto.
        Rectangle {
            x: parent.width - 6
            y: 1
            width: 5
            height: 5
            radius: 2.5
            color: card.picked ? theme.accent : theme.colors.muted
        }
    }

    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: card.compact ? 1 : 4
        text: card.name
        font.pixelSize: card.compact ? 10 : 12
        font.bold: true
        color: card.picked ? theme.accent : theme.foreground
    }

    HoverHandler { id: hover }
    ToolTip.visible: hover.hovered && card.description !== ""
    ToolTip.delay: 300
    ToolTip.text: card.description
}
