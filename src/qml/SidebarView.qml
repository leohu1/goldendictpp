import QtQuick
import Aqua
import QtQuick.Controls

// Left navigation sidebar: pages, groups, footer stats.
Rectangle {
    id: sidebar

    property int currentPage: 0
    property int contentTopInset: 0

    signal pagePicked(int index)
    signal groupPicked(string name)

    readonly property var pages: [qsTr("查询"), qsTr("收藏"), qsTr("历史"), qsTr("生词本")]
    readonly property var pageIcons: ["search", "star", "clock", "book"]
    readonly property var groups: [qsTr("全部词典")].concat(dictList.groupNames)
    readonly property var groupColors: ["accent", "green", "orange", "purple"]

    color: Theme.sidebar

    Rectangle {
        anchors.right: parent.right
        width: 1
        height: parent.height
        color: Theme.hairline
    }

    Column {
        anchors.fill: parent
        anchors.topMargin: sidebar.contentTopInset + Metrics.sidebarTopPadding
        spacing: 0

        Text {
            text: qsTr("资料库")
            x: 14
            topPadding: 6
            bottomPadding: 5
            font.pixelSize: 11
            font.weight: Font.DemiBold
            color: Theme.label3
        }

        Repeater {
            model: sidebar.pages

            SidebarRow {
                required property int index
                required property string modelData

                label: modelData
                icon: sidebar.pageIcons[index]
                active: currentPage === index
                count: index === 1 ? favorites.count : (index === 2 ? history.count : -1)
                onPageActivated: sidebar.pagePicked(index)
            }
        }

        Text {
            text: qsTr("分组")
            x: 14
            topPadding: 16
            bottomPadding: 5
            font.pixelSize: 11
            font.weight: Font.DemiBold
            color: Theme.label3
        }

        Repeater {
            model: sidebar.groups

            SidebarRow {
                required property int index
                required property string modelData

                label: modelData
                swatch: index === 0 ? Theme.accent
                                    : Theme[sidebar.groupColors[(index - 1) % (sidebar.groupColors.length - 1) + 1]]
                active: index === 0 ? dictList.activeGroup === "" : dictList.activeGroup === modelData
                count: index === 0 ? dictList.enabledCount : dictList.groupCount(modelData)
                onPageActivated: sidebar.groupPicked(modelData)
            }
        }

        Item { height: 8; width: 1 }

        Rectangle {
            x: 10
            width: parent.width - 20
            height: 1
            color: Theme.hairline
        }

        Text {
            x: 14
            topPadding: 8
            text: qsTr("%1 本词典 · 索引 1.8 GB\n最后扫描：今天 09:41").arg(dictList.totalCount)
            font.pixelSize: 11
            color: Theme.label3
            lineHeight: 1.4
        }
    }

    component SidebarRow: Rectangle {
        id: row

        property string label: ""
        property string icon: ""
        property color swatch: "transparent"
        property bool active: false
        property int count: -1

        signal pageActivated()

        x: 10
        width: parent.width - 20
        height: 30
        radius: 7
        color: active ? Theme.accent
                      : (rowMouse.containsMouse ? Theme.fillHover : "transparent")

        Behavior on color { ColorAnimation { duration: 120 } }

        AquaIcon {
            id: iconGlyph
            anchors.left: parent.left
            anchors.leftMargin: Metrics.navRowInsetX
            anchors.verticalCenter: parent.verticalCenter
            visible: row.icon.length > 0
            name: row.icon
            color: row.active ? "#ffffff" : Theme.label2
            iconSize: 16
        }

        Rectangle {
            id: dot
            anchors.left: parent.left
            anchors.leftMargin: Metrics.gapL
            anchors.verticalCenter: parent.verticalCenter
            visible: row.icon.length === 0
            width: 8
            height: 8
            radius: 4
            color: row.swatch
        }

        Text {
            anchors.left: row.icon.length > 0 ? iconGlyph.right : dot.right
            anchors.leftMargin: Metrics.navRowInsetX
            anchors.verticalCenter: parent.verticalCenter
            text: row.label
            font.pixelSize: 13
            color: row.active ? "#ffffff" : Theme.label
        }

        Text {
            anchors.right: parent.right
            anchors.rightMargin: Metrics.gapM + 2
            anchors.verticalCenter: parent.verticalCenter
            visible: row.count >= 0
            text: row.count >= 1000 ? (row.count / 1000).toFixed(1) + "k" : String(row.count)
            font.pixelSize: 11
            color: row.active ? Qt.rgba(1, 1, 1, 0.85) : Theme.label3
        }

        MouseArea {
            id: rowMouse
            anchors.fill: parent
            hoverEnabled: true
            cursorShape: Qt.PointingHandCursor
            onClicked: row.pageActivated()
        }
    }
}
