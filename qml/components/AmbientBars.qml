import QtQuick
import Halo

// Tiny animated equaliser used as the ambient "listening" indicator.
Item {
    id: root

    property bool active: false
    property color tint: Theme.statusOk
    property real phase: 0

    implicitWidth: 26
    implicitHeight: 22

    Timer {
        interval: 90
        repeat: true
        running: root.active
        onTriggered: root.phase = (root.phase + 0.42) % (Math.PI * 2)
    }

    Row {
        anchors.centerIn: parent
        spacing: 3

        Repeater {
            model: 4
            Rectangle {
                required property int index
                width: 3.5
                radius: 1.75
                anchors.verticalCenter: parent.verticalCenter
                height: root.active
                    ? 5 + 15 * Math.abs(Math.sin(root.phase + index * 0.85))
                    : (index === 1 || index === 2 ? 8 : 4)
                color: root.active ? root.tint : Theme.textMuted
                opacity: root.active ? 0.95 : 0.45

                Behavior on color {
                    ColorAnimation { duration: Theme.animFast }
                }
                Behavior on height {
                    NumberAnimation { duration: 90; easing.type: Easing.InOutQuad }
                }
            }
        }
    }
}
