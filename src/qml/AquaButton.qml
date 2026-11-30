import QtQuick
import QtQuick.Controls

// macOS-style push button used across the app: subtle translucent fill by
// default, accent fill for primary actions and red text for destructive ones.
Button {
    id: btnRoot

    property bool primary: false
    property bool danger: false

    implicitHeight: 28
    implicitWidth: Math.max(76, contentItem.implicitWidth + 30)
    hoverEnabled: true

    background: Rectangle {
        radius: 7
        color: {
            if (!btnRoot.enabled)
                return Theme.fill;
            if (btnRoot.primary)
                return btnRoot.pressed ? Qt.darker(Theme.accent, 1.18)
                     : (btnRoot.hovered ? Qt.lighter(Theme.accent, 1.12) : Theme.accent);
            return btnRoot.pressed ? Theme.fillActive
                 : (btnRoot.hovered ? Theme.fillHover : Theme.fill);
        }
        border.width: btnRoot.primary ? 0 : 1
        border.color: btnRoot.activeFocus ? Theme.accent : Theme.separator
    }

    contentItem: Text {
        text: btnRoot.text
        font.pixelSize: 12
        font.weight: btnRoot.primary ? Font.DemiBold : Font.Normal
        color: !btnRoot.enabled ? Theme.label3
             : btnRoot.primary ? "#ffffff"
             : btnRoot.danger ? "#ff453a" : Theme.label
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        leftPadding: 15
        rightPadding: 15
    }

    HoverHandler { cursorShape: Qt.PointingHandCursor }
}
