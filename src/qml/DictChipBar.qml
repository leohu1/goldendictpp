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
                    preventStealing: true
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    acceptedButtons: Qt.LeftButton

                    property bool dragging: false
                    property point pressScene

                    // mapFromItem(item, …) produced a doubled x for this layout, so
                    // convert manually: scene point minus the Flow's scene origin.
                    function flowPoint(mx, my) {
                        const ps = chipMouse.mapToItem(null, mx, my);
                        const fs = chipsFlow.mapToItem(null, 0, 0);
                        return Qt.point(ps.x - fs.x, ps.y - fs.y);
                    }
                    // Nearest chip plus whether the pointer is past its centre: that
                    // gives "insert before / insert after" semantics instead of
                    // always landing on the target's slot (which felt off by one).
                    function targetInfo(mx, my) {
                        const p = flowPoint(mx, my);
                        let best = null;
                        let bestD = Number.MAX_VALUE;
                        let pos = 0;
                        for (let i = 0; i < chipsFlow.children.length; ++i) {
                            const c = chipsFlow.children[i];
                            if (!c.visible)
                                continue;
                            const dx = p.x - (c.x + c.width / 2);
                            const dy = p.y - (c.y + c.height / 2);
                            const d = dx * dx + dy * dy;
                            if (d < bestD) {
                                bestD = d;
                                best = { index: pos, after: p.x > c.x + c.width / 2 };
                            }
                            ++pos;
                        }
                        return best;
                    }

                    function moveToTarget(info) {
                        if (!info)
                            return;
                        const from = chipHost.index;
                        let to = info.index + (info.after ? 1 : 0);
                        if (to > from)
                            to -= 1;
                        to = Math.max(0, Math.min(dictList.totalCount - 1, to));
                        if (to !== from)
                            dictList.moveDictionary(from, to);
                    }


                    onPressed: function (mouse) {
                        pressScene = chipMouse.mapToItem(null, mouse.x, mouse.y);
                        dragging = false;
                    }
                    onPositionChanged: function (mouse) {
                        if (!pressed)
                            return;
                        const p = chipMouse.mapToItem(null, mouse.x, mouse.y);
                        if (!dragging && (Math.abs(p.x - pressScene.x) > 8
                                          || Math.abs(p.y - pressScene.y) > 8)) {
                            dragging = true;
                            bar.dragIndex = chipHost.index;
                            bar.dropIndex = -1;
                            bar.chipDragging = true;
                        }
                        if (dragging) {
                            const info = targetInfo(mouse.x, mouse.y);
                            bar.dropIndex = info ? info.index : -1;
                            const p2 = flowPoint(mouse.x, mouse.y);
                            bar.dropX = p2.x;
                            bar.dropY = p2.y - 12;
                        }
                    }
                    onReleased: function (mouse) {
                        if (dragging) {
                            moveToTarget(targetInfo(mouse.x, mouse.y));
                        } else {
                            dictList.toggle(chipHost.index);
                        }
                        dragging = false;
                        bar.dragIndex = -1;
                        bar.dropIndex = -1;
                        bar.chipDragging = false;
                    }
                    onCanceled: {
                        dragging = false;
                        bar.dragIndex = -1;
                        bar.dropIndex = -1;
                        bar.chipDragging = false;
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
