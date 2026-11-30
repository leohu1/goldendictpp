import QtQuick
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
    // Height being dragged right now (not persisted until release, so the INI is
    // not rewritten on every mouse move).
    property int liveHeight: -1

    tint: Theme.toolbar
    hairlineTop: true
    implicitHeight: liveHeight > 0 ? liveHeight : (expanded ? expandedHeight : collapsedHeight)
    clip: true

    // Freeze the blurred backdrop while the bar geometry or chips move.
    suspendLive: resizing || chipDragging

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

    Text {
        id: barLabel
        anchors.left: parent.left
        anchors.leftMargin: 18
        anchors.top: parent.top
        anchors.topMargin: 15
        text: qsTr("词典")
        font.pixelSize: 11
        font.weight: Font.DemiBold
        color: Theme.label3
    }

    Flow {
        id: chipsFlow
        anchors.left: barLabel.right
        anchors.leftMargin: 12
        anchors.right: metaRow.left
        anchors.rightMargin: 12
        anchors.top: parent.top
        anchors.topMargin: 10
        spacing: 5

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
                opacity: chipDrag.active ? 0.65 : 1

                DictChip {
                    id: chip
                    anchors.fill: parent
                    chipName: chipHost.name
                    chipColorKey: chipHost.colorKey
                    chipOn: chipHost.enabled
                    onClicked: dictList.toggle(chipHost.index)
                }

                // Drag horizontally to reorder; the model is updated live so the
                // Flow re-lays out and the order is persisted by DictLibrary.
                DragHandler {
                    id: chipDrag
                    target: null
                    xAxis.enabled: true
                    yAxis.enabled: false
                    dragThreshold: 8

                    property int draggedIndex: -1

                    onActiveChanged: {
                        draggedIndex = active ? chipHost.index : -1;
                        bar.chipDragging = active;
                    }
                    onCentroidChanged: {
                        if (!active || draggedIndex < 0)
                            return;
                        const p = chipHost.mapToItem(chipsFlow, centroid.position.x, 0);
                        let target = draggedIndex;
                        let best = Number.MAX_VALUE;
                        for (let i = 0; i < chipsFlow.children.length; ++i) {
                            const c = chipsFlow.children[i];
                            if (!c.visible || c === chipHost)
                                continue;
                            const mid = c.x + c.width / 2;
                            const d = Math.abs(p.x - mid);
                            if (d < best) {
                                best = d;
                                target = c.index;
                            }
                        }
                        if (p.x < 0)
                            target = 0;
                        if (target !== draggedIndex && target >= 0) {
                            dictList.moveDictionary(draggedIndex, target);
                            draggedIndex = target;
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
