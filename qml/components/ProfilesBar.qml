import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Halo

GlassCard {
    id: root

    property var profiles: []
    property string profileError: ""
    property bool interactive: true

    signal saveRequested(string name)
    signal loadRequested(string name)
    signal renameRequested(string oldName, string newName)
    signal deleteRequested(string name)
    signal clearErrorRequested()

    property string selectedProfileName: ""
    property bool confirmDeleteOpen: false
    property bool renameDialogOpen: false
    property string pendingRenameText: ""

    implicitHeight: layout.implicitHeight + Theme.s2 + Theme.s1

    ColumnLayout {
        id: layout
        anchors.fill: parent
        anchors.leftMargin: Theme.s2
        anchors.rightMargin: Theme.s2
        anchors.topMargin: Theme.s1 + 4
        anchors.bottomMargin: Theme.s1 + 4
        spacing: Theme.s1

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s1

            Text {
                text: "PROFILES"
                font.pixelSize: Theme.tXs
                font.weight: Font.DemiBold
                font.letterSpacing: 1.2
                color: Theme.textLabel
            }

            Rectangle {
                visible: root.profiles && root.profiles.length > 0
                radius: Theme.rPill
                color: Theme.raised
                border.width: 1
                border.color: Theme.borderSubtle
                implicitWidth: profileCountText.implicitWidth + 12
                implicitHeight: 18

                Text {
                    id: profileCountText
                    anchors.centerIn: parent
                    text: root.profiles ? String(root.profiles.length) : "0"
                    font.pixelSize: 10
                    font.weight: Font.DemiBold
                    color: Theme.textMuted
                }
            }

            ScrollView {
                Layout.fillWidth: true
                Layout.preferredHeight: 30
                ScrollBar.vertical.policy: ScrollBar.AlwaysOff
                ScrollBar.horizontal.policy: ScrollBar.AsNeeded
                clip: true

                Row {
                    spacing: Theme.s1

                    Text {
                        visible: !root.profiles || root.profiles.length === 0
                        text: "No saved profiles yet"
                        font.pixelSize: Theme.tXs
                        // keep vertical alignment with chips
                        color: Theme.textMuted
                        height: 28
                        verticalAlignment: Text.AlignVCenter
                    }

                    Repeater {
                        model: root.profiles
                        PillButton {
                            required property var modelData
                            compact: true
                            active: root.selectedProfileName === modelData.name
                            text: modelData.name
                            Accessible.name: "Load profile " + modelData.name
                            onClicked: {
                                root.selectedProfileName = modelData.name
                                root.confirmDeleteOpen = false
                                root.renameDialogOpen = false
                                root.loadRequested(modelData.name)
                            }
                        }
                    }
                }
            }

            // New profile input + Save
            TextField {
                id: nameInput
                Layout.preferredWidth: 136
                Layout.preferredHeight: 28
                placeholderText: "Profile name"
                placeholderTextColor: Theme.textMuted
                font.pixelSize: Theme.tXs
                color: Theme.textPrimary
                selectByMouse: true
                enabled: root.interactive
                Accessible.name: "New profile name"
                leftPadding: Theme.s1
                rightPadding: Theme.s1

                background: Rectangle {
                    radius: Theme.rPill
                    color: Theme.surfaceSunken
                    border.width: nameInput.activeFocus ? 2 : 1
                    border.color: nameInput.activeFocus ? Theme.focusRing : Theme.border
                }

                onTextChanged: root.clearErrorRequested()
                onAccepted: {
                    if (root.saveRequested) {
                        root.saveRequested(nameInput.text)
                    }
                }
            }

            PillButton {
                compact: true
                enabled: root.interactive
                text: "Save"
                Accessible.name: "Save current lighting as a profile"
                onClicked: {
                    root.saveRequested(nameInput.text)
                    if (root.profileError === "" && nameInput.text.trim().length > 0) {
                        root.selectedProfileName = nameInput.text.trim()
                        nameInput.text = ""
                    }
                }
            }

            PillButton {
                compact: true
                enabled: root.interactive && root.selectedProfileName.length > 0
                text: "Rename"
                Accessible.name: "Rename selected profile"
                onClicked: {
                    root.confirmDeleteOpen = false
                    root.pendingRenameText = root.selectedProfileName
                    renameInput.text = root.selectedProfileName
                    root.renameDialogOpen = !root.renameDialogOpen
                }
            }

            PillButton {
                compact: true
                enabled: root.interactive && root.selectedProfileName.length > 0
                activeColor: Theme.statusError
                active: root.confirmDeleteOpen
                text: "Delete"
                Accessible.name: "Delete selected profile"
                onClicked: {
                    root.renameDialogOpen = false
                    root.confirmDeleteOpen = !root.confirmDeleteOpen
                }
            }
        }

        // Inline rename bar
        RowLayout {
            visible: root.renameDialogOpen
            Layout.fillWidth: true
            spacing: Theme.s1

            Text {
                text: "Rename '" + root.selectedProfileName + "' to:"
                font.pixelSize: Theme.tXs
                color: Theme.textMuted
            }

            TextField {
                id: renameInput
                Layout.preferredWidth: 168
                Layout.preferredHeight: 28
                font.pixelSize: Theme.tXs
                color: Theme.textPrimary
                selectByMouse: true
                leftPadding: Theme.s1
                rightPadding: Theme.s1
                background: Rectangle {
                    radius: Theme.rPill
                    color: Theme.surfaceSunken
                    border.width: renameInput.activeFocus ? 2 : 1
                    border.color: renameInput.activeFocus ? Theme.focusRing : Theme.border
                }
                onAccepted: renameApplyBtn.clicked()
            }

            PillButton {
                id: renameApplyBtn
                compact: true
                active: true
                text: "Apply"
                onClicked: {
                    const oldName = root.selectedProfileName
                    const nextName = renameInput.text.trim()
                    root.renameRequested(oldName, nextName)
                    if (root.profileError === "" && nextName.length > 0) {
                        root.selectedProfileName = nextName
                        root.renameDialogOpen = false
                    }
                }
            }

            PillButton {
                compact: true
                text: "Cancel"
                onClicked: root.renameDialogOpen = false
            }

            Item { Layout.fillWidth: true }
        }

        // Inline delete confirm bar
        RowLayout {
            visible: root.confirmDeleteOpen
            Layout.fillWidth: true
            spacing: Theme.s1

            Text {
                text: "Delete profile '" + root.selectedProfileName + "'?"
                font.pixelSize: Theme.tXs
                color: Theme.statusError
                font.weight: Font.Medium
            }

            PillButton {
                compact: true
                active: true
                activeColor: Theme.statusError
                text: "Confirm delete"
                onClicked: {
                    root.deleteRequested(root.selectedProfileName)
                    if (root.profileError === "") {
                        root.selectedProfileName = ""
                        root.confirmDeleteOpen = false
                    }
                }
            }

            PillButton {
                compact: true
                text: "Cancel"
                onClicked: root.confirmDeleteOpen = false
            }

            Item { Layout.fillWidth: true }
        }

        // Inline validation error message
        Text {
            visible: root.profileError.length > 0
            Layout.fillWidth: true
            text: root.profileError
            font.pixelSize: Theme.tXs
            color: Theme.statusError
            wrapMode: Text.WordWrap
        }
    }
}
