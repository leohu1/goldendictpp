import QtQuick

// Dictionary chip in the bottom bar: swatch + name + check, capsule shape.
Rectangle {
    id: chip

    property string chipName: ""
    Accessible.name: chipName + (chipOn ? "" : qsTr("（已停用）"))
    Accessible.role: Accessible.Button
    property string chipColorKey: "accent"
    property bool chipOn: true
    // When false the chip is a passive visual (the bar handles clicks/drags).
    property bool interactive: true

    signal clicked()

    implicitHeight: 24
    implicitWidth: row.implicitWidth + 18
    radius: height / 2
    color: chip.chipOn ? (rowMouse.containsMouse ? Theme.fillHover : Theme.fill)
                       : "transparent"
    border.width: chip.chipOn ? 0 : 1
    border.color: Theme.separator
    opacity: chip.chipOn ? 1 : 0.42

    Behavior on color { ColorAnimation { duration: 130 } }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 6

        Rectangle {
            anchors.verticalCenter: parent.verticalCenter
            width: 6
            height: 6
            radius: 3
            color: chip.chipOn ? Theme[chip.chipColorKey] : Theme.label3
        }

        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: chip.chipName
            font.pixelSize: 12
            color: Theme.label
        }

        AquaIcon {
            anchors.verticalCenter: parent.verticalCenter
            visible: chip.chipOn
            name: "check"
            color: Theme.accent
            iconSize: 11
            stroke: 2.6
        }
    }

    MouseArea {
        id: rowMouse
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        onClicked: chip.clicked()
    }
}
