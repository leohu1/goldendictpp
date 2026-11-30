import QtQuick

// Capsule segmented control (词库 / 全文 / 翻译) in the search field.
Item {
    id: root

    property var items: []
    property int currentIndex: 0

    signal activated(int index)

    implicitHeight: 26
    implicitWidth: row.implicitWidth + 4

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: Theme.dark ? Qt.rgba(1, 1, 1, 0.09) : Qt.rgba(1, 1, 1, 0.62)
        border.width: 1
        border.color: Theme.dark ? "transparent" : Theme.hairline
    }

    Row {
        id: row
        anchors.centerIn: parent
        spacing: 2

        Repeater {
            model: root.items

            Rectangle {
                id: segment
                required property int index
                required property string modelData

                width: label.implicitWidth + 20
                height: 22
                radius: 11
                color: index === root.currentIndex ? Theme.segThumb : "transparent"
                border.width: index === root.currentIndex && Theme.dark ? 1 : 0
                border.color: Theme.separator

                Text {
                    id: label
                    anchors.centerIn: parent
                    text: segment.modelData
                    font.pixelSize: 12
                    font.weight: index === root.currentIndex ? Font.DemiBold : Font.Medium
                    color: index === root.currentIndex ? Theme.label : Theme.label2
                }

                MouseArea {
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onHoveredChanged: label.opacity = containsMouse ? 1 : 0.85
                    onClicked: root.activated(segment.index)
                }
            }
        }
    }
}
