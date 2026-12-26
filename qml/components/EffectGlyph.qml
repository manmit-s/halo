import QtQuick
import Halo

// Small hand-drawn glyphs for the four lighting effects (no icon font dependency).
Canvas {
    id: root

    property string kind: "static"
    property color tint: Theme.accent

    implicitWidth: 28
    implicitHeight: 28
    antialiasing: true

    onKindChanged: requestPaint()
    onTintChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    Component.onCompleted: requestPaint()

    function alpha(a) {
        return Qt.rgba(root.tint.r, root.tint.g, root.tint.b, a)
    }

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        const w = width
        const h = height
        const cx = w / 2
        const cy = h / 2
        const r = Math.min(w, h) / 2 - 3
        ctx.lineCap = "round"
        ctx.lineJoin = "round"

        if (root.kind === "static") {
            // Four steady zone bars
            const barW = 4
            const gap = (w - 8 - barW * 4) / 3
            for (let i = 0; i < 4; ++i) {
                const x = 4 + i * (barW + gap)
                ctx.fillStyle = alpha(i === 0 ? 1.0 : 0.72)
                ctx.beginPath()
                ctx.roundedRect(x, cy - 7, barW, 14, 2)
                ctx.fill()
            }
        } else if (root.kind === "breath") {
            // Concentric pulse rings
            ctx.strokeStyle = alpha(0.32)
            ctx.lineWidth = 1.6
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, Math.PI * 2)
            ctx.stroke()

            ctx.strokeStyle = alpha(0.72)
            ctx.lineWidth = 2.0
            ctx.beginPath()
            ctx.arc(cx, cy, r * 0.62, 0, Math.PI * 2)
            ctx.stroke()

            ctx.fillStyle = alpha(1.0)
            ctx.beginPath()
            ctx.arc(cx, cy, r * 0.24, 0, Math.PI * 2)
            ctx.fill()
        } else if (root.kind === "wave") {
            // Two flowing sine ripples
            const drawWave = function(yMid, amp, phaseShift, lineWidth, a) {
                ctx.strokeStyle = alpha(a)
                ctx.lineWidth = lineWidth
                ctx.beginPath()
                for (let x = 3; x <= w - 3; x += 1.5) {
                    const t = (x - 3) / (w - 6)
                    const y = yMid + Math.sin(t * Math.PI * 2 + phaseShift) * amp
                    if (x === 3) {
                        ctx.moveTo(x, y)
                    } else {
                        ctx.lineTo(x, y)
                    }
                }
                ctx.stroke()
            }
            drawWave(cy - 3.5, 3.2, 0, 2.2, 1.0)
            drawWave(cy + 4.0, 3.2, Math.PI, 1.8, 0.55)
        } else {
            // Smooth cycling glow disc
            const grad = ctx.createRadialGradient(cx, cy, 0, cx, cy, r)
            grad.addColorStop(0.0, alpha(1.0))
            grad.addColorStop(0.55, alpha(0.55))
            grad.addColorStop(1.0, alpha(0.0))
            ctx.fillStyle = grad
            ctx.beginPath()
            ctx.arc(cx, cy, r, 0, Math.PI * 2)
            ctx.fill()

            ctx.strokeStyle = alpha(0.38)
            ctx.lineWidth = 1.5
            ctx.beginPath()
            ctx.arc(cx, cy, r * 0.82, 0, Math.PI * 2)
            ctx.stroke()
        }
    }
}
