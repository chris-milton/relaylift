import QtQuick
import QtQuick.Controls
import QtQuick.Controls.FluentWinUI3

// A moving-coil panel meter: a needle over a 100° scale.
Item {
    id: meter
    property real value
    property real minimum: 0
    property real maximum: 1
    property string label
    property string reading

    implicitWidth: 118
    implicitHeight: 104

    readonly property real fraction: Math.max(0, Math.min(1, (value - minimum) / (maximum - minimum)))

    Rectangle {
        anchors.fill: parent
        radius: Math.min(6, theme.radius)
        color: theme.colors.darker_background || Qt.darker(theme.background, 1.3)
        border.color: theme.colors.selection
    }

    Canvas {
        id: scale
        anchors.fill: parent
        property color tick: theme.colors.muted
        onTickChanged: requestPaint()
        onWidthChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const cx = width / 2, cy = height - 26, r = Math.min(width / 2 - 12, cy - 8)
            ctx.strokeStyle = tick
            ctx.lineWidth = 1.5
            ctx.beginPath()
            ctx.arc(cx, cy, r, (-90 - 50) * Math.PI / 180, (-90 + 50) * Math.PI / 180)
            ctx.stroke()
            for (let i = 0; i <= 10; ++i) {
                const a = (-90 - 50 + i * 10) * Math.PI / 180
                const inner = i % 5 === 0 ? r - 8 : r - 4
                ctx.beginPath()
                ctx.moveTo(cx + Math.cos(a) * inner, cy + Math.sin(a) * inner)
                ctx.lineTo(cx + Math.cos(a) * r, cy + Math.sin(a) * r)
                ctx.stroke()
            }
        }
    }

    Rectangle {
        id: needle
        readonly property real length: Math.min(meter.width / 2 - 14, meter.height - 40)
        x: meter.width / 2 - 1
        y: meter.height - 26 - length
        width: 2
        height: length
        color: theme.accent
        transformOrigin: Item.Bottom
        rotation: -50 + meter.fraction * 100
        Behavior on rotation { SmoothedAnimation { velocity: 300 } }
    }
    Rectangle {
        x: meter.width / 2 - 4
        y: meter.height - 30
        width: 8
        height: 8
        radius: 4
        color: theme.foreground
    }

    Label {
        x: 6
        y: 4
        width: meter.width - 12
        text: meter.label
        elide: Text.ElideRight
        font.pixelSize: 10
        color: theme.colors.muted
    }
    Label {
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 4
        text: meter.reading
        font.pixelSize: 12
        font.bold: true
        color: theme.foreground
    }
}
