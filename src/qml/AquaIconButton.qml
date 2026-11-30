import QtQuick
import QtQuick.Controls

// Square icon button with the macOS toolbar hover ring.
Item {
    id: control

    property string icon: ""
    property string tooltip: ""
    Accessible.name: tooltip.length > 0 ? tooltip : icon
    Accessible.role: Accessible.Button
    property bool accent: false
    property real iconSize: 17

    signal clicked()

    implicitWidth: 28
    implicitHeight: 28

    Rectangle {
        anchors.fill: parent
        radius: 7
        color: mouse.pressed ? Theme.fillActive
                             : (mouse.containsMouse ? Theme.fillHover : "transparent")
    }

    AquaIcon {
        anchors.centerIn: parent
        name: control.icon
        color: control.accent ? Theme.accent : Theme.label2
        iconSize: control.iconSize
    }

    MouseArea {
        id: mouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: control.clicked()
    }

    ToolTip {
        visible: mouse.containsMouse && control.tooltip.length > 0
        text: control.tooltip
        delay: 650
        background: Rectangle {
            color: Theme.surface1
            border.color: Theme.separator
            radius: 6
        }
        contentItem: Text {
            text: control.tooltip
            color: Theme.label
            font.pixelSize: 12
        }
    }
}
