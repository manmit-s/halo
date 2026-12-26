import QtQuick
import Halo

// Soft multi-stop aurora wash rendered behind the glass cards.
// Repaints only when the size or the active accent colour changes.
Item {
    id: root

    property bool active: true
    property real intensity: 1.0

    clip: true

    Canvas {
        id: canvas
        anchors.fill: parent
        opacity: root.active ? (0.92 * root.intensity) : 0.42

        Behavior on opacity {
            NumberAnimation { duration: Theme.animSlow; easing.type: Easing.OutCubic }
        }

        function paintGlow(ctx, cx, cy, radius, color, alpha) {
            const g = ctx.createRadialGradient(cx, cy, 0, cx, cy, radius)
            g.addColorStop(0.0, Qt.rgba(color.r, color.g, color.b, alpha))
            g.addColorStop(0.45, Qt.rgba(color.r, color.g, color.b, alpha * 0.42))
            g.addColorStop(1.0, Qt.rgba(color.r, color.g, color.b, 0.0))
            ctx.fillStyle = g
            ctx.fillRect(cx - radius, cy - radius, radius * 2, radius * 2)
        }

        property color accentWatch: Theme.accent
        onAccentWatchChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        Component.onCompleted: requestPaint()

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const w = width
            const h = height
            if (w <= 0 || h <= 0) {
                return
            }

            // Primary accent bloom bleeding in from the top-left
            paintGlow(ctx, w * 0.10, -h * 0.02, w * 0.62, Theme.accent, 0.24)
            // Violet counter-bloom on the upper right
            paintGlow(ctx, w * 0.92, h * 0.14, w * 0.48, Qt.color("#7B2CFF"), 0.13)
            // Cool cyan pool near the lower left
            paintGlow(ctx, w * 0.18, h * 1.02, w * 0.56, Qt.color("#00E5FF"), 0.085)
            // Whisper of magenta on the lower right for depth
            paintGlow(ctx, w * 0.98, h * 0.92, w * 0.42, Qt.color("#FF00A8"), 0.06)
        }
    }

    // Subtle bottom vignette keeps footer cards grounded
    Rectangle {
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: parent.height * 0.34
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.transparent }
            GradientStop { position: 1.0; color: Qt.rgba(0, 0, 0, 0.34) }
        }
    }
}
