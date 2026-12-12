import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3
import QtQuick.Layouts

// Help > About: the app's name, version and what it is.
Dialog {
    id: about
    objectName: "about"
    required property string appName
    property string description

    title: "About " + appName
    anchors.centerIn: Overlay.overlay
    width: 460
    modal: true
    focus: true
    standardButtons: Dialog.Ok

    ColumnLayout {
        anchors.left: parent.left
        anchors.right: parent.right
        spacing: 6

        Label {
            text: about.appName
            font.pixelSize: 20
            font.weight: Font.DemiBold
        }
        Label {
            text: "Version " + Qt.application.version
            color: Appearance.textSecondary
        }
        Label {
            Layout.fillWidth: true
            Layout.topMargin: 10
            text: about.description
            wrapMode: Text.WordWrap
        }
        Label {
            Layout.fillWidth: true
            Layout.topMargin: 10
            text: "Built with Qt (qt.io), used under the GNU LGPL version 3."
            color: Appearance.textSecondary
            wrapMode: Text.WordWrap
            font.pixelSize: 12
        }
    }
}
