pragma Singleton
import QtQuick

QtObject {
    id: theme

    // Core dark glass palette
    readonly property color base: "#0D0F14"
    readonly property color baseDeep: "#07090E"
    readonly property color baseElevated: "#12151D"
    readonly property color card: "#161A23"
    readonly property color cardGlass: Qt.rgba(22 / 255, 26 / 255, 35 / 255, 0.84)
    readonly property color glassTop: Qt.rgba(28 / 255, 33 / 255, 46 / 255, 0.90)
    readonly property color glassBottom: Qt.rgba(15 / 255, 18 / 255, 27 / 255, 0.92)
    readonly property color glassSheen: Qt.rgba(255, 255, 255, 0.055)
    readonly property color raised: Qt.rgba(255, 255, 255, 0.045)
    readonly property color raisedStrong: Qt.rgba(255, 255, 255, 0.08)
    readonly property color track: Qt.rgba(6 / 255, 8 / 255, 12 / 255, 0.72)
    readonly property color cardHover: Qt.rgba(33 / 255, 39 / 255, 52 / 255, 0.94)
    readonly property color popupSurface: Qt.rgba(20 / 255, 24 / 255, 33 / 255, 0.97)
    readonly property color surfaceSunken: Qt.rgba(10 / 255, 12 / 255, 17 / 255, 0.78)
    readonly property color border: "#2A303C"
    readonly property color borderSubtle: Qt.rgba(255, 255, 255, 0.08)
    readonly property color borderHighlight: Qt.rgba(255, 255, 255, 0.18)

    // Raised contrast text hierarchy
    readonly property color textPrimary: "#E8EBF2"
    readonly property color textLabel: "#BCC5D8"
    readonly property color textMuted: "#AAB3C6"
    readonly property color textDisabled: Qt.rgba(170 / 255, 179 / 255, 198 / 255, 0.56)

    // Keyboard hardware silhouette tokens
    readonly property color chassis: "#0F1219"
    readonly property color keyCap: "#171C26"
    readonly property color keyCapSelected: "#1D2432"
    readonly property color keyBorder: "#2D3442"
    readonly property color keyLegendOff: Qt.rgba(210 / 255, 217 / 255, 232 / 255, 0.58)

    // Semantic status tokens
    readonly property color statusOk: "#34D399"
    readonly property color statusWarn: "#FBBF24"
    readonly property color statusError: "#F87171"
    readonly property color statusMuted: "#7C879C"

    // Default / fallback accent and wave spectrum preview stops
    readonly property color accentFallback: "#38BDF8"
    readonly property color zoneOutline: "#F2F5FC"
    readonly property color black: "#000000"
    readonly property color white: "#FFFFFF"
    readonly property color transparent: "transparent"
    readonly property color modalScrim: Qt.rgba(0, 0, 0, 0.58)
    readonly property color focusRing: Qt.rgba(accent.r, accent.g, accent.b, 0.88)
    readonly property color errorSurface: Qt.rgba(248 / 255, 113 / 255, 113 / 255, 0.12)
    readonly property color errorBorder: Qt.rgba(248 / 255, 113 / 255, 113 / 255, 0.45)
    readonly property color warnSurface: Qt.rgba(251 / 255, 191 / 255, 36 / 255, 0.12)
    readonly property color warnBorder: Qt.rgba(251 / 255, 191 / 255, 36 / 255, 0.44)

    readonly property color waveStop0: "#FF00A8"
    readonly property color waveStop1: "#7B2CFF"
    readonly property color waveStop2: "#00E5FF"
    readonly property color waveStop3: "#00FF9C"

    // Dynamic accent derived from active zone colours (minimum lightness >= 0.58)
    property color accent: accentFallback

    function ensureReadableAccent(c) {
        if (!c || c.a <= 0) {
            return accentFallback
        }
        const hslL = c.hslLightness
        const hslS = c.hslSaturation
        const hslH = c.hslHue
        if (hslH < 0 || hslS < 0.08) {
            return Qt.hsla(0.56, 0.72, 0.66, 1.0)
        }
        const safeL = Math.max(0.60, Math.min(0.78, hslL))
        const safeS = Math.max(0.58, Math.min(0.95, hslS))
        return Qt.hsla(hslH, safeS, safeL, 1.0)
    }

    function srgbToLinear(ch) {
        return ch <= 0.04045 ? ch / 12.92 : Math.pow((ch + 0.055) / 1.055, 2.4)
    }

    function relLuminance(c) {
        if (!c) {
            return 0
        }
        return 0.2126 * srgbToLinear(c.r) + 0.7152 * srgbToLinear(c.g) + 0.0722 * srgbToLinear(c.b)
    }

    function lerpColor(a, b, t) {
        const k = Math.max(0.0, Math.min(1.0, t))
        return Qt.rgba(a.r + (b.r - a.r) * k,
                       a.g + (b.g - a.g) * k,
                       a.b + (b.b - a.b) * k,
                       1.0)
    }

    // Readable backlit keycap legend colour (preview only): uses perceptual WCAG
    // luminance so deep blues, purples, dark reds, and blacks stay crisp and legible.
    function readableKeyLegend(c, powerOn, brightness) {
        if (!powerOn) {
            return keyLegendOff
        }
        if (!c) {
            return textPrimary
        }
        const lum = relLuminance(c)
        if (lum < 0.015) {
            return Qt.rgba(textPrimary.r, textPrimary.g, textPrimary.b, 0.88)
        }
        const baseMix = Math.max(0.22, Math.min(0.74, 0.80 - lum * 1.15))
        const mix = brightness >= 2 ? baseMix : Math.max(0.18, baseMix - 0.06)
        return lerpColor(c, zoneOutline, mix)
    }

    // Soft backlit glow tint that stays visible even for deep blue or dark colours (preview only)
    function readableGlowColor(c, powerOn) {
        if (!powerOn || !c) {
            return keyBorder
        }
        const lum = relLuminance(c)
        if (lum < 0.015) {
            return keyBorder
        }
        if (lum < 0.16) {
            return lerpColor(c, white, Math.min(0.45, (0.16 - lum) * 3.0))
        }
        return c
    }

    function updateAccentFromZones(zones, selectedZone, powerOn, effect) {
        if (!powerOn) {
            accent = Qt.hsla(0.58, 0.25, 0.66, 1.0)
            return
        }
        if (effect === "wave" || effect === "smooth") {
            accent = ensureReadableAccent(waveStop2)
            return
        }
        if (!zones || zones.length < 4) {
            accent = accentFallback
            return
        }
        const idx = Math.max(0, Math.min(3, selectedZone))
        accent = ensureReadableAccent(Qt.color(zones[idx]))
    }

    function accentTint(alpha) {
        return Qt.rgba(accent.r, accent.g, accent.b, alpha)
    }

    function withAlpha(c, alpha) {
        return Qt.rgba(c.r, c.g, c.b, alpha)
    }

    function mixColor(a, b, t) {
        const k = Math.max(0.0, Math.min(1.0, t))
        return Qt.rgba(a.r + (b.r - a.r) * k,
                       a.g + (b.g - a.g) * k,
                       a.b + (b.b - a.b) * k,
                       1.0)
    }

    function shiftHue(c, delta) {
        const h = c.hsvHue < 0 ? 0 : c.hsvHue
        return Qt.hsva((h + delta + 1.0) % 1.0, c.hsvSaturation, c.hsvValue, 1.0)
    }

    function clamp01(v) {
        return Math.max(0.0, Math.min(1.0, v))
    }

    // 8 px spacing grid
    readonly property int s1: 8
    readonly property int s2: 16
    readonly property int s3: 24
    readonly property int s4: 32

    // One radius scale
    readonly property int rSm: 6
    readonly property int rMd: 10
    readonly property int rLg: 16
    readonly property int rPill: 999

    // One type scale
    readonly property int tXs: 11
    readonly property int tSm: 12
    readonly property int tMd: 13
    readonly property int tLg: 15
    readonly property int tXl: 18

    // Interruptible animation durations (120-250 ms)
    readonly property int animFast: 120
    readonly property int animNormal: 180
    readonly property int animSlow: 240
}
