import QtQuick
import QtQuick.Controls
import Halo

Button {
    id: root

    property bool active: false
    property color activeColor: Theme.accent
    property bool compact: false

    implicitHeight: compact ? 28 : 34
    implicitWidth: Math.max(compact ? 40 : 60, contentItem.implicitWidth + (compact ? Theme.s2 : Theme.s3))
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus

    Accessible.role: Accessible.Button
    Accessible.name: root.text

    background: Rectangle {
        id: bg
        radius: Theme.rPill

        readonly property bool highlight: root.active && root.enabled
        readonly property color topTone: {
            if (!root.enabled) {
                return Theme.surfaceSunken
            }
            if (highlight) {
                return Theme.withAlpha(root.activeColor, root.down ? 0.38 : (root.hovered ? 0.32 : 0.24))
            }
            if (root.down) {
                return Theme.cardHover
            }
            return root.hovered ? Theme.cardHover : Theme.surfaceSunken
        }
        readonly property color bottomTone: {
            if (!root.enabled) {
                return Theme.surfaceSunken
            }
            if (highlight) {
                return Theme.withAlpha(root.activeColor, root.down ? 0.24 : (root.hovered ? 0.20 : 0.12))
            }
            if (root.down) {
                return Theme.cardHover
            }
            return root.hovered ? Theme.cardHover : Theme.surfaceSunken
        }

        gradient: Gradient {
            GradientStop { position: 0.0; color: bg.topTone }
            GradientStop { position: 1.0; color: bg.bottomTone }
        }

        border.width: root.visualFocus ? 2 : 1
        border.color: {
            if (root.visualFocus) {
                return Theme.focusRing
            }
            if (!root.enabled) {
                return Theme.borderSubtle
            }
            if (highlight) {
                return Theme.withAlpha(root.activeColor, root.hovered ? 0.9 : 0.72)
            }
            return root.hovered ? Theme.borderHighlight : Theme.border
        }

        // Top specular glint
        Rectangle {
            anchors.top: parent.top
            anchors.topMargin: 1
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width * 0.55
            height: 1
            radius: 1
            color: Theme.white
            opacity: root.enabled ? (root.active ? 0.16 : 0.07) : 0.0
        }

        Behavior on border.color {
            ColorAnimation { duration: Theme.animFast }
        }
    }

    contentItem: Text {
        text: root.text
        font.pixelSize: root.compact ? Theme.tXs : Theme.tSm
        font.weight: root.active ? Font.DemiBold : Font.Medium
        color: {
            if (!root.enabled) {
                return Theme.textDisabled
            }
            return root.active ? Theme.textPrimary : (root.hovered ? Theme.textPrimary : Theme.textMuted)
        }
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        elide: Text.ElideRight

        Behavior on color {
            ColorAnimation { duration: Theme.animFast }
        }
    }
}
