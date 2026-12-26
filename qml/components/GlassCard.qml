import QtQuick
import Halo

Rectangle {
    id: root
    radius: Theme.rLg
    color: Theme.transparent

    // Layered glass body: subtle top-to-bottom depth gradient
    gradient: Gradient {
        GradientStop { position: 0.0; color: Theme.glassTop }
        GradientStop { position: 1.0; color: Theme.glassBottom }
    }
    border.width: 1
    border.color: Theme.border

    // Soft accent wash bleeding in from the top-left corner
    Rectangle {
        anchors.fill: parent
        anchors.margins: 1
        radius: root.radius - 1
        color: Theme.transparent
        gradient: Gradient {
            GradientStop { position: 0.0; color: Theme.accentTint(0.055) }
            GradientStop { position: 0.45; color: Theme.accentTint(0.0) }
        }
    }

    // Subtle internal top specular edge for layered dark glass look
    Rectangle {
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.radius
        anchors.rightMargin: root.radius
        anchors.topMargin: 1
        height: 1
        color: Theme.glassSheen
    }

    // Bottom inner shadow edge
    Rectangle {
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.leftMargin: root.radius
        anchors.rightMargin: root.radius
        anchors.bottomMargin: 1
        height: 1
        color: Qt.rgba(0, 0, 0, 0.35)
    }
}
