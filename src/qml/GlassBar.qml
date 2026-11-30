import QtQuick
import QtQuick.Effects

// Translucent chrome bar with real backdrop blur (macOS vibrancy / Liquid Glass).
// It samples the region of `source` that sits underneath it and blurs that region,
// so scrolling text passes visibly under the toolbar — the signature Aqua material.
// Falls back to a flat tinted surface when materials are unavailable
// (software rendering, remote desktop, low-power mode).
Item {
    id: bar

    required property Item source
    property color tint: Theme.toolbar
    property real blurAmount: 0.62
    property bool materials: Theme.materials
    property bool hairlineTop: false
    // Freeze the backdrop snapshot while the bar is being resized or its content
    // is being dragged: refreshing a live ShaderEffectSource every frame made the
    // clipped bar flicker.
    property bool suspendLive: false
    // While the user drags (resize / reorder) fall back to a flat tint: a live
    // blurred snapshot of a WebEngine view cannot be recomputed every frame
    // without visible flicker.
    property bool forceFlat: false

    clip: true

    // ---- fallback: flat tint ----
    Rectangle {
        anchors.fill: parent
        visible: !bar.materials || bar.forceFlat
        color: bar.tint
    }

    // ---- live backdrop snapshot of the region under this bar ----
    ShaderEffectSource {
        id: snapshot
        anchors.fill: parent
        visible: false
        live: bar.materials && !bar.suspendLive && !bar.forceFlat
        sourceItem: bar.source
        sourceRect: {
            if (!bar.materials || bar.source === null || !bar.window)
                return Qt.rect(0, 0, 1, 1);
            const origin = bar.mapToItem(bar.source, 0, 0);
            return Qt.rect(origin.x, origin.y, bar.width, bar.height);
        }
    }

    MultiEffect {
        anchors.fill: parent
        visible: bar.materials && !bar.forceFlat
        source: snapshot
        blurEnabled: true
        blur: bar.blurAmount
        blurMax: 48
        saturation: Theme.dark ? 0.05 : 0.18
        brightness: Theme.dark ? -0.06 : 0.03
    }

    // ---- tint + top highlight, macOS material style ----
    Rectangle {
        anchors.fill: parent
        visible: bar.materials && !bar.forceFlat
        color: Qt.alpha(bar.tint, 0.58)
    }

    Rectangle {
        anchors.top: parent.top
        visible: bar.materials && !bar.forceFlat
        width: parent.width
        height: 1
        color: Qt.rgba(1, 1, 1, Theme.dark ? 0.06 : 0.55)
    }

    Rectangle {
        id: seam
        width: parent.width
        height: 1
        color: Theme.hairline
        anchors.bottom: bar.hairlineTop ? undefined : parent.bottom
        anchors.top: bar.hairlineTop ? parent.top : undefined
        z: 3
    }
}
