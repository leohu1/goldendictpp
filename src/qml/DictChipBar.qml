import QtQuick
import Aqua
import QtQuick.Controls
import QtQuick.Effects

// Bottom dictionary bar as a glass surface: chips in a clipped Flow,
// expands to two rows. Content children render above the blur.
GlassBar {
    id: bar

    property bool expanded: false
    // Persisted via AquaApp so the height survives restarts.
    property int collapsedHeight: aqua.dictBarCollapsedHeight
    property int expandedHeight: aqua.dictBarExpandedHeight
    property bool resizing: resizeHandle.pressed
    property bool chipDragging: false
    property int dragIndex: -1
    property int dropIndex: -1
    property real dropX: 0
    property real dropY: 0
    // Height being dragged right now (not persisted until release, so the INI is
    // not rewritten on every mouse move).
    property int liveHeight: -1

    tint: Theme.toolbar
    hairlineTop: true
    implicitHeight: liveHeight > 0 ? liveHeight : (expanded ? expandedHeight : collapsedHeight)
    clip: true

    // Freeze / flatten the blurred backdrop while the bar geometry or chips move.
    suspendLive: resizing || chipDragging
    forceFlat: resizing || chipDragging

    Behavior on implicitHeight {
        enabled: !bar.resizing && !bar.chipDragging
        NumberAnimation { duration: 200; easing.type: Easing.OutCubic }
    }

    // ---- drag the top edge to resize the bar ----
    MouseArea {
        id: resizeHandle
        anchors.top: parent.top
        anchors.left: parent.left
        anchors.right: parent.right
        height: 7
        hoverEnabled: true
        cursorShape: Qt.SizeVer
        preventStealing: true

        property real startY: 0
        property int startHeight: 0

        // Grab affordance: a subtle bar-shaped hint on hover.
        Rectangle {
            width: 44
            height: 3
            radius: 1.5
            color: resizeHandle.containsMouse ? Theme.label3 : Qt.rgba(0.5, 0.5, 0.5, 0.25)
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
        }

        onPressed: function (mouse) {
            startY = mapToItem(null, mouse.x, mouse.y).y;
            startHeight = bar.expanded ? bar.expandedHeight : bar.collapsedHeight;
        }
        onPositionChanged: function (mouse) {
            if (!resizeHandle.pressed)
                return;
            const dy = startY - mapToItem(null, mouse.x, mouse.y).y;
            const raw = Math.round(startHeight + dy);
            bar.liveHeight = bar.expanded ? Math.max(60, Math.min(420, raw))
                                          : Math.max(36, Math.min(220, raw));
        }
        onReleased: {
            if (bar.liveHeight > 0) {
                if (bar.expanded)
                    aqua.dictBarExpandedHeight = bar.liveHeight;
                else
                    aqua.dictBarCollapsedHeight = bar.liveHeight;
            }
            bar.liveHeight = -1;
        }
    }

    // Insertion marker shown while a chip is being dragged (the model is only
    // reordered on release, so chips no longer jump on every mouse move).
    Rectangle {
        id: dropMarker
        visible: bar.dragIndex >= 0 && bar.dropIndex >= 0
        x: bar.dropX - width / 2
        y: bar.dropY
        width: 3
        height: 24
        radius: 1.5
        color: Theme.accent
    }

    Text {
        id: barLabel
        anchors.left: parent.left
        anchors.leftMargin: 18
        anchors.top: parent.top
        anchors.topMargin: Metrics.gapL
        text: qsTr("词典")
        font.pixelSize: 11
        font.weight: Font.DemiBold
        color: Theme.label3
    }

    Flow {
        id: chipsFlow
        Component.onCompleted: chipDrag.setFlowItem(chipsFlow)
        anchors.left: barLabel.right
        anchors.leftMargin: 12
        anchors.right: metaRow.left
        anchors.rightMargin: 12
        anchors.top: parent.top
        anchors.topMargin: Metrics.gapM + 2
        spacing: Metrics.gapXs

        Repeater {
            model: dictList

            Item {
                id: chipHost
                required property int index
                required property string name
                required property string colorKey
                required property bool enabled

                width: chip.implicitWidth
                height: chip.implicitHeight
                opacity: (bar.dragIndex >= 0 && bar.dragIndex === index) ? 0.35 : 1

                DictChip {
                    id: chip
                    anchors.fill: parent
                    chipName: chipHost.name
                    chipColorKey: chipHost.colorKey
                    chipOn: chipHost.enabled
                    interactive: false
                }

                MouseArea {
                    id: chipMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    acceptedButtons: Qt.LeftButton | Qt.RightButton

                    // Drag reorder: hit-testing runs in C++ (ChipDragHelper) so no
                    // QML coordinate conversion can drift; QML only draws the marker.
                    onPressed: function (mouse) {
                        if (mouse.button !== Qt.LeftButton)
                            return;
                        chipDrag.beginDrag(chipHost.index);
                        dragPoll.start();
                    }
                    onReleased: function (mouse) {
                        if (mouse.button !== Qt.LeftButton)
                            return;
                        dragPoll.stop();
                        const dragged = chipDrag.moved();
                        const target = chipDrag.targetIndex();
                        console.log("AQUA-CHIPDROP from=", chipHost.index,
                                    "to=", target, "dragged=", dragged);
                        chipDrag.endDrag();
                        bar.dragIndex = -1;
                        bar.dropIndex = -1;
                        bar.chipDragging = false;
                        if (dragged) {
                            if (target >= 0 && target !== chipHost.index)
                                dictList.moveDictionary(chipHost.index, target);
                        } else {
                            dictList.toggle(chipHost.index);
                        }
                    }
                    onCanceled: {
                        dragPoll.stop();
                        chipDrag.endDrag();
                        bar.dragIndex = -1;
                        bar.dropIndex = -1;
                        bar.chipDragging = false;
                    }
                    onClicked: function (mouse) {
                        if (mouse.button === Qt.RightButton)
                            chipMenu.popup();
                    }

                    Timer {
                        id: dragPoll
                        interval: 16
                        repeat: true
                        onTriggered: {
                            const target = chipDrag.updateDrag();
                            if (target === -2)
                                return; // still below the drag threshold
                            bar.dragIndex = chipDrag.sourceIndex();
                            bar.chipDragging = true;
                            bar.dropIndex = target;
                            if (target >= 0) {
                                // markerPoint() is Flow-local; the marker lives in the
                                // bar, so add the Flow's offset inside the bar.
                                const p = chipDrag.markerPoint();
                                bar.dropX = chipsFlow.x + p.x;
                                bar.dropY = chipsFlow.y + p.y;
                            }
                        }
                    }

                    Menu {
                        id: chipMenu
                        title: chipHost.name

                        MenuItem {
                            text: qsTr("左移一位")
                            enabled: chipHost.index > 0
                            onTriggered: dictList.moveDictionary(chipHost.index,
                                                                 chipHost.index - 1)
                        }
                        MenuItem {
                            text: qsTr("右移一位")
                            enabled: chipHost.index < dictList.totalCount - 1
                            onTriggered: dictList.moveDictionary(chipHost.index,
                                                                 chipHost.index + 1)
                        }
                        MenuItem {
                            text: qsTr("移到最前")
                            enabled: chipHost.index > 0
                            onTriggered: dictList.moveDictionary(chipHost.index, 0)
                        }
                        MenuItem {
                            text: qsTr("移到最后")
                            enabled: chipHost.index < dictList.totalCount - 1
                            onTriggered: dictList.moveDictionary(chipHost.index,
                                                                 dictList.totalCount - 1)
                        }
                    }
                }
            }
        }
    }

    Row {
        id: metaRow
        anchors.right: expandBtn.left
        anchors.rightMargin: 6
        anchors.top: parent.top
        anchors.topMargin: 15
        spacing: 4

        Text {
            text: qsTr("%1 本 · %2 本启用").arg(dictList.totalCount).arg(dictList.enabledCount)
            font.pixelSize: 11
            color: Theme.label3
        }
    }

    AquaIconButton {
        id: expandBtn
        anchors.right: parent.right
        anchors.rightMargin: 10
        anchors.top: parent.top
        anchors.topMargin: 9
        icon: "chevronDown"
        rotation: bar.expanded ? 180 : 0
        tooltip: bar.expanded ? qsTr("收起词典栏") : qsTr("展开全部词典")
        iconSize: 14
        onClicked: bar.expanded = !bar.expanded

        Behavior on rotation { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
    }
}
