import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import QtQuick.Effects
import Halo

GlassCard {
    id: root

    property var zones: ["#FFFFFF", "#FFFFFF", "#FFFFFF", "#FFFFFF"]
    property int selectedZone: 0
    property bool syncAllZones: false
    property bool powerOn: true
    property string effect: "static"
    property int brightness: 1
    property int speed: 1
    property string waveDirection: "ltr"
    property bool interactive: true

    // Drives the live preview animation for Wave / Smooth / Breath.
    property real animPhase: 0

    signal zoneSelected(int index)
    signal syncAllToggled(bool sync)

    readonly property bool isSpectrumEffect: effect === "wave" || effect === "smooth"
    readonly property bool isAnimated: powerOn && effect !== "static"
    readonly property real breathPulse: effect === "breath"
        ? (0.45 + 0.55 * (0.5 + 0.5 * Math.sin(root.animPhase * Math.PI * 2)))
        : 1.0
    readonly property real glowStrength: !powerOn ? 0.0
        : (brightness >= 2 ? 1.0 : 0.62) * (effect === "breath" ? root.breathPulse : 1.0)

    readonly property string effectSummary: {
        if (!root.powerOn) {
            return "Lights off"
        }
        let label = root.effect.length > 0
            ? root.effect.charAt(0).toUpperCase() + root.effect.slice(1)
            : "Static"
        if (root.effect === "static") {
            label += root.brightness >= 2 ? " · High" : " · Low"
        } else {
            label += " · Speed " + root.speed
        }
        if (root.isSpectrumEffect) {
            label += " · Built-in spectrum"
        }
        return label
    }

    Timer {
        id: animTimer
        interval: 40
        repeat: true
        running: root.isAnimated
        onTriggered: {
            const rate = 0.30 + root.speed * 0.16
            root.animPhase = (root.animPhase + (interval / 1000.0) * rate) % 1.0
        }
    }

    function spectrumColor(pos) {
        const stops = [Theme.waveStop0, Theme.waveStop1, Theme.waveStop2, Theme.waveStop3]
        const span = stops.length
        const s = ((pos % span) + span) % span
        const i = Math.floor(s)
        const f = s - i
        const a = stops[i]
        const b = stops[(i + 1) % span]
        return Qt.rgba(a.r + (b.r - a.r) * f,
                       a.g + (b.g - a.g) * f,
                       a.b + (b.b - a.b) * f,
                       1.0)
    }

    function zoneDisplayColor(idx) {
        if (!powerOn) {
            return Theme.keyCap
        }
        if (effect === "wave") {
            const dir = waveDirection === "rtl" ? -1 : 1
            return spectrumColor(root.animPhase * 4.0 + dir * idx)
        }
        if (effect === "smooth") {
            return spectrumColor(root.animPhase * 4.0 + idx * 0.55)
        }
        if (zones && idx >= 0 && idx < zones.length) {
            const base = Qt.color(zones[idx])
            if (effect === "breath") {
                const dim = 0.45 + 0.55 * root.breathPulse
                return Qt.rgba(base.r * dim, base.g * dim, base.b * dim, 1.0)
            }
            return base
        }
        return Theme.white
    }

    function isZoneOutlined(idx) {
        if (isSpectrumEffect) {
            return false
        }
        return syncAllZones || selectedZone === idx
    }

    // Main keyboard block (rows 0-5)
    readonly property var mainKeyRows: [
        [
            { l: "Esc", w: 1.0, z: 0 }, { l: "F1", w: 1.0, z: 0 }, { l: "F2", w: 1.0, z: 0 }, { l: "F3", w: 1.0, z: 0 }, { l: "F4", w: 1.0, z: 0 },
            { l: "F5", w: 1.0, z: 1 }, { l: "F6", w: 1.0, z: 1 }, { l: "F7", w: 1.0, z: 1 }, { l: "F8", w: 1.0, z: 1 },
            { l: "F9", w: 1.0, z: 2 }, { l: "F10", w: 1.0, z: 2 }, { l: "F11", w: 1.0, z: 2 }, { l: "F12", w: 1.0, z: 2 },
            { l: "Ins", w: 1.0, z: 2 }, { l: "Prt", w: 1.0, z: 3 }, { l: "Del", w: 1.0, z: 3 }
        ],
        [
            { l: "`", w: 1.0, z: 0 }, { l: "1", w: 1.0, z: 0 }, { l: "2", w: 1.0, z: 0 }, { l: "3", w: 1.0, z: 0 }, { l: "4", w: 1.0, z: 0 },
            { l: "5", w: 1.0, z: 1 }, { l: "6", w: 1.0, z: 1 }, { l: "7", w: 1.0, z: 1 }, { l: "8", w: 1.0, z: 1 }, { l: "9", w: 1.0, z: 1 },
            { l: "0", w: 1.0, z: 2 }, { l: "-", w: 1.0, z: 2 }, { l: "=", w: 1.0, z: 2 }, { l: "Bksp", w: 3.0, z: 2 }
        ],
        [
            { l: "Tab", w: 1.5, z: 0 }, { l: "Q", w: 1.0, z: 0 }, { l: "W", w: 1.0, z: 0 }, { l: "E", w: 1.0, z: 0 },
            { l: "R", w: 1.0, z: 1 }, { l: "T", w: 1.0, z: 1 }, { l: "Y", w: 1.0, z: 1 }, { l: "U", w: 1.0, z: 1 }, { l: "I", w: 1.0, z: 1 },
            { l: "O", w: 1.0, z: 2 }, { l: "P", w: 1.0, z: 2 }, { l: "[", w: 1.0, z: 2 }, { l: "]", w: 1.0, z: 2 }, { l: "\\", w: 2.5, z: 2 }
        ],
        [
            { l: "Caps", w: 1.75, z: 0 }, { l: "A", w: 1.0, z: 0 }, { l: "S", w: 1.0, z: 0 }, { l: "D", w: 1.0, z: 0 },
            { l: "F", w: 1.0, z: 1 }, { l: "G", w: 1.0, z: 1 }, { l: "H", w: 1.0, z: 1 }, { l: "J", w: 1.0, z: 1 },
            { l: "K", w: 1.0, z: 2 }, { l: "L", w: 1.0, z: 2 }, { l: ";", w: 1.0, z: 2 }, { l: "'", w: 1.0, z: 2 }, { l: "Enter", w: 3.25, z: 2 }
        ],
        [
            { l: "Shift", w: 2.25, z: 0 }, { l: "Z", w: 1.0, z: 0 }, { l: "X", w: 1.0, z: 0 },
            { l: "C", w: 1.0, z: 1 }, { l: "V", w: 1.0, z: 1 }, { l: "B", w: 1.0, z: 1 }, { l: "N", w: 1.0, z: 1 },
            { l: "M", w: 1.0, z: 2 }, { l: ",", w: 1.0, z: 2 }, { l: ".", w: 1.0, z: 2 }, { l: "/", w: 1.0, z: 2 }, { l: "Shift", w: 2.75, z: 2 },
            { l: "↑", w: 1.0, z: 2 }
        ],
        [
            { l: "Ctrl", w: 1.25, z: 0 }, { l: "Fn", w: 1.0, z: 0 }, { l: "Super", w: 1.0, z: 0 }, { l: "Alt", w: 1.25, z: 0 },
            { l: "Space", w: 6.5, z: 1 },
            { l: "Alt", w: 1.0, z: 2 }, { l: "Ctrl", w: 1.0, z: 2 },
            { l: "←", w: 1.0, z: 2 }, { l: "↓", w: 1.0, z: 2 }, { l: "→", w: 1.0, z: 2 }
        ]
    ]

    // Numpad block keys (zone 3) with exact row/col spans for tall + and Enter
    readonly property var numpadKeys: [
        { l: "Home", r: 0, c: 0, rs: 1, cs: 1 }, { l: "End", r: 0, c: 1, rs: 1, cs: 1 },
        { l: "PgU", r: 0, c: 2, rs: 1, cs: 1 }, { l: "PgD", r: 0, c: 3, rs: 1, cs: 1 },
        { l: "Num", r: 1, c: 0, rs: 1, cs: 1 }, { l: "/", r: 1, c: 1, rs: 1, cs: 1 },
        { l: "*", r: 1, c: 2, rs: 1, cs: 1 }, { l: "−", r: 1, c: 3, rs: 1, cs: 1 },
        { l: "7", r: 2, c: 0, rs: 1, cs: 1 }, { l: "8", r: 2, c: 1, rs: 1, cs: 1 },
        { l: "9", r: 2, c: 2, rs: 1, cs: 1 }, { l: "+", r: 2, c: 3, rs: 2, cs: 1 },
        { l: "4", r: 3, c: 0, rs: 1, cs: 1 }, { l: "5", r: 3, c: 1, rs: 1, cs: 1 },
        { l: "6", r: 3, c: 2, rs: 1, cs: 1 },
        { l: "1", r: 4, c: 0, rs: 1, cs: 1 }, { l: "2", r: 4, c: 1, rs: 1, cs: 1 },
        { l: "3", r: 4, c: 2, rs: 1, cs: 1 }, { l: "Ent", r: 4, c: 3, rs: 2, cs: 1 },
        { l: "0", r: 5, c: 0, rs: 1, cs: 2 }, { l: ".", r: 5, c: 2, rs: 1, cs: 1 }
    ]

    // Helper: returns pixel [xStart, xEnd] span of zone `zIdx` within a row of `mainKeyRows`
    function mainRowZoneSpan(rowIdx, zIdx, totalW, gap) {
        const row = mainKeyRows[rowIdx]
        let totalUnits = 0
        for (let i = 0; i < row.length; ++i) {
            totalUnits += row[i].w
        }
        const unitW = (totalW - gap * (row.length - 1)) / totalUnits
        let x = 0
        let start = -1
        let end = -1
        for (let i = 0; i < row.length; ++i) {
            const w = row[i].w * unitW
            if (row[i].z === zIdx) {
                if (start < 0) {
                    start = x
                }
                end = x + w
            }
            x += w + gap
        }
        return { start: start, end: end, found: start >= 0 }
    }

    implicitHeight: heroColumn.implicitHeight + Theme.s2 + Theme.s1

    ColumnLayout {
        id: heroColumn
        anchors.fill: parent
        anchors.leftMargin: Theme.s2
        anchors.rightMargin: Theme.s2
        anchors.topMargin: Theme.s1 + 4
        anchors.bottomMargin: Theme.s1 + 4
        spacing: Theme.s1

        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s1

            Rectangle {
                Layout.preferredWidth: 7
                Layout.preferredHeight: 7
                radius: 3.5
                color: root.powerOn ? Theme.accent : Theme.statusMuted
                opacity: root.powerOn ? (root.effect === "breath" ? root.breathPulse : 1.0) : 0.65

                Behavior on color {
                    ColorAnimation { duration: Theme.animFast }
                }
            }

            Text {
                text: "4-ZONE KEYBOARD"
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
                implicitWidth: summaryText.implicitWidth + Theme.s2

                Text {
                    id: summaryText
                    anchors.centerIn: parent
                    text: root.effectSummary
                    font.pixelSize: Theme.tXs
                    font.weight: Font.Medium
                    color: Theme.textMuted
                }
            }

            Item { Layout.fillWidth: true }

            PillButton {
                compact: true
                enabled: root.interactive && !root.isSpectrumEffect
                active: root.syncAllZones
                text: root.syncAllZones ? "Sync all zones: On" : "Sync all zones"
                Accessible.description: "Apply the selected colour to all four zones at once"
                onClicked: root.syncAllToggled(!root.syncAllZones)
            }
        }

        // Keyboard deck with wide MultiEffect underglow + per-key colour spill + exact zone outline
        FocusScope {
            id: deckFocus
            Layout.fillWidth: true
            Layout.preferredHeight: 162
            Layout.minimumHeight: 136
            activeFocusOnTab: true
            enabled: root.interactive

            Accessible.role: Accessible.Pane
            Accessible.name: "Four-zone keyboard preview. Use left and right arrow keys to select a zone."

            Keys.onLeftPressed: {
                if (!root.syncAllZones) {
                    root.zoneSelected((root.selectedZone + 3) % 4)
                }
            }
            Keys.onRightPressed: {
                if (!root.syncAllZones) {
                    root.zoneSelected((root.selectedZone + 1) % 4)
                }
            }

            Rectangle {
                id: chassisRect
                anchors.fill: parent
                radius: Theme.rMd
                color: Theme.chassis
                border.width: deckFocus.activeFocus ? 2 : 1
                border.color: deckFocus.activeFocus ? Theme.focusRing : Theme.border
                clip: true

                // Layer 1: Wide blurred underglow pool behind the whole keyboard deck
                Item {
                    id: glowSource
                    anchors.fill: parent
                    anchors.margins: 2
                    visible: false

                    Row {
                        anchors.fill: parent
                        Repeater {
                            model: 4
                            Item {
                                required property int index
                                width: parent.width / 4
                                height: parent.height

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 4
                                    radius: Theme.rLg
                                    color: Theme.readableGlowColor(root.zoneDisplayColor(index), root.powerOn)
                                    opacity: root.isZoneOutlined(index) ? Math.min(1.0, root.glowStrength + 0.15) : root.glowStrength * 0.72

                                    Behavior on color {
                                        ColorAnimation { duration: Theme.animNormal }
                                    }
                                    Behavior on opacity {
                                        NumberAnimation { duration: Theme.animNormal }
                                    }
                                }
                            }
                        }
                    }
                }

                MultiEffect {
                    anchors.fill: glowSource
                    source: glowSource
                    blurEnabled: true
                    blur: 1.0
                    blurMax: 64
                    autoPaddingEnabled: false
                    opacity: root.powerOn ? (root.brightness >= 2 ? 0.74 : 0.46) : 0.0

                    Behavior on opacity {
                        NumberAnimation { duration: Theme.animNormal }
                    }
                }

                // Layer 2: Soft per-zone contour glow following exact staggered key spans
                Item {
                    id: zoneOutlineGlowSource
                    anchors.fill: parent
                    anchors.margins: Theme.s1
                    visible: false

                    Repeater {
                        model: 4
                        Item {
                            id: zMaskItem
                            required property int index
                            anchors.fill: parent
                            visible: root.isZoneOutlined(index)

                            readonly property color zGlow: Theme.zoneOutline

                            // Main block per-row segments
                            Repeater {
                                model: 6
                                Rectangle {
                                    required property int index
                                    readonly property var sp: root.mainRowZoneSpan(index, zMaskItem.index, deckLayout.mainWidth, deckLayout.keyGap)
                                    visible: sp.found
                                    x: sp.start - 2
                                    y: deckLayout.rowY(index) - 2
                                    width: (sp.end - sp.start) + 4
                                    height: deckLayout.rowH(index) + 4
                                    radius: Theme.rSm + 1
                                    color: Theme.transparent
                                    border.width: 3
                                    border.color: zMaskItem.zGlow
                                }
                            }

                            // Numpad block outline when zone 3 is active
                            Rectangle {
                                visible: zMaskItem.index === 3
                                x: deckLayout.mainWidth + deckLayout.spacing - 2
                                y: -2
                                width: deckLayout.numpadWidth + 4
                                height: deckLayout.height + 4
                                radius: Theme.rSm + 2
                                color: Theme.transparent
                                border.width: 3
                                border.color: zMaskItem.zGlow
                            }
                        }
                    }
                }

                MultiEffect {
                    anchors.fill: zoneOutlineGlowSource
                    source: zoneOutlineGlowSource
                    blurEnabled: true
                    blur: 0.9
                    blurMax: 24
                    autoPaddingEnabled: false
                    opacity: root.isSpectrumEffect ? 0.0 : 0.68

                    Behavior on opacity {
                        NumberAnimation { duration: Theme.animNormal }
                    }
                }

                // Layer 3: Actual staggered keycap deck with colour spill under every key
                Row {
                    id: deckLayout
                    anchors.fill: parent
                    anchors.margins: Theme.s1
                    spacing: 10

                    readonly property real keyGap: 4
                    readonly property real numpadWidth: Math.round((width - spacing) * 0.21)
                    readonly property real mainWidth: width - spacing - numpadWidth
                    readonly property real unitRowHeight: (height - keyGap * 5) / 5.85

                    function rowY(r) {
                        if (r === 0) {
                            return 0
                        }
                        return unitRowHeight * 0.85 + keyGap + (r - 1) * (unitRowHeight + keyGap)
                    }

                    function rowH(r) {
                        return r === 0 ? unitRowHeight * 0.85 : unitRowHeight
                    }

                    Column {
                        width: deckLayout.mainWidth
                        height: deckLayout.height
                        spacing: deckLayout.keyGap

                        Repeater {
                            model: root.mainKeyRows
                            Row {
                                id: keyRowItem
                                required property var modelData
                                required property int index
                                width: deckLayout.mainWidth
                                height: deckLayout.rowH(index)
                                spacing: deckLayout.keyGap

                                readonly property real totalUnits: {
                                    let sum = 0
                                    for (let i = 0; i < modelData.length; ++i) {
                                        sum += modelData[i].w
                                    }
                                    return sum
                                }
                                readonly property real unitWidth: (width - spacing * (modelData.length - 1)) / totalUnits

                                Repeater {
                                    model: keyRowItem.modelData
                                    Item {
                                        id: keyCell
                                        required property var modelData
                                        width: modelData.w * keyRowItem.unitWidth
                                        height: keyRowItem.height

                                        readonly property int zIdx: modelData.z
                                        readonly property color zColor: root.zoneDisplayColor(zIdx)
                                        readonly property color spillColor: Theme.readableGlowColor(zColor, root.powerOn)
                                        readonly property bool isDarkKey: !root.powerOn || zColor.hslLightness < 0.05
                                        readonly property bool isOutlined: root.isZoneOutlined(zIdx)

                                        // Soft colour spill halo under each keycap
                                        Rectangle {
                                            anchors.fill: parent
                                            anchors.margins: -2
                                            radius: Theme.rSm + 2
                                            color: Qt.rgba(keyCell.spillColor.r, keyCell.spillColor.g, keyCell.spillColor.b,
                                                           root.powerOn && !keyCell.isDarkKey ? (root.brightness >= 2 ? 0.30 : 0.16) : 0.0)
                                        }

                                        Rectangle {
                                            anchors.fill: parent
                                            radius: Theme.rSm
                                            color: keyCell.isOutlined ? Theme.keyCapSelected : Theme.keyCap
                                            border.width: 1
                                            border.color: {
                                                if (!root.powerOn || keyCell.isDarkKey) {
                                                    return keyCell.isOutlined ? Qt.rgba(Theme.zoneOutline.r, Theme.zoneOutline.g, Theme.zoneOutline.b, 0.78) : Theme.keyBorder
                                                }
                                                return Qt.rgba(keyCell.spillColor.r, keyCell.spillColor.g, keyCell.spillColor.b,
                                                               keyCell.isOutlined ? 0.85 : (root.brightness >= 2 ? 0.56 : 0.38))
                                            }

                                            // Internal upward backlight sheen inside keycap
                                            Rectangle {
                                                anchors.fill: parent
                                                anchors.margins: 1
                                                radius: Theme.rSm - 1
                                                visible: root.powerOn && !keyCell.isDarkKey
                                                gradient: Gradient {
                                                    GradientStop { position: 0.0; color: Theme.transparent }
                                                    GradientStop { position: 1.0; color: Qt.rgba(keyCell.spillColor.r, keyCell.spillColor.g, keyCell.spillColor.b, root.brightness >= 2 ? 0.22 : 0.11) }
                                                }
                                            }

                                            // Bright bottom LED diffuser strip
                                            Rectangle {
                                                anchors.left: parent.left
                                                anchors.right: parent.right
                                                anchors.bottom: parent.bottom
                                                anchors.leftMargin: 3
                                                anchors.rightMargin: 3
                                                anchors.bottomMargin: 2
                                                height: 2
                                                radius: 1
                                                color: keyCell.spillColor
                                                opacity: root.powerOn && !keyCell.isDarkKey ? (root.brightness >= 2 ? 0.96 : 0.60) : 0.0
                                            }

                                            Text {
                                                anchors.centerIn: parent
                                                anchors.verticalCenterOffset: -1
                                                text: keyCell.modelData.l
                                                font.pixelSize: Math.max(8, Math.min(Theme.tXs, Math.round(parent.height * 0.40)))
                                                font.weight: Font.DemiBold
                                                color: Theme.readableKeyLegend(keyCell.zColor, root.powerOn, root.brightness)
                                                elide: Text.ElideRight
                                            }

                                            Behavior on border.color {
                                                enabled: !root.isAnimated
                                                ColorAnimation { duration: Theme.animFast }
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }

                    // Numpad block (zone 3) with true 2-row-tall + and Ent keys
                    Item {
                        id: numpadBlock
                        width: deckLayout.numpadWidth
                        height: deckLayout.height

                        readonly property real colW: (width - deckLayout.keyGap * 3) / 4
                        readonly property color zColor: root.zoneDisplayColor(3)
                        readonly property color spillColor: Theme.readableGlowColor(zColor, root.powerOn)
                        readonly property bool isDarkKey: !root.powerOn || zColor.hslLightness < 0.05
                        readonly property bool isOutlined: root.isZoneOutlined(3)

                        Repeater {
                            model: root.numpadKeys
                            Item {
                                id: npCell
                                required property var modelData
                                x: modelData.c * (numpadBlock.colW + deckLayout.keyGap)
                                y: deckLayout.rowY(modelData.r)
                                width: modelData.cs * numpadBlock.colW + (modelData.cs - 1) * deckLayout.keyGap
                                height: (modelData.rs === 1)
                                    ? deckLayout.rowH(modelData.r)
                                    : (deckLayout.rowY(modelData.r + modelData.rs - 1) + deckLayout.rowH(modelData.r + modelData.rs - 1) - deckLayout.rowY(modelData.r))

                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: -2
                                    radius: Theme.rSm + 2
                                    color: Qt.rgba(numpadBlock.spillColor.r, numpadBlock.spillColor.g, numpadBlock.spillColor.b,
                                                   root.powerOn && !numpadBlock.isDarkKey ? (root.brightness >= 2 ? 0.30 : 0.16) : 0.0)
                                }

                                Rectangle {
                                    anchors.fill: parent
                                    radius: Theme.rSm
                                    color: numpadBlock.isOutlined ? Theme.keyCapSelected : Theme.keyCap
                                    border.width: 1
                                    border.color: {
                                        if (!root.powerOn || numpadBlock.isDarkKey) {
                                            return numpadBlock.isOutlined ? Qt.rgba(Theme.zoneOutline.r, Theme.zoneOutline.g, Theme.zoneOutline.b, 0.78) : Theme.keyBorder
                                        }
                                        return Qt.rgba(numpadBlock.spillColor.r, numpadBlock.spillColor.g, numpadBlock.spillColor.b,
                                                       numpadBlock.isOutlined ? 0.85 : (root.brightness >= 2 ? 0.56 : 0.38))
                                    }

                                    Rectangle {
                                        anchors.fill: parent
                                        anchors.margins: 1
                                        radius: Theme.rSm - 1
                                        visible: root.powerOn && !numpadBlock.isDarkKey
                                        gradient: Gradient {
                                            GradientStop { position: 0.0; color: Theme.transparent }
                                            GradientStop { position: 1.0; color: Qt.rgba(numpadBlock.spillColor.r, numpadBlock.spillColor.g, numpadBlock.spillColor.b, root.brightness >= 2 ? 0.22 : 0.11) }
                                        }
                                    }

                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.bottom: parent.bottom
                                        anchors.leftMargin: 3
                                        anchors.rightMargin: 3
                                        anchors.bottomMargin: 2
                                        height: 2
                                        radius: 1
                                        color: numpadBlock.spillColor
                                        opacity: root.powerOn && !numpadBlock.isDarkKey ? (root.brightness >= 2 ? 0.96 : 0.60) : 0.0
                                    }

                                    Text {
                                        anchors.centerIn: parent
                                        anchors.verticalCenterOffset: -1
                                        text: npCell.modelData.l
                                        font.pixelSize: Math.max(8, Math.min(Theme.tXs, Math.round(deckLayout.unitRowHeight * 0.40)))
                                        font.weight: Font.DemiBold
                                        color: Theme.readableKeyLegend(numpadBlock.zColor, root.powerOn, root.brightness)
                                    }

                                    Behavior on border.color {
                                        enabled: !root.isAnimated
                                        ColorAnimation { duration: Theme.animFast }
                                    }
                                }
                            }
                        }
                    }
                }

                // Layer 4: Crisp outer zone contour (drawn ONLY along outer boundary between zones)
                Canvas {
                    id: zoneContourCanvas
                    anchors.fill: deckLayout
                    visible: !root.isSpectrumEffect
                    opacity: 0.95

                    Connections {
                        target: root
                        function onSelectedZoneChanged() { zoneContourCanvas.requestPaint() }
                        function onSyncAllZonesChanged() { zoneContourCanvas.requestPaint() }
                        function onZonesChanged() { zoneContourCanvas.requestPaint() }
                        function onPowerOnChanged() { zoneContourCanvas.requestPaint() }
                        function onEffectChanged() { zoneContourCanvas.requestPaint() }
                    }
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()

                    function strokeZonePolygon(ctx, zIdx, strokeColor) {
                        const gap = deckLayout.keyGap
                        const pad = 1.5
                        const rows = 6

                        const ptsRight = []
                        const ptsLeft = []
                        let firstRow = -1
                        let lastRow = -1

                        for (let r = 0; r < rows; ++r) {
                            const sp = root.mainRowZoneSpan(r, zIdx, deckLayout.mainWidth, gap)
                            if (!sp.found) {
                                continue
                            }
                            if (firstRow < 0) firstRow = r
                            lastRow = r
                            const y0 = deckLayout.rowY(r) - (r === 0 ? pad : gap / 2)
                            const y1 = deckLayout.rowY(r) + deckLayout.rowH(r) + (r === rows - 1 ? pad : gap / 2)
                            ptsRight.push({ x: sp.end + pad, y0: y0, y1: y1 })
                            ptsLeft.push({ x: sp.start - pad, y0: y0, y1: y1 })
                        }

                        if (firstRow >= 0) {
                            ctx.beginPath()
                            ctx.moveTo(ptsLeft[0].x, ptsLeft[0].y0)
                            ctx.lineTo(ptsRight[0].x, ptsRight[0].y0)
                            for (let i = 0; i < ptsRight.length; ++i) {
                                ctx.lineTo(ptsRight[i].x, ptsRight[i].y0)
                                ctx.lineTo(ptsRight[i].x, ptsRight[i].y1)
                            }
                            ctx.lineTo(ptsLeft[ptsLeft.length - 1].x, ptsLeft[ptsLeft.length - 1].y1)
                            for (let i = ptsLeft.length - 1; i >= 0; --i) {
                                ctx.lineTo(ptsLeft[i].x, ptsLeft[i].y1)
                                ctx.lineTo(ptsLeft[i].x, ptsLeft[i].y0)
                            }
                            ctx.closePath()
                            ctx.strokeStyle = strokeColor
                            ctx.lineWidth = 2.0
                            ctx.lineJoin = "round"
                            ctx.stroke()
                        }

                        // Numpad perimeter belongs to zone 3
                        if (zIdx === 3) {
                            const nx = deckLayout.mainWidth + deckLayout.spacing - pad
                            const ny = -pad
                            const nw = deckLayout.numpadWidth + pad * 2
                            const nh = deckLayout.height + pad * 2
                            ctx.beginPath()
                            ctx.roundedRect(nx, ny, nw, nh, 7, 7)
                            ctx.strokeStyle = strokeColor
                            ctx.lineWidth = 2.0
                            ctx.stroke()
                        }
                    }

                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.reset()
                        if (root.isSpectrumEffect) {
                            return
                        }
                        for (let z = 0; z < 4; ++z) {
                            if (!root.isZoneOutlined(z)) {
                                continue
                            }
                            const c = Theme.zoneOutline
                            strokeZonePolygon(ctx, z, Qt.rgba(c.r, c.g, c.b, 0.96))
                        }
                    }
                    Component.onCompleted: requestPaint()
                }

                // Transparent click overlay divided into 4 zones
                Row {
                    anchors.fill: parent
                    Repeater {
                        model: 4
                        MouseArea {
                            required property int index
                            width: parent.width / 4
                            height: parent.height
                            cursorShape: root.isSpectrumEffect ? Qt.ArrowCursor : Qt.PointingHandCursor
                            onClicked: {
                                deckFocus.forceActiveFocus()
                                if (!root.isSpectrumEffect) {
                                    root.zoneSelected(index)
                                }
                            }
                        }
                    }
                }
            }
        }

        // Zone selection bar with colour swatch + primary label + secondary hex
        RowLayout {
            Layout.fillWidth: true
            spacing: Theme.s1

            Repeater {
                model: 4
                Button {
                    id: zoneBtn
                    required property int index
                    Layout.fillWidth: true
                    implicitHeight: 34
                    enabled: root.interactive && !root.isSpectrumEffect
                    hoverEnabled: true
                    focusPolicy: Qt.StrongFocus

                    readonly property bool isActive: root.syncAllZones || root.selectedZone === index
                    readonly property string hexStr: (root.zones && root.zones[index] ? root.zones[index] : "#FFFFFF").toUpperCase()
                    readonly property color swatchCol: root.zoneDisplayColor(index)
                    readonly property color rimCol: Theme.zoneOutline

                    Accessible.role: Accessible.Button
                    Accessible.name: "Select zone " + (index + 1) + ", colour " + hexStr
                    onClicked: root.zoneSelected(index)

                    background: Rectangle {
                        radius: Theme.rPill
                        color: {
                            if (!zoneBtn.enabled) {
                                return Theme.surfaceSunken
                            }
                            if (zoneBtn.isActive) {
                                return Qt.rgba(zoneBtn.rimCol.r, zoneBtn.rimCol.g, zoneBtn.rimCol.b, zoneBtn.hovered ? 0.24 : 0.16)
                            }
                            return zoneBtn.hovered ? Theme.cardHover : Theme.surfaceSunken
                        }
                        border.width: zoneBtn.visualFocus ? 2 : 1
                        border.color: {
                            if (zoneBtn.visualFocus) {
                                return Theme.focusRing
                            }
                            if (!zoneBtn.enabled) {
                                return Theme.borderSubtle
                            }
                            if (zoneBtn.isActive) {
                                return Qt.rgba(zoneBtn.rimCol.r, zoneBtn.rimCol.g, zoneBtn.rimCol.b, 0.78)
                            }
                            return zoneBtn.hovered ? Theme.borderHighlight : Theme.border
                        }

                        Behavior on color { ColorAnimation { duration: Theme.animFast } }
                        Behavior on border.color { ColorAnimation { duration: Theme.animFast } }
                    }

                    contentItem: Row {
                        anchors.centerIn: parent
                        spacing: Theme.s1

                        Rectangle {
                            width: 12
                            height: 12
                            radius: 6
                            anchors.verticalCenter: parent.verticalCenter
                            color: Qt.color(zoneBtn.hexStr)
                            border.width: 1
                            border.color: Theme.borderHighlight
                        }

                        Text {
                            text: "Zone " + (zoneBtn.index + 1)
                            font.pixelSize: Theme.tSm
                            font.weight: zoneBtn.isActive ? Font.DemiBold : Font.Medium
                            color: zoneBtn.enabled ? Theme.textPrimary : Theme.textDisabled
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Text {
                            text: zoneBtn.hexStr
                            font.pixelSize: Theme.tXs
                            font.family: "monospace"
                            color: zoneBtn.enabled ? Theme.textMuted : Theme.textDisabled
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }
                }
            }
        }
    }
}
