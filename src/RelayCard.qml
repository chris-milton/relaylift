import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3

// One relay on the controller panel: its coil, glowing while energized, and
// its armature, pulled in against the pole face while picked up. Between the
// two, the relay is timing: the coil is on and the armature hasn't followed
// yet, or the other way round. A click puts a hand on the armature: held in
// against the pole face, or (right click) wedged out, whatever the coil does.
// A coil that has burnt out is drawn charred: energized or not, it no longer
// pulls the armature in.
Item {
    id: card
    property string name
    property string description
    property bool coil
    property bool picked
    property bool compact: false
    property bool tiny: false
    property int forced: 0
    property bool burnt: false
    signal force(int how)

    implicitWidth: tiny ? 30 : compact ? 38 : 50
    implicitHeight: tiny ? 30 : compact ? 40 : 62

    Rectangle {
        anchors.fill: parent
        radius: Math.min(4, Appearance.cornerRadius)
        color: card.picked ? Qt.rgba(Appearance.accent.r, Appearance.accent.g, Appearance.accent.b, 0.14) : "transparent"
        border.color: card.forced !== 0 || card.burnt ? Appearance.red : card.picked ? Appearance.accent : Appearance.stroke
        border.width: card.forced !== 0 || card.burnt ? 2 : 1
    }
    // A hand on the armature: a wedge holding it in, or one keeping it out.
    Rectangle {
        visible: card.forced !== 0
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.margins: 2
        width: card.tiny ? 6 : 8
        height: width
        rotation: 45
        color: Appearance.red
    }

    // The coil and its pole face.
    Rectangle {
        id: coilShape
        x: card.tiny ? 5 : 8
        y: card.tiny ? 4 : 8
        width: card.tiny ? 7 : card.compact ? 10 : 14
        height: card.tiny ? 10 : card.compact ? 14 : 24
        radius: 2
        color: card.burnt ? Qt.darker(Appearance.red, 1.6) : card.coil ? Appearance.orange : "transparent"
        border.color: card.burnt ? Appearance.red : card.coil ? Appearance.orange : Appearance.textSecondary
        Column {
            anchors.centerIn: parent
            spacing: 2
            Repeater {
                model: card.tiny ? 2 : card.compact ? 3 : 5
                delegate: Rectangle {
                    width: coilShape.width - 4
                    height: 1
                    color: card.coil ? Appearance.window : Appearance.textSecondary
                }
            }
        }
    }

    // Burnt out: a cross over the charred coil.
    Text {
        visible: card.burnt
        anchors.centerIn: coilShape
        text: "✕"
        font.pixelSize: card.tiny ? 8 : 11
        font.bold: true
        color: Appearance.red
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
            color: card.picked ? Appearance.accent : Appearance.text
            transformOrigin: Item.Bottom
            rotation: card.picked ? 0 : 22
            Behavior on rotation { NumberAnimation { duration: 40 } }
        }
        // The fixed contact the armature closes onto.
        Rectangle {
            x: parent.width - (card.tiny ? 4 : 6)
            y: 1
            width: card.tiny ? 3 : 5
            height: width
            radius: width / 2
            color: card.picked ? Appearance.accent : Appearance.textSecondary
        }
    }

    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: card.compact || card.tiny ? 1 : 4
        text: card.name
        font.pixelSize: card.tiny ? 8 : card.compact ? 10 : 12
        font.bold: true
        color: card.picked ? Appearance.accent : Appearance.text
    }

    MouseArea {
        id: hand
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        cursorShape: Qt.PointingHandCursor
        onClicked: mouse => {
            const how = mouse.button === Qt.RightButton ? -1 : 1
            card.force(card.forced === how ? 0 : how)
        }
    }
    ToolTip.visible: hand.containsMouse && card.description !== ""
    ToolTip.delay: 300
    ToolTip.text: card.forced > 0 ? card.description + "\n" + "Held in by hand. Click to let go."
                  : card.forced < 0 ? card.description + "\n" + "Wedged out by hand. Right-click to let go."
                  : card.burnt ? card.description + "\n" + "Its coil has burnt out. Repair it from the machine room."
                  : card.description
}
