import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Halo

Window {
    id: root
    width: 1060
    height: 824
    minimumWidth: 900
    minimumHeight: 600
    visible: true
    color: Theme.transparent
    title: "Halo"
    flags: Qt.Window | Qt.FramelessWindowHint

    property bool hexValid: true
    property bool updatingColorFromState: false
    property real currentHue: 0.55
    property real currentSat: 0.85
    property real currentVal: 1.0

    readonly property color currentColor: Qt.hsva(currentHue, currentSat, currentVal, 1.0)

    function showToast(message) {
        toast.message = message
        toast.opacity = 1.0
        toastTimer.restart()
    }

    function copyCurrentHex() {
        const hex = hexField.text.trim().toUpperCase()
        if (!daemonClient.isValidHexColor(hex)) {
            return
        }
        daemonClient.copyToClipboard(hex)
        showToast("Copied " + hex + " to clipboard")
    }

    function presetMatches(preset) {
        const zones = daemonClient.zones
        const colors = preset && preset.colors ? preset.colors : null
        if (!zones || !colors || zones.length < 4 || colors.length < 4) {
            return false
        }
        for (let i = 0; i < 4; ++i) {
            if (String(zones[i]).toUpperCase() !== String(colors[i]).toUpperCase()) {
                return false
            }
        }
        return true
    }

    function applySurprisePalette() {
        if (!daemonClient.daemonRunning) {
            return
        }
        const schemes = [
            [0.0, 0.07, 0.14, 0.22],
            [0.0, 0.04, 0.50, 0.56],
            [0.0, 0.25, 0.50, 0.75],
            [0.0, 0.10, 0.50, 0.64],
            [0.0, 0.33, 0.50, 0.83]
        ]
        const offsets = schemes[Math.floor(Math.random() * schemes.length)]
        const baseHue = Math.random()
        const sat = 0.62 + Math.random() * 0.26
        const val = 0.92 + Math.random() * 0.08
        const palette = []
        for (let i = 0; i < offsets.length; ++i) {
            palette.push(Qt.hsva((baseHue + offsets[i]) % 1.0, sat, val, 1.0).toString().toUpperCase())
        }
        if (!daemonClient.usesColors) {
            daemonClient.setEffect("static")
        }
        daemonClient.setZoneColors(palette)
        showToast("Fresh four-zone palette applied")
    }

    readonly property bool isMaximized: (root.visibility === Window.Maximized)
    readonly property color statusDotColor: {
        if (!daemonClient.daemonRunning) {
            return Theme.statusError
        }
        if (daemonClient.deviceStatus === "connected") {
            return Theme.statusOk
        }
        if (daemonClient.deviceStatus === "permission_denied" || daemonClient.deviceStatus === "error") {
            return Theme.statusError
        }
        if (daemonClient.deviceStatus === "not_found" || daemonClient.deviceStatus === "disconnected") {
            return Theme.statusWarn
        }
        return Theme.statusMuted
    }

    function syncWheelFromActiveZone() {
        const zones = daemonClient.zones
        const idx = Math.max(0, Math.min(3, daemonClient.selectedZone))
        const hex = (zones && zones.length > idx) ? zones[idx] : "#FFFFFF"
        const c = Qt.color(hex)
        updatingColorFromState = true
        if (c.hsvHue >= 0) {
            currentHue = c.hsvHue
        }
        currentSat = c.hsvSaturation
        currentVal = c.hsvValue
        if (hexField.text.toUpperCase() !== hex.toUpperCase() && !hexField.activeFocus) {
            hexField.text = hex.toUpperCase()
        }
        hexValid = true
        updatingColorFromState = false
        Theme.updateAccentFromZones(zones, daemonClient.selectedZone, daemonClient.powerOn, daemonClient.effect)
    }

    function applyColorHex(hex) {
        if (updatingColorFromState) {
            return
        }
        if (daemonClient.syncAllZones) {
            daemonClient.setAllZonesColor(hex)
        } else {
            daemonClient.setZoneColor(daemonClient.selectedZone, hex)
        }
    }

    onClosing: function(close) {
        if (trayController.trayAvailable && daemonClient.minimizeToTray) {
            close.accepted = false
            root.hide()
            if (!daemonClient.trayNoticeShown) {
                trayController.showFirstHideNotice()
                daemonClient.markTrayNoticeShown()
            }
        } else {
            close.accepted = true
            Qt.quit()
        }
    }

    Connections {
        target: daemonClient
        function onStateChanged() { root.syncWheelFromActiveZone() }
        function onSelectedZoneChanged() { root.syncWheelFromActiveZone() }
    }

    Component.onCompleted: {
        syncWheelFromActiveZone()
    }

    // Outer rounded dark glass window frame
    Rectangle {
        id: frame
        anchors.fill: parent
        radius: root.isMaximized ? 0 : Theme.rLg
        color: Theme.baseDeep
        border.width: root.isMaximized ? 0 : 1
        border.color: Theme.border
        clip: true

        // Layered aurora wash tinted by the active zone colour
        AuroraBackdrop {
            anchors.fill: parent
            active: daemonClient.powerOn
        }

        // Faint top highlight line for a crisp glass frame edge
        Rectangle {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.leftMargin: root.isMaximized ? 0 : Theme.rLg
            anchors.rightMargin: root.isMaximized ? 0 : Theme.rLg
            anchors.topMargin: root.isMaximized ? 0 : 1
            height: 1
            color: Qt.rgba(1, 1, 1, 0.10)
        }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: Theme.s2
            spacing: Theme.s1 + 4

            // 1. HEADER (drag handle via startSystemMove)
            GlassCard {
                id: headerBar
                Layout.fillWidth: true
                Layout.preferredHeight: 54

                MouseArea {
                    anchors.fill: parent
                    acceptedButtons: Qt.LeftButton
                    onPressed: {
                        if (!root.isMaximized) {
                            root.startSystemMove()
                        }
                    }
                    onDoubleClicked: {
                        if (root.isMaximized) {
                            root.showNormal()
                        } else {
                            root.showMaximized()
                        }
                    }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.s2
                    anchors.rightMargin: Theme.s1 + 2
                    spacing: Theme.s1 + 2

                    // Brand mark: gradient tile with a halo ring glyph
                    Rectangle {
                        Layout.preferredWidth: 32
                        Layout.preferredHeight: 32
                        radius: 10
                        border.width: 1
                        border.color: Theme.withAlpha(Theme.white, 0.26)
                        gradient: Gradient {
                            GradientStop { position: 0.0; color: Theme.mixColor(Theme.accent, Theme.white, 0.22) }
                            GradientStop { position: 1.0; color: Theme.shiftHue(Theme.accent, 0.07) }
                        }

                        Rectangle {
                            anchors.centerIn: parent
                            width: 16
                            height: 16
                            radius: 8
                            color: Theme.transparent
                            border.width: 2.4
                            border.color: Qt.rgba(9 / 255, 11 / 255, 16 / 255, 0.82)
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: 4.5
                            height: 4.5
                            radius: 2.25
                            color: Qt.rgba(9 / 255, 11 / 255, 16 / 255, 0.82)
                        }
                    }

                    ColumnLayout {
                        spacing: -1
                        Layout.alignment: Qt.AlignVCenter

                        Text {
                            text: "Halo"
                            font.pixelSize: Theme.tXl
                            font.weight: Font.Bold
                            color: Theme.textPrimary
                        }
                        Text {
                            text: "KEYBOARD LIGHTING"
                            font.pixelSize: 9
                            font.weight: Font.DemiBold
                            font.letterSpacing: 1.5
                            color: Theme.textMuted
                            opacity: 0.85
                        }
                    }

                    // Device status pill
                    Rectangle {
                        Layout.leftMargin: Theme.s1
                        radius: Theme.rPill
                        color: Theme.surfaceSunken
                        border.width: 1
                        border.color: {
                            if (daemonClient.daemonRunning && daemonClient.deviceStatus === "connected") {
                                return Theme.withAlpha(Theme.statusOk, 0.38)
                            }
                            if (daemonClient.deviceStatus === "permission_denied" || daemonClient.deviceStatus === "error") {
                                return Theme.errorBorder
                            }
                            return Theme.border
                        }
                        implicitHeight: 28
                        implicitWidth: statusRow.implicitWidth + Theme.s2

                        RowLayout {
                            id: statusRow
                            anchors.centerIn: parent
                            spacing: 7

                            Item {
                                Layout.preferredWidth: 12
                                Layout.preferredHeight: 12
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 12
                                    height: 12
                                    radius: 6
                                    color: root.statusDotColor
                                    opacity: 0.22
                                }
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 7
                                    height: 7
                                    radius: 3.5
                                    color: root.statusDotColor
                                }
                            }
                            Text {
                                text: daemonClient.deviceStatusLabel
                                font.pixelSize: Theme.tXs
                                font.weight: Font.DemiBold
                                color: Theme.textPrimary
                            }
                        }

                        Behavior on border.color { ColorAnimation { duration: Theme.animNormal } }
                    }

                    Text {
                        text: daemonClient.lastAppliedText
                        font.pixelSize: Theme.tXs
                        color: Theme.textMuted
                        Layout.leftMargin: Theme.s1
                        Layout.fillWidth: true
                        elide: Text.ElideRight
                    }

                    PillButton {
                        compact: true
                        enabled: daemonClient.daemonRunning
                        text: "Reapply"
                        Accessible.description: "Re-send the last applied state (useful after Fn+Space changes lights)"
                        onClicked: daemonClient.reapply()
                    }

                    // Prominent Power button
                    Button {
                        id: powerBtn
                        implicitHeight: 34
                        implicitWidth: powerRow.implicitWidth + Theme.s3 + 4
                        enabled: daemonClient.daemonRunning
                        hoverEnabled: true
                        focusPolicy: Qt.StrongFocus
                        Accessible.role: Accessible.Button
                        Accessible.name: daemonClient.powerOn ? "Power on. Click to turn keyboard lights off." : "Power off. Click to turn keyboard lights on."
                        onClicked: daemonClient.setPower(!daemonClient.powerOn)

                        readonly property bool isOn: powerBtn.enabled && daemonClient.powerOn

                        background: Rectangle {
                            radius: Theme.rPill
                            border.width: powerBtn.visualFocus ? 2 : 1
                            border.color: {
                                if (powerBtn.visualFocus) {
                                    return Theme.focusRing
                                }
                                if (!powerBtn.enabled) {
                                    return Theme.borderSubtle
                                }
                                if (powerBtn.isOn) {
                                    return Theme.mixColor(Theme.accent, Theme.white, powerBtn.hovered ? 0.45 : 0.25)
                                }
                                return powerBtn.hovered ? Theme.borderHighlight : Theme.border
                            }
                            gradient: Gradient {
                                GradientStop {
                                    position: 0.0
                                    color: {
                                        if (!powerBtn.enabled) {
                                            return Theme.surfaceSunken
                                        }
                                        if (powerBtn.isOn) {
                                            return Theme.mixColor(Theme.accent, Theme.white, powerBtn.down ? 0.06 : (powerBtn.hovered ? 0.34 : 0.20))
                                        }
                                        return powerBtn.hovered ? Theme.cardHover : Theme.surfaceSunken
                                    }
                                }
                                GradientStop {
                                    position: 1.0
                                    color: {
                                        if (!powerBtn.enabled) {
                                            return Theme.surfaceSunken
                                        }
                                        if (powerBtn.isOn) {
                                            return Theme.mixColor(Theme.accent, Theme.black, powerBtn.down ? 0.16 : 0.04)
                                        }
                                        return powerBtn.hovered ? Theme.cardHover : Theme.surfaceSunken
                                    }
                                }
                            }

                            // Tiny specular glint along the top edge when lit
                            Rectangle {
                                visible: powerBtn.isOn
                                anchors.top: parent.top
                                anchors.topMargin: 1
                                anchors.horizontalCenter: parent.horizontalCenter
                                width: parent.width * 0.5
                                height: 1
                                radius: 1
                                color: Theme.white
                                opacity: 0.35
                            }

                            Behavior on border.color { ColorAnimation { duration: Theme.animFast } }
                        }

                        contentItem: Row {
                            id: powerRow
                            anchors.centerIn: parent
                            spacing: 7

                            Item {
                                width: 10
                                height: 10
                                anchors.verticalCenter: parent.verticalCenter

                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 10
                                    height: 10
                                    radius: 5
                                    color: powerBtn.isOn ? Theme.baseDeep : (powerBtn.enabled ? Theme.textMuted : Theme.textDisabled)
                                    opacity: 0.25
                                }
                                Rectangle {
                                    anchors.centerIn: parent
                                    width: 6
                                    height: 6
                                    radius: 3
                                    color: powerBtn.isOn ? Theme.baseDeep : (powerBtn.enabled ? Theme.textMuted : Theme.textDisabled)
                                }
                            }
                            Text {
                                text: daemonClient.powerOn ? "Power On" : "Power Off"
                                font.pixelSize: Theme.tSm
                                font.weight: Font.Bold
                                color: {
                                    if (!powerBtn.enabled) {
                                        return Theme.textDisabled
                                    }
                                    return powerBtn.isOn ? Theme.baseDeep : Theme.textPrimary
                                }
                                anchors.verticalCenter: parent.verticalCenter
                            }
                        }
                    }

                    // Settings menu button (houses tray option)
                    PillButton {
                        id: settingsBtn
                        compact: true
                        implicitWidth: 30
                        text: "⚙"
                        active: settingsPopup.visible
                        Accessible.name: "Settings menu"
                        onClicked: settingsPopup.visible ? settingsPopup.close() : settingsPopup.open()

                        Popup {
                            id: settingsPopup
                            y: settingsBtn.height + 6
                            x: settingsBtn.width - width
                            width: 248
                            padding: Theme.s1 + 4
                            closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutsideParent

                            background: Rectangle {
                                radius: Theme.rMd
                                color: Theme.popupSurface
                                border.width: 1
                                border.color: Theme.borderHighlight
                                gradient: Gradient {
                                    GradientStop { position: 0.0; color: Theme.glassTop }
                                    GradientStop { position: 1.0; color: Theme.popupSurface }
                                }
                            }

                            contentItem: ColumnLayout {
                                spacing: Theme.s1

                                Text {
                                    text: "SETTINGS"
                                    font.pixelSize: Theme.tXs
                                    font.weight: Font.DemiBold
                                    font.letterSpacing: 1.2
                                    color: Theme.textLabel
                                }

                                CheckBox {
                                    id: trayCheck
                                    Layout.fillWidth: true
                                    enabled: trayController.trayAvailable
                                    checked: daemonClient.minimizeToTray
                                    text: trayController.trayAvailable
                                        ? "Minimize to tray on close"
                                        : "System tray unavailable"
                                    Accessible.name: "Minimize to tray on close"
                                    onToggled: daemonClient.setMinimizeToTray(checked)

                                    indicator: Rectangle {
                                        implicitWidth: 16
                                        implicitHeight: 16
                                        x: trayCheck.leftPadding
                                        y: parent.height / 2 - height / 2
                                        radius: 4
                                        color: trayCheck.checked ? Theme.accentTint(0.28) : Theme.surfaceSunken
                                        border.width: 1
                                        border.color: trayCheck.checked ? Theme.accent : Theme.borderHighlight

                                        Text {
                                            anchors.centerIn: parent
                                            visible: trayCheck.checked
                                            text: "✓"
                                            font.pixelSize: 11
                                            font.weight: Font.Bold
                                            color: Theme.textPrimary
                                        }
                                    }

                                    contentItem: Text {
                                        text: trayCheck.text
                                        font.pixelSize: Theme.tSm
                                        color: trayCheck.enabled ? Theme.textPrimary : Theme.textDisabled
                                        verticalAlignment: Text.AlignVCenter
                                        leftPadding: trayCheck.indicator.width + Theme.s1
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    wrapMode: Text.WordWrap
                                    font.pixelSize: Theme.tXs
                                    color: Theme.textMuted
                                    text: "Quit in the tray closes only this window. The daemon stays running."
                                }
                            }
                        }
                    }

                    // Window controls
                    Row {
                        spacing: 4
                        PillButton {
                            compact: true
                            implicitWidth: 28
                            text: "–"
                            Accessible.name: "Minimize window"
                            onClicked: root.showMinimized()
                        }
                        PillButton {
                            compact: true
                            implicitWidth: 28
                            text: root.isMaximized ? "❐" : "□"
                            Accessible.name: root.isMaximized ? "Restore window" : "Maximize window"
                            onClicked: root.isMaximized ? root.showNormal() : root.showMaximized()
                        }
                        PillButton {
                            compact: true
                            implicitWidth: 28
                            activeColor: Theme.statusError
                            text: "×"
                            Accessible.name: "Close window"
                            onClicked: root.close()
                        }
                    }
                }
            }

            // Actionable error banner when device/daemon is in error state
            Rectangle {
                visible: daemonClient.hasErrorStatus || daemonClient.lastError.length > 0
                Layout.fillWidth: true
                implicitHeight: errText.implicitHeight + Theme.s1 * 2
                radius: Theme.rMd
                color: daemonClient.deviceStatus === "permission_denied" || !daemonClient.daemonRunning
                    ? Theme.errorSurface
                    : Theme.warnSurface
                border.width: 1
                border.color: daemonClient.deviceStatus === "permission_denied" || !daemonClient.daemonRunning
                    ? Theme.errorBorder
                    : Theme.warnBorder

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: Theme.s2
                    anchors.rightMargin: Theme.s1
                    spacing: Theme.s1

                    Item {
                        Layout.preferredWidth: 12
                        Layout.preferredHeight: 12
                        Rectangle {
                            anchors.centerIn: parent
                            width: 12
                            height: 12
                            radius: 6
                            color: root.statusDotColor
                            opacity: 0.22
                        }
                        Rectangle {
                            anchors.centerIn: parent
                            width: 7
                            height: 7
                            radius: 3.5
                            color: root.statusDotColor
                        }
                    }

                    Text {
                        id: errText
                        Layout.fillWidth: true
                        text: daemonClient.hasErrorStatus ? daemonClient.deviceStatusHelp : daemonClient.lastError
                        font.pixelSize: Theme.tXs
                        font.weight: Font.Medium
                        color: Theme.textPrimary
                        wrapMode: Text.WordWrap
                        verticalAlignment: Text.AlignVCenter
                    }

                    PillButton {
                        compact: true
                        visible: daemonClient.lastError.length > 0 || !daemonClient.daemonRunning
                        text: "Reconnect"
                        Accessible.name: "Reconnect to the Halo daemon"
                        onClicked: daemonClient.refreshFromDaemon()
                    }
                }
            }

            // Scrollable body ensures clean usability at 900x600 and 150-200% scaling
            Flickable {
                id: bodyFlick
                Layout.fillWidth: true
                Layout.fillHeight: true
                contentWidth: width
                contentHeight: bodyColumn.implicitHeight
                clip: true
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {
                    policy: bodyFlick.contentHeight > bodyFlick.height + 1 ? ScrollBar.AlwaysOn : ScrollBar.AlwaysOff
                    contentItem: Rectangle {
                        implicitWidth: 4
                        radius: 2
                        color: Theme.borderHighlight
                    }
                    background: Item {}
                }

                ColumnLayout {
                    id: bodyColumn
                    width: bodyFlick.width
                    spacing: Theme.s1 + 4

                    // 2. HERO: backlit 4-zone keyboard with numpad + exact zone glow outline
                    KeyboardHero {
                        Layout.fillWidth: true
                        zones: daemonClient.zones
                        selectedZone: daemonClient.selectedZone
                        syncAllZones: daemonClient.syncAllZones
                        powerOn: daemonClient.powerOn
                        effect: daemonClient.effect
                        brightness: daemonClient.brightness
                        speed: daemonClient.speed
                        waveDirection: daemonClient.waveDirection
                        interactive: daemonClient.daemonRunning
                        onZoneSelected: function(idx) {
                            daemonClient.selectedZone = idx
                        }
                        onSyncAllToggled: function(sync) {
                            daemonClient.syncAllZones = sync
                        }
                    }

                    // 3 & 4. MIDDLE ROW: fixed mutual height prevents page jump when Speed/Direction animate
                    RowLayout {
                        id: middleRow
                        Layout.fillWidth: true
                        spacing: Theme.s2

                        // Left Card: Effects, Brightness, Speed & Wave Direction
                        GlassCard {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredWidth: 42
                            implicitHeight: 300

                            ColumnLayout {
                                id: effectsCol
                                anchors.fill: parent
                                anchors.leftMargin: Theme.s2
                                anchors.rightMargin: Theme.s2
                                anchors.topMargin: Theme.s1 + 2
                                anchors.bottomMargin: Theme.s1 + 2
                                spacing: Theme.s1

                                // Effect picker: 2x2 animated glyph tiles
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.s1

                                    RowLayout {
                                        Layout.fillWidth: true

                                        Text {
                                            text: "EFFECT"
                                            font.pixelSize: Theme.tXs
                                            font.weight: Font.DemiBold
                                            font.letterSpacing: 1.2
                                            color: Theme.textLabel
                                        }

                                        Item { Layout.fillWidth: true }

                                        Text {
                                            text: "Live preview above"
                                            font.pixelSize: Theme.tXs
                                            color: Theme.textMuted
                                            opacity: 0.8
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.s1

                                        Repeater {
                                            model: [
                                                [
                                                    { id: "static", label: "Static", blurb: "Per-zone colours" },
                                                    { id: "breath", label: "Breath", blurb: "Pulse in and out" }
                                                ],
                                                [
                                                    { id: "wave", label: "Wave", blurb: "Spectrum sweep" },
                                                    { id: "smooth", label: "Smooth", blurb: "Cycling spectrum" }
                                                ]
                                            ]
                                            RowLayout {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                spacing: Theme.s1

                                                Repeater {
                                                    model: modelData
                                                    Button {
                                                        id: effectTile
                                                        required property var modelData
                                                        Layout.fillWidth: true
                                                        implicitHeight: 54
                                                        enabled: daemonClient.daemonRunning
                                                        hoverEnabled: true
                                                        focusPolicy: Qt.StrongFocus

                                                        readonly property bool isActive: daemonClient.effect === modelData.id

                                                        Accessible.role: Accessible.Button
                                                        Accessible.name: "Effect " + modelData.label
                                                        Accessible.description: isActive ? "Currently selected" : "Select effect"
                                                        onClicked: daemonClient.setEffect(modelData.id)

                                                        background: Rectangle {
                                                            radius: Theme.rMd
                                                            color: {
                                                                if (!effectTile.enabled) {
                                                                    return Theme.surfaceSunken
                                                                }
                                                                if (effectTile.isActive) {
                                                                    return Theme.withAlpha(Theme.accent, effectTile.hovered ? 0.22 : 0.15)
                                                                }
                                                                return effectTile.hovered ? Theme.raisedStrong : Theme.raised
                                                            }
                                                            border.width: effectTile.visualFocus ? 2 : 1
                                                            border.color: {
                                                                if (effectTile.visualFocus) {
                                                                    return Theme.focusRing
                                                                }
                                                                if (!effectTile.enabled) {
                                                                    return Theme.borderSubtle
                                                                }
                                                                if (effectTile.isActive) {
                                                                    return Theme.withAlpha(Theme.accent, effectTile.hovered ? 0.9 : 0.7)
                                                                }
                                                                return effectTile.hovered ? Theme.borderHighlight : Theme.borderSubtle
                                                            }
                                                            Behavior on color { ColorAnimation { duration: Theme.animFast } }
                                                            Behavior on border.color { ColorAnimation { duration: Theme.animFast } }
                                                        }

                                                        contentItem: Row {
                                                            spacing: Theme.s1
                                                            anchors.centerIn: parent

                                                            EffectGlyph {
                                                                anchors.verticalCenter: parent.verticalCenter
                                                                width: 26
                                                                height: 26
                                                                kind: effectTile.modelData.id
                                                                tint: effectTile.isActive && effectTile.enabled
                                                                    ? Theme.accent
                                                                    : (effectTile.enabled ? Theme.textLabel : Theme.textDisabled)
                                                            }

                                                            Column {
                                                                anchors.verticalCenter: parent.verticalCenter
                                                                spacing: 1

                                                                Text {
                                                                    text: effectTile.modelData.label
                                                                    font.pixelSize: Theme.tSm
                                                                    font.weight: effectTile.isActive ? Font.Bold : Font.Medium
                                                                    color: {
                                                                        if (!effectTile.enabled) {
                                                                            return Theme.textDisabled
                                                                        }
                                                                        return effectTile.isActive ? Theme.textPrimary : Theme.textLabel
                                                                    }
                                                                }
                                                                Text {
                                                                    text: effectTile.modelData.blurb
                                                                    font.pixelSize: 10
                                                                    color: effectTile.enabled ? Theme.textMuted : Theme.textDisabled
                                                                    opacity: 0.85
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }

                                // Brightness (always applies)
                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.s1

                                    Text {
                                        text: "BRIGHTNESS"
                                        font.pixelSize: Theme.tXs
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 1.2
                                        color: Theme.textLabel
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.s1
                                        Repeater {
                                            model: [
                                                { level: 0, label: "Off" },
                                                { level: 1, label: "Low" },
                                                { level: 2, label: "High" }
                                            ]
                                            PillButton {
                                                required property var modelData
                                                Layout.fillWidth: true
                                                enabled: daemonClient.daemonRunning
                                                active: (modelData.level === 0 && !daemonClient.powerOn)
                                                    || (modelData.level > 0 && daemonClient.powerOn && daemonClient.brightness === modelData.level)
                                                text: modelData.label
                                                Accessible.name: "Brightness " + modelData.label
                                                onClicked: daemonClient.setBrightnessLevel(modelData.level)
                                            }
                                        }
                                    }
                                }

                                // Speed (only for animated effects; card height is fixed so nothing jumps)
                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: daemonClient.usesSpeed
                                    spacing: Theme.s1

                                    Text {
                                        text: "SPEED"
                                        font.pixelSize: Theme.tXs
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 1.2
                                        color: Theme.textLabel
                                    }

                                    Item { Layout.fillWidth: true }

                                    Repeater {
                                        model: 4
                                        PillButton {
                                            required property int index
                                            compact: true
                                            implicitHeight: 26
                                            implicitWidth: 40
                                            enabled: daemonClient.daemonRunning && daemonClient.usesSpeed
                                            active: daemonClient.speed === (index + 1)
                                            text: String(index + 1)
                                            Accessible.name: "Speed " + (index + 1)
                                            onClicked: daemonClient.setSpeed(index + 1)
                                        }
                                    }
                                }

                                // Wave direction (only for Wave; card height is fixed so nothing jumps)
                                RowLayout {
                                    Layout.fillWidth: true
                                    visible: daemonClient.usesWaveDirection
                                    spacing: Theme.s1

                                    Text {
                                        text: "DIRECTION"
                                        font.pixelSize: Theme.tXs
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 1.2
                                        color: Theme.textLabel
                                    }

                                    Item { Layout.fillWidth: true }

                                    PillButton {
                                        compact: true
                                        implicitHeight: 26
                                        enabled: daemonClient.daemonRunning && daemonClient.usesWaveDirection
                                        active: daemonClient.waveDirection === "ltr"
                                        text: "Left → Right"
                                        Accessible.name: "Wave left to right"
                                        onClicked: daemonClient.setWaveDirection("ltr")
                                    }
                                    PillButton {
                                        compact: true
                                        implicitHeight: 26
                                        enabled: daemonClient.daemonRunning && daemonClient.usesWaveDirection
                                        active: daemonClient.waveDirection === "rtl"
                                        text: "Right → Left"
                                        Accessible.name: "Wave right to left"
                                        onClicked: daemonClient.setWaveDirection("rtl")
                                    }
                                }

                                Item { Layout.fillHeight: true }

                                // Contextual note shown only in Static mode where there is room for it
                                Rectangle {
                                    Layout.fillWidth: true
                                    visible: daemonClient.effect === "static"
                                    implicitHeight: modeNote.implicitHeight + Theme.s1 * 2
                                    radius: Theme.rMd
                                    color: Theme.surfaceSunken
                                    border.width: 1
                                    border.color: Theme.borderSubtle

                                    Rectangle {
                                        width: 3
                                        radius: 1.5
                                        color: Theme.accent
                                        opacity: 0.85
                                        anchors.left: parent.left
                                        anchors.leftMargin: 8
                                        anchors.top: parent.top
                                        anchors.topMargin: Theme.s1 + 2
                                        anchors.bottom: parent.bottom
                                        anchors.bottomMargin: Theme.s1 + 2
                                    }

                                    Text {
                                        id: modeNote
                                        anchors.fill: parent
                                        anchors.leftMargin: Theme.s1 + 8
                                        anchors.rightMargin: Theme.s1
                                        anchors.topMargin: Theme.s1
                                        anchors.bottomMargin: Theme.s1
                                        wrapMode: Text.WordWrap
                                        font.pixelSize: Theme.tXs
                                        color: Theme.textMuted
                                        text: !daemonClient.powerOn
                                            ? "Lights are off. Your zone colours are saved and return when powered back on."
                                            : "Static holds fixed per-zone colours. Click any zone above to edit it."
                                    }
                                }
                            }
                        }

                        // Right Card: tightened layout with larger HSV wheel + swatch presets
                        GlassCard {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredWidth: 58
                            implicitHeight: 300

                            ColumnLayout {
                                id: colorCol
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
                                        text: "COLOUR LAB"
                                        font.pixelSize: Theme.tXs
                                        font.weight: Font.DemiBold
                                        font.letterSpacing: 1.2
                                        color: Theme.textLabel
                                    }

                                    Rectangle {
                                        radius: Theme.rPill
                                        color: Theme.surfaceSunken
                                        border.width: 1
                                        border.color: Theme.borderSubtle
                                        implicitHeight: 22
                                        implicitWidth: zoneChipRow.implicitWidth + Theme.s2

                                        RowLayout {
                                            id: zoneChipRow
                                            anchors.centerIn: parent
                                            spacing: 6

                                            Rectangle {
                                                Layout.preferredWidth: 9
                                                Layout.preferredHeight: 9
                                                radius: 4.5
                                                color: root.currentColor
                                                border.width: 1
                                                border.color: Theme.borderHighlight
                                            }
                                            Text {
                                                text: daemonClient.syncAllZones
                                                    ? "ALL ZONES"
                                                    : ("ZONE " + (daemonClient.selectedZone + 1))
                                                font.pixelSize: Theme.tXs
                                                font.weight: Font.DemiBold
                                                font.letterSpacing: 0.6
                                                color: Theme.textPrimary
                                            }
                                        }
                                    }

                                    Item { Layout.fillWidth: true }

                                    Rectangle {
                                        visible: !daemonClient.usesColors
                                        radius: Theme.rPill
                                        color: Theme.warnSurface
                                        border.width: 1
                                        border.color: Theme.warnBorder
                                        implicitHeight: 22
                                        implicitWidth: ignoredText.implicitWidth + Theme.s2

                                        Text {
                                            id: ignoredText
                                            anchors.centerIn: parent
                                            text: daemonClient.effect === "wave"
                                                ? "Ignored by Wave"
                                                : "Ignored by Smooth"
                                            font.pixelSize: Theme.tXs
                                            font.weight: Font.DemiBold
                                            color: Theme.statusWarn
                                        }
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    Layout.fillHeight: true
                                    spacing: Theme.s2 + 2

                                    // Wheel sits inside a sunken glass well with an accent halo
                                    Rectangle {
                                        id: wheelWell
                                        Layout.preferredWidth: 186
                                        Layout.preferredHeight: 186
                                        Layout.alignment: Qt.AlignVCenter | Qt.AlignHCenter
                                        radius: Theme.rLg
                                        color: Theme.surfaceSunken
                                        border.width: 1
                                        border.color: Theme.borderSubtle

                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: parent.width - 8
                                            height: parent.height - 8
                                            radius: width / 2
                                            color: Theme.accentTint(0.12)
                                            opacity: daemonClient.usesColors && daemonClient.powerOn ? 1.0 : 0.3

                                            Behavior on opacity { NumberAnimation { duration: Theme.animNormal } }
                                        }

                                        HsvColorWheel {
                                            id: colorWheel
                                            anchors.centerIn: parent
                                            width: 168
                                            height: 168
                                            enabled: daemonClient.daemonRunning && daemonClient.usesColors
                                            hue: root.currentHue
                                            saturation: root.currentSat
                                            value: root.currentVal

                                            onColorPicked: function(c) {
                                                root.currentHue = colorWheel.hue
                                                root.currentSat = colorWheel.saturation
                                                const hex = c.toString().toUpperCase()
                                                hexField.text = hex
                                                root.hexValid = true
                                                root.applyColorHex(hex)
                                            }
                                        }
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        Layout.alignment: Qt.AlignTop
                                        spacing: Theme.s1 + 2

                                        // Value (brightness) slider
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 4

                                            RowLayout {
                                                Layout.fillWidth: true
                                                Text {
                                                    text: "VALUE"
                                                    font.pixelSize: Theme.tXs
                                                    font.weight: Font.DemiBold
                                                    font.letterSpacing: 1.0
                                                    color: Theme.textLabel
                                                }
                                                Item { Layout.fillWidth: true }
                                                Text {
                                                    text: Math.round(root.currentVal * 100) + "%"
                                                    font.pixelSize: Theme.tXs
                                                    font.weight: Font.Medium
                                                    color: Theme.textPrimary
                                                }
                                            }

                                            Slider {
                                                id: valueSlider
                                                Layout.fillWidth: true
                                                enabled: daemonClient.daemonRunning && daemonClient.usesColors
                                                from: 0.0
                                                to: 1.0
                                                value: root.currentVal
                                                Accessible.name: "Colour value brightness"

                                                background: Rectangle {
                                                    x: valueSlider.leftPadding
                                                    y: valueSlider.topPadding + valueSlider.availableHeight / 2 - height / 2
                                                    width: valueSlider.availableWidth
                                                    height: 8
                                                    radius: 4
                                                    border.width: 1
                                                    border.color: Theme.border
                                                    gradient: Gradient {
                                                        orientation: Gradient.Horizontal
                                                        GradientStop { position: 0.0; color: Theme.black }
                                                        GradientStop { position: 1.0; color: Qt.hsva(root.currentHue, root.currentSat, 1.0, 1.0) }
                                                    }
                                                }

                                                handle: Rectangle {
                                                    x: valueSlider.leftPadding + valueSlider.visualPosition * (valueSlider.availableWidth - width)
                                                    y: valueSlider.topPadding + valueSlider.availableHeight / 2 - height / 2
                                                    width: 18
                                                    height: 18
                                                    radius: 9
                                                    color: Theme.textPrimary
                                                    border.width: valueSlider.activeFocus ? 3 : 2
                                                    border.color: valueSlider.activeFocus ? Theme.focusRing : Theme.base
                                                }

                                                onMoved: {
                                                    root.currentVal = value
                                                    const c = Qt.hsva(root.currentHue, root.currentSat, root.currentVal, 1.0)
                                                    const hex = c.toString().toUpperCase()
                                                    hexField.text = hex
                                                    root.hexValid = true
                                                    root.applyColorHex(hex)
                                                }
                                            }
                                        }

                                        // Hex input with validation + copy
                                        RowLayout {
                                            Layout.fillWidth: true
                                            spacing: Theme.s1

                                            Rectangle {
                                                Layout.preferredWidth: 32
                                                Layout.preferredHeight: 32
                                                radius: Theme.rSm + 2
                                                color: root.currentColor
                                                border.width: 1
                                                border.color: Theme.withAlpha(Theme.white, 0.24)
                                                opacity: daemonClient.usesColors ? 1.0 : 0.35

                                                // Inner highlight to make the chip feel like a glass bead
                                                Rectangle {
                                                    anchors.fill: parent
                                                    anchors.margins: 2
                                                    radius: parent.radius - 2
                                                    color: Theme.transparent
                                                    border.width: 1
                                                    border.color: Qt.rgba(1, 1, 1, 0.18)
                                                }
                                            }

                                            TextField {
                                                id: hexField
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: 32
                                                enabled: daemonClient.daemonRunning && daemonClient.usesColors
                                                placeholderText: "#RRGGBB"
                                                placeholderTextColor: Theme.textMuted
                                                font.pixelSize: Theme.tSm
                                                font.weight: Font.DemiBold
                                                font.family: "monospace"
                                                color: Theme.textPrimary
                                                selectByMouse: true
                                                leftPadding: Theme.s1 + 2
                                                rightPadding: Theme.s1
                                                Accessible.name: "Hex colour value"

                                                background: Rectangle {
                                                    radius: Theme.rSm + 2
                                                    color: Theme.surfaceSunken
                                                    border.width: hexField.activeFocus || !root.hexValid ? 2 : 1
                                                    border.color: !root.hexValid
                                                        ? Theme.statusError
                                                        : (hexField.activeFocus ? Theme.focusRing : Theme.border)
                                                    Behavior on border.color { ColorAnimation { duration: Theme.animFast } }
                                                }

                                                onTextEdited: {
                                                    const ok = daemonClient.isValidHexColor(text)
                                                    root.hexValid = ok
                                                    if (ok) {
                                                        root.applyColorHex(text)
                                                    }
                                                }
                                                onEditingFinished: {
                                                    if (daemonClient.isValidHexColor(text)) {
                                                        text = text.toUpperCase()
                                                        root.hexValid = true
                                                    }
                                                }
                                            }

                                            PillButton {
                                                compact: true
                                                implicitHeight: 32
                                                implicitWidth: 58
                                                enabled: daemonClient.daemonRunning && root.hexValid
                                                text: "Copy"
                                                Accessible.name: "Copy hex colour to clipboard"
                                                onClicked: root.copyCurrentHex()
                                            }
                                        }

                                        Text {
                                            visible: !root.hexValid
                                            text: "Enter a valid hex colour (#RRGGBB)."
                                            font.pixelSize: Theme.tXs
                                            color: Theme.statusError
                                        }

                                        // Presets as colour swatches with names
                                        ColumnLayout {
                                            Layout.fillWidth: true
                                            spacing: 6

                                            RowLayout {
                                                Layout.fillWidth: true
                                                spacing: Theme.s1

                                                Text {
                                                    text: "PRESETS"
                                                    font.pixelSize: Theme.tXs
                                                    font.weight: Font.DemiBold
                                                    font.letterSpacing: 1.2
                                                    color: Theme.textLabel
                                                }

                                                Item { Layout.fillWidth: true }

                                                PillButton {
                                                    compact: true
                                                    implicitHeight: 24
                                                    enabled: daemonClient.daemonRunning
                                                    text: "Shuffle"
                                                    Accessible.name: "Apply a random four-zone palette"
                                                    onClicked: root.applySurprisePalette()
                                                }
                                            }

                                            Item {
                                                Layout.fillWidth: true
                                                Layout.preferredHeight: presetsFlow.implicitHeight

                                                Flow {
                                                    id: presetsFlow
                                                    width: parent.width
                                                    spacing: Theme.s1

                                                    Repeater {
                                                        model: daemonClient.presets
                                                        Button {
                                                            id: presetBtn
                                                            required property var modelData
                                                            enabled: daemonClient.daemonRunning
                                                            hoverEnabled: true
                                                            implicitHeight: 30
                                                            implicitWidth: presetContent.implicitWidth + Theme.s2
                                                            focusPolicy: Qt.StrongFocus
                                                            Accessible.role: Accessible.Button
                                                            Accessible.name: "Preset " + modelData.label
                                                            readonly property bool isActive: root.presetMatches(modelData)
                                                            onClicked: daemonClient.applyPreset(modelData.id)

                                                            background: Rectangle {
                                                                radius: Theme.rPill
                                                                color: {
                                                                    if (!presetBtn.enabled) {
                                                                        return Theme.surfaceSunken
                                                                    }
                                                                    if (presetBtn.isActive) {
                                                                        return Theme.withAlpha(Theme.accent, presetBtn.hovered ? 0.22 : 0.15)
                                                                    }
                                                                    return presetBtn.hovered ? Theme.cardHover : Theme.surfaceSunken
                                                                }
                                                                border.width: presetBtn.visualFocus ? 2 : 1
                                                                border.color: {
                                                                    if (presetBtn.visualFocus) {
                                                                        return Theme.focusRing
                                                                    }
                                                                    if (!presetBtn.enabled) {
                                                                        return Theme.borderSubtle
                                                                    }
                                                                    if (presetBtn.isActive) {
                                                                        return Theme.withAlpha(Theme.accent, 0.75)
                                                                    }
                                                                    return presetBtn.hovered ? Theme.borderHighlight : Theme.border
                                                                }
                                                                Behavior on color { ColorAnimation { duration: Theme.animFast } }
                                                                Behavior on border.color { ColorAnimation { duration: Theme.animFast } }
                                                            }

                                                            contentItem: Row {
                                                                id: presetContent
                                                                anchors.centerIn: parent
                                                                spacing: 6

                                                                // 4-zone mini swatch strip
                                                                Rectangle {
                                                                    width: 24
                                                                    height: 10
                                                                    radius: 5
                                                                    anchors.verticalCenter: parent.verticalCenter
                                                                    border.width: 1
                                                                    border.color: Theme.borderHighlight
                                                                    clip: true
                                                                    gradient: Gradient {
                                                                        orientation: Gradient.Horizontal
                                                                        GradientStop { position: 0.0; color: Qt.color(presetBtn.modelData.colors[0]) }
                                                                        GradientStop { position: 0.33; color: Qt.color(presetBtn.modelData.colors[1]) }
                                                                        GradientStop { position: 0.66; color: Qt.color(presetBtn.modelData.colors[2]) }
                                                                        GradientStop { position: 1.0; color: Qt.color(presetBtn.modelData.colors[3]) }
                                                                    }
                                                                }

                                                                Text {
                                                                    text: presetBtn.modelData.label
                                                                    font.pixelSize: Theme.tXs
                                                                    font.weight: Font.Medium
                                                                    color: presetBtn.enabled ? Theme.textPrimary : Theme.textMuted
                                                                    anchors.verticalCenter: parent.verticalCenter
                                                                }
                                                            }
                                                        }
                                                    }
                                                }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // 5. AMBIENT SCREEN-REACTIVE BAR
                    GlassCard {
                        Layout.fillWidth: true
                        implicitHeight: ambientCol.implicitHeight + Theme.s1 * 2 + 4

                        ColumnLayout {
                            id: ambientCol
                            anchors.fill: parent
                            anchors.leftMargin: Theme.s2
                            anchors.rightMargin: Theme.s2
                            anchors.topMargin: Theme.s1 + 2
                            anchors.bottomMargin: Theme.s1 + 2
                            spacing: Theme.s1

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: Theme.s1 + 4

                                // Animated equaliser + title block
                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: Theme.s1 + 2

                                    AmbientBars {
                                        Layout.alignment: Qt.AlignVCenter
                                        active: daemonClient.ambientActive
                                            && daemonClient.ambientState === "capturing"
                                            && daemonClient.powerOn
                                    }

                                    ColumnLayout {
                                        Layout.fillWidth: true
                                        spacing: 2

                                        RowLayout {
                                            spacing: Theme.s1

                                            Text {
                                                text: "AMBIENT"
                                                font.pixelSize: Theme.tXs
                                                font.weight: Font.DemiBold
                                                font.letterSpacing: 1.2
                                                color: Theme.textLabel
                                            }

                                            // Live status pill
                                            Rectangle {
                                                radius: Theme.rPill
                                                color: Theme.surfaceSunken
                                                border.width: 1
                                                border.color: {
                                                    if (daemonClient.ambientState === "capturing") {
                                                        return Theme.withAlpha(Theme.statusOk, 0.62)
                                                    }
                                                    if (daemonClient.ambientState === "requesting") {
                                                        return Theme.warnBorder
                                                    }
                                                    if (daemonClient.ambientState === "error") {
                                                        return Theme.errorBorder
                                                    }
                                                    return Theme.border
                                                }
                                                implicitHeight: 20
                                                implicitWidth: ambStatusRow.implicitWidth + Theme.s2

                                                RowLayout {
                                                    id: ambStatusRow
                                                    anchors.centerIn: parent
                                                    spacing: 5

                                                    Rectangle {
                                                        Layout.preferredWidth: 6
                                                        Layout.preferredHeight: 6
                                                        radius: 3
                                                        color: {
                                                            if (daemonClient.ambientState === "capturing") return Theme.statusOk
                                                            if (daemonClient.ambientState === "requesting") return Theme.statusWarn
                                                            if (daemonClient.ambientState === "error") return Theme.statusError
                                                            return Theme.statusMuted
                                                        }
                                                    }

                                                    Text {
                                                        font.pixelSize: 10
                                                        font.weight: Font.DemiBold
                                                        font.letterSpacing: 0.4
                                                        color: daemonClient.ambientState === "capturing" ? Theme.textPrimary : Theme.textMuted
                                                        text: {
                                                            if (daemonClient.ambientState === "capturing") return "CAPTURING"
                                                            if (daemonClient.ambientState === "requesting") return "REQUESTING"
                                                            if (daemonClient.ambientState === "error") return "ERROR"
                                                            if (daemonClient.ambientState === "stopped") return "STOPPED"
                                                            return "IDLE"
                                                        }
                                                    }
                                                }

                                                Behavior on border.color { ColorAnimation { duration: Theme.animFast } }
                                            }
                                        }

                                        Text {
                                            Layout.fillWidth: true
                                            text: {
                                                if (!daemonClient.powerOn) {
                                                    return "Keyboard lights are off. Turn them on to mirror screen colours."
                                                }
                                                if (daemonClient.ambientState === "capturing") {
                                                    return "Mirroring screen colours onto the keyboard in real time."
                                                }
                                                if (daemonClient.ambientState === "requesting") {
                                                    return "Approve the screen-capture prompt to begin mirroring."
                                                }
                                                return "Mirror your screen's colours onto the keyboard."
                                            }
                                            font.pixelSize: Theme.tXs
                                            color: Theme.textMuted
                                            elide: Text.ElideRight
                                        }
                                    }
                                }

                                // Custom on/off toggle
                                Button {
                                    id: ambientToggle
                                    Layout.alignment: Qt.AlignVCenter
                                    implicitHeight: 28
                                    implicitWidth: ambientToggleRow.implicitWidth + Theme.s2
                                    enabled: daemonClient.daemonRunning && daemonClient.powerOn
                                    hoverEnabled: true
                                    focusPolicy: Qt.StrongFocus

                                    readonly property bool on: daemonClient.ambientActive && enabled

                                    Accessible.role: Accessible.Button
                                    Accessible.name: "Toggle ambient screen-reactive lighting"
                                    Accessible.description: ambientToggle.on ? "Ambient is on" : "Ambient is off"
                                    onClicked: daemonClient.setAmbient(!daemonClient.ambientActive)

                                    background: Rectangle {
                                        radius: Theme.rPill
                                        color: ambientToggle.on
                                            ? Theme.withAlpha(Theme.statusOk, ambientToggle.down ? 0.30 : (ambientToggle.hovered ? 0.22 : 0.15))
                                            : (ambientToggle.hovered && ambientToggle.enabled ? Theme.cardHover : Theme.surfaceSunken)
                                        border.width: ambientToggle.visualFocus ? 2 : 1
                                        border.color: ambientToggle.visualFocus
                                            ? Theme.focusRing
                                            : (ambientToggle.on
                                                ? Theme.withAlpha(Theme.statusOk, 0.72)
                                                : (ambientToggle.hovered && ambientToggle.enabled ? Theme.borderHighlight : Theme.border))
                                        Behavior on color { ColorAnimation { duration: Theme.animFast } }
                                        Behavior on border.color { ColorAnimation { duration: Theme.animFast } }
                                    }

                                    contentItem: Row {
                                        id: ambientToggleRow
                                        anchors.centerIn: parent
                                        spacing: 8

                                        Rectangle {
                                            width: 30
                                            height: 16
                                            radius: 8
                                            anchors.verticalCenter: parent.verticalCenter
                                            color: ambientToggle.on
                                                ? Theme.withAlpha(Theme.statusOk, 0.42)
                                                : Qt.rgba(0, 0, 0, 0.35)
                                            border.width: 1
                                            border.color: ambientToggle.on
                                                ? Theme.withAlpha(Theme.statusOk, 0.65)
                                                : Theme.border

                                            Rectangle {
                                                width: 12
                                                height: 12
                                                radius: 6
                                                anchors.verticalCenter: parent.verticalCenter
                                                x: ambientToggle.on ? parent.width - width - 2 : 2
                                                color: ambientToggle.on ? Theme.statusOk : Theme.textMuted
                                                opacity: ambientToggle.enabled ? 1.0 : 0.55
                                                Behavior on x {
                                                    NumberAnimation { duration: Theme.animNormal; easing.type: Easing.OutCubic }
                                                }
                                                Behavior on color { ColorAnimation { duration: Theme.animFast } }
                                            }
                                        }

                                        Text {
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: ambientToggle.on ? "Ambient On" : "Ambient Off"
                                            font.pixelSize: Theme.tXs
                                            font.weight: Font.DemiBold
                                            color: !ambientToggle.enabled
                                                ? Theme.textDisabled
                                                : (ambientToggle.on ? Theme.textPrimary : Theme.textMuted)
                                        }
                                    }
                                }

                                // Vertical divider
                                Rectangle {
                                    Layout.preferredWidth: 1
                                    Layout.preferredHeight: 30
                                    Layout.alignment: Qt.AlignVCenter
                                    color: Theme.borderSubtle
                                }

                                // Smoothness control
                                ColumnLayout {
                                    Layout.alignment: Qt.AlignVCenter
                                    spacing: 1

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.s1

                                        Text {
                                            text: "Smoothness"
                                            font.pixelSize: Theme.tXs
                                            color: Theme.textLabel
                                        }
                                        Item { Layout.fillWidth: true }
                                        Text {
                                            text: Math.round(smoothSlider.value * 100) + "%"
                                            font.pixelSize: Theme.tXs
                                            font.weight: Font.Medium
                                            color: Theme.textPrimary
                                        }
                                    }

                                    Slider {
                                        id: smoothSlider
                                        Layout.preferredWidth: 132
                                        implicitHeight: 18
                                        enabled: daemonClient.daemonRunning
                                        from: 0.0
                                        to: 0.95
                                        value: daemonClient.ambientSmoothness
                                        Accessible.name: "Ambient colour smoothness"
                                        onMoved: daemonClient.setAmbientParams(value, intensitySlider.value)

                                        background: Rectangle {
                                            x: smoothSlider.leftPadding
                                            y: smoothSlider.topPadding + smoothSlider.availableHeight / 2 - height / 2
                                            width: smoothSlider.availableWidth
                                            height: 5
                                            radius: 2.5
                                            color: Theme.track
                                            border.width: 1
                                            border.color: Theme.borderSubtle
                                            Rectangle {
                                                width: smoothSlider.visualPosition * (parent.width - 2)
                                                height: parent.height - 2
                                                x: 1
                                                y: 1
                                                radius: 2
                                                color: smoothSlider.enabled ? Theme.statusOk : Theme.textMuted
                                                opacity: smoothSlider.enabled ? 0.85 : 0.35
                                            }
                                        }
                                        handle: Rectangle {
                                            x: smoothSlider.leftPadding + smoothSlider.visualPosition * (smoothSlider.availableWidth - width)
                                            y: smoothSlider.topPadding + smoothSlider.availableHeight / 2 - height / 2
                                            width: 14
                                            height: 14
                                            radius: 7
                                            color: Theme.textPrimary
                                            border.width: smoothSlider.pressed || smoothSlider.activeFocus ? 3 : 2
                                            border.color: smoothSlider.activeFocus ? Theme.focusRing : Theme.base
                                            scale: smoothSlider.pressed || smoothSlider.hovered ? 1.12 : 1.0
                                            Behavior on scale { NumberAnimation { duration: Theme.animFast } }
                                        }
                                    }
                                }

                                // Intensity control
                                ColumnLayout {
                                    Layout.alignment: Qt.AlignVCenter
                                    spacing: 1

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: Theme.s1

                                        Text {
                                            text: "Intensity"
                                            font.pixelSize: Theme.tXs
                                            color: Theme.textLabel
                                        }
                                        Item { Layout.fillWidth: true }
                                        Text {
                                            text: Math.round(intensitySlider.value * 100) + "%"
                                            font.pixelSize: Theme.tXs
                                            font.weight: Font.Medium
                                            color: Theme.textPrimary
                                        }
                                    }

                                    Slider {
                                        id: intensitySlider
                                        Layout.preferredWidth: 132
                                        implicitHeight: 18
                                        enabled: daemonClient.daemonRunning
                                        from: 0.1
                                        to: 1.5
                                        value: daemonClient.ambientIntensity
                                        Accessible.name: "Ambient colour intensity"
                                        onMoved: daemonClient.setAmbientParams(smoothSlider.value, value)

                                        background: Rectangle {
                                            x: intensitySlider.leftPadding
                                            y: intensitySlider.topPadding + intensitySlider.availableHeight / 2 - height / 2
                                            width: intensitySlider.availableWidth
                                            height: 5
                                            radius: 2.5
                                            color: Theme.track
                                            border.width: 1
                                            border.color: Theme.borderSubtle
                                            Rectangle {
                                                width: intensitySlider.visualPosition * (parent.width - 2)
                                                height: parent.height - 2
                                                x: 1
                                                y: 1
                                                radius: 2
                                                color: intensitySlider.enabled ? Theme.statusOk : Theme.textMuted
                                                opacity: intensitySlider.enabled ? 0.85 : 0.35
                                            }
                                        }
                                        handle: Rectangle {
                                            x: intensitySlider.leftPadding + intensitySlider.visualPosition * (intensitySlider.availableWidth - width)
                                            y: intensitySlider.topPadding + intensitySlider.availableHeight / 2 - height / 2
                                            width: 14
                                            height: 14
                                            radius: 7
                                            color: Theme.textPrimary
                                            border.width: intensitySlider.pressed || intensitySlider.activeFocus ? 3 : 2
                                            border.color: intensitySlider.activeFocus ? Theme.focusRing : Theme.base
                                            scale: intensitySlider.pressed || intensitySlider.hovered ? 1.12 : 1.0
                                            Behavior on scale { NumberAnimation { duration: Theme.animFast } }
                                        }
                                    }
                                }
                            }

                            // Error / guidance strip
                            Rectangle {
                                visible: daemonClient.ambientMessage.length > 0
                                Layout.fillWidth: true
                                implicitHeight: ambMessageText.implicitHeight + 12
                                radius: Theme.rSm
                                color: daemonClient.ambientState === "error" ? Theme.errorSurface : Theme.surfaceSunken
                                border.width: 1
                                border.color: daemonClient.ambientState === "error" ? Theme.errorBorder : Theme.borderSubtle

                                Text {
                                    id: ambMessageText
                                    anchors.fill: parent
                                    anchors.leftMargin: Theme.s1
                                    anchors.rightMargin: Theme.s1
                                    anchors.topMargin: 5
                                    anchors.bottomMargin: 5
                                    text: daemonClient.ambientMessage
                                    font.pixelSize: Theme.tXs
                                    color: daemonClient.ambientState === "error" ? Theme.statusError : Theme.textMuted
                                    wrapMode: Text.WordWrap
                                    verticalAlignment: Text.AlignVCenter
                                }
                            }
                        }
                    }

                    // 6. PROFILES BAR
                    ProfilesBar {
                        Layout.fillWidth: true
                        profiles: daemonClient.profiles
                        profileError: daemonClient.profileError
                        interactive: true
                        onSaveRequested: function(name) { daemonClient.saveProfile(name) }
                        onLoadRequested: function(name) { daemonClient.loadProfile(name) }
                        onRenameRequested: function(oldName, newName) { daemonClient.renameProfile(oldName, newName) }
                        onDeleteRequested: function(name) { daemonClient.deleteProfile(name) }
                        onClearErrorRequested: daemonClient.clearProfileError()
                    }
                }
            }
        }
    }

    // Transient toast notification (copy / palette feedback)
    Rectangle {
        id: toast
        z: 100
        property string message: ""
        opacity: 0.0
        visible: opacity > 0.01
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 22
        implicitHeight: 38
        implicitWidth: toastRow.implicitWidth + Theme.s3
        radius: Theme.rPill
        color: Theme.popupSurface
        border.width: 1
        border.color: Theme.borderHighlight

        Behavior on opacity { NumberAnimation { duration: Theme.animNormal } }

        RowLayout {
            id: toastRow
            anchors.centerIn: parent
            spacing: Theme.s1

            Rectangle {
                Layout.preferredWidth: 8
                Layout.preferredHeight: 8
                radius: 4
                color: Theme.accent
            }
            Text {
                text: toast.message
                font.pixelSize: Theme.tSm
                font.weight: Font.DemiBold
                color: Theme.textPrimary
            }
        }

        Timer {
            id: toastTimer
            interval: 2100
            onTriggered: toast.opacity = 0.0
        }
    }

    // Wayland-safe resize edge handles via startSystemResize (disabled while maximized)
    MouseArea {
        visible: !root.isMaximized
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: 6
        cursorShape: Qt.SizeVerCursor
        onPressed: root.startSystemResize(Qt.TopEdge)
    }
    MouseArea {
        visible: !root.isMaximized
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        height: 6
        cursorShape: Qt.SizeVerCursor
        onPressed: root.startSystemResize(Qt.BottomEdge)
    }
    MouseArea {
        visible: !root.isMaximized
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: 6
        cursorShape: Qt.SizeHorCursor
        onPressed: root.startSystemResize(Qt.LeftEdge)
    }
    MouseArea {
        visible: !root.isMaximized
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.right: parent.right
        width: 6
        cursorShape: Qt.SizeHorCursor
        onPressed: root.startSystemResize(Qt.RightEdge)
    }
    MouseArea {
        visible: !root.isMaximized
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        width: 14
        height: 14
        cursorShape: Qt.SizeFDiagCursor
        onPressed: root.startSystemResize(Qt.BottomEdge | Qt.RightEdge)
    }
    MouseArea {
        visible: !root.isMaximized
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        width: 14
        height: 14
        cursorShape: Qt.SizeBDiagCursor
        onPressed: root.startSystemResize(Qt.BottomEdge | Qt.LeftEdge)
    }
}
