import QtQuick
import Halo

Item {
    id: root

    property real hue: 0.55       // [0, 1]
    property real saturation: 0.8 // [0, 1]
    property real value: 1.0      // [0, 1]
    property bool interactive: true

    signal colorPicked(color c)

    implicitWidth: 168
    implicitHeight: 168

    readonly property real wheelSize: Math.min(width, height)
    readonly property real centerX: width / 2
    readonly property real centerY: height / 2
    readonly property real radius: Math.max(20, wheelSize / 2 - 6)

    function pickFromPoint(px, py) {
        const dx = px - root.centerX
        const dy = py - root.centerY
        const dist = Math.sqrt(dx * dx + dy * dy)
        const clampedSat = Math.min(1.0, dist / root.radius)
        let angle = Math.atan2(dy, dx) / (2 * Math.PI)
        if (angle < 0) {
            angle += 1.0
        }
        root.hue = angle
        root.saturation = clampedSat
        root.colorPicked(Qt.hsva(root.hue, root.saturation, root.value, 1.0))
    }

    function nudge(dh, ds) {
        if (!root.enabled || !root.interactive) {
            return
        }
        let nextH = (root.hue + dh) % 1.0
        if (nextH < 0) {
            nextH += 1.0
        }
        const nextS = Math.max(0.0, Math.min(1.0, root.saturation + ds))
        root.hue = nextH
        root.saturation = nextS
        root.colorPicked(Qt.hsva(root.hue, root.saturation, root.value, 1.0))
    }

    onValueChanged: wheelCanvas.requestPaint()
    onWidthChanged: wheelCanvas.requestPaint()
    onHeightChanged: wheelCanvas.requestPaint()

    Canvas {
        id: wheelCanvas
        anchors.fill: parent
        opacity: root.enabled ? 1.0 : 0.35

        onPaint: {
            const ctx = getContext("2d")
            ctx.reset()
            const cx = root.centerX
            const cy = root.centerY
            const r = root.radius

            // Hue sweep via thin radial wedges (smooth at every DPI scale)
            const steps = 180
            const stepAngle = (Math.PI * 2) / steps
            for (let i = 0; i < steps; ++i) {
                const a0 = i * stepAngle
                const a1 = a0 + stepAngle + 0.015
                const hDeg = (i / steps) * 360
                const col = Qt.hsva(hDeg / 360, 1.0, root.value, 1.0)
                ctx.beginPath()
                ctx.moveTo(cx, cy)
                ctx.arc(cx, cy, r, a0, a1)
                ctx.closePath()
                ctx.fillStyle = col
                ctx.fill()
            }

            // Radial saturation gradient (center white*value -> edge transparent)
            const grad = ctx.createRadialGradient(cx, cy, 0, cx, cy, r)
            const vByte = Math.round(root.value * 255)
            grad.addColorStop(0, "rgba(" + vByte + "," + vByte + "," + vByte + ",1)")
            grad.addColorStop(1, "rgba(" + vByte + "," + vByte + "," + vByte + ",0)")
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, Math.PI * 2)
            ctx.closePath()
            ctx.fillStyle = grad
            ctx.fill()

            // Crisp outer border ring
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, Math.PI * 2)
            ctx.lineWidth = 1.5
            ctx.strokeStyle = Theme.borderHighlight
            ctx.stroke()
        }

        Component.onCompleted: requestPaint()
    }

    // Immediate draggable handle (no rubbery delay)
    Rectangle {
        id: handle
        width: 16
        height: 16
        radius: 8
        x: root.centerX + Math.cos(root.hue * Math.PI * 2) * (root.saturation * root.radius) - width / 2
        y: root.centerY + Math.sin(root.hue * Math.PI * 2) * (root.saturation * root.radius) - height / 2
        color: Qt.hsva(root.hue, root.saturation, root.value, 1.0)
        border.width: wheelMouse.activeFocus ? 3 : 2
        border.color: wheelMouse.activeFocus ? Theme.focusRing : Theme.white
        opacity: root.enabled ? 1.0 : 0.4
    }

    MouseArea {
        id: wheelMouse
        anchors.fill: parent
        enabled: root.enabled && root.interactive
        activeFocusOnTab: true
        cursorShape: enabled ? Qt.CrossCursor : Qt.ArrowCursor

        Accessible.role: Accessible.Slider
        Accessible.name: "Colour wheel. Use arrow keys to adjust hue and saturation."

        onPressed: function(mouse) {
            forceActiveFocus()
            root.pickFromPoint(mouse.x, mouse.y)
        }
        onPositionChanged: function(mouse) {
            if (pressed) {
                root.pickFromPoint(mouse.x, mouse.y)
            }
        }

        Keys.onLeftPressed: root.nudge(-0.03, 0)
        Keys.onRightPressed: root.nudge(0.03, 0)
        Keys.onUpPressed: root.nudge(0, 0.06)
        Keys.onDownPressed: root.nudge(0, -0.06)
    }
}
