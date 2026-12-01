import QtQuick
import Aqua
import QtQuick.Controls
import QtQuick.Window

ApplicationWindow {
    id: root

    // Smoke-test introspection (read by main.cpp in AQUA_SMOKE mode).
    property bool darkMode: Theme.dark
    property bool materialsOn: Theme.materials
    property int dictsOn: dictList.enabledCount
    property int dictsTotal: dictList.totalCount

    property string page: "lookup"
    property bool sidebarVisible: true
    property int favRev: 0

    readonly property int toolbarH: Theme.toolbarHeight
    readonly property int crumbH: 38
    readonly property real sidebarEdge: sidebar.width

    visible: true
    width: 1480
    height: 920
    minimumWidth: 1080
    minimumHeight: 660
    title: "GoldenDict++ — Aqua"
    color: Theme.window
    flags: Qt.Window | Qt.FramelessWindowHint

    // A full-text build can take minutes (汉典 ~6 min). Losing it to an accidental
    // close was the main "indexing is slow" complaint, so confirm the quit.
    property bool quitConfirmed: false
    onClosing: function (close) {
        if (!dictList.ftsIndexing || root.quitConfirmed)
            return;
        close.accepted = false;
        ftsQuitDialog.open();
    }

    // Lightweight toast used by the pronunciation button and other actions.
    property string toastText: ""
    function toast(message) {
        toastText = message;
        toastTimer.restart();
    }
    Dialog {
        id: ftsQuitDialog
        parent: Overlay.overlay
        anchors.centerIn: Overlay.overlay
        modal: true
        title: qsTr("全文索引正在建立")
        closePolicy: Popup.NoAutoClose
        width: 440
        // Suppress the default light header strip; the title is rendered below.
        header: Item { implicitHeight: 0 }

        background: Rectangle {
            radius: 12
            color: Theme.surface1
            border.width: 1
            border.color: Theme.separator
        }

        contentItem: Column {
            spacing: 14
            width: ftsQuitDialog.availableWidth

            Text {
                width: parent.width
                wrapMode: Text.Wrap
                font.pixelSize: 15
                font.weight: Font.DemiBold
                color: Theme.label
                text: qsTr("全文索引正在建立")
            }

            Text {
                width: parent.width
                wrapMode: Text.Wrap
                font.pixelSize: 13
                lineHeight: 1.4
                color: Theme.label
                text: qsTr("现在退出会丢失未完成词典的进度（已完成的词典会保留，下次只补未完成的）。汉典这类大字词典单本可能需要数分钟。")
            }

            Row {
                spacing: 8
                anchors.horizontalCenter: parent.horizontalCenter

                AquaButton {
                    text: qsTr("继续建立")
                    primary: true
                    onClicked: ftsQuitDialog.close()
                }
                AquaButton {
                    text: qsTr("仍然退出")
                    danger: true
                    onClicked: {
                        root.quitConfirmed = true;
                        Qt.quit();
                    }
                }
            }
        }
    }

    Timer {
        id: toastTimer
        interval: 2200
        onTriggered: root.toastText = ""
    }

    // The translation view floats a composer card above the article, so the
    // page needs extra room at the top while that mode is active.
    function applyInsets() {
        lookup.topInset = root.toolbarH + root.crumbH + 20
                          + (lookup.mode === 2 ? 132 : 0);
    }

    Connections {
        target: lookup
        function onModeChanged() { root.applyInsets(); }
    }

    Component.onCompleted: {
        // Reserve room for the floating glass chrome (toolbar + breadcrumb).
        root.applyInsets();
        if (typeof initialPage !== "undefined" && initialPage.length > 0) {
            root.page = initialPage;
            sidebar.currentPage = (initialPage === "favorites") ? 1
                                : (initialPage === "history" ? 2 : 0);
        }
        lookup.bottomInset = dictBar.height + 16;
        aqua.applyNativeChrome(root, Theme.dark);
    }

    onDarkModeChanged: aqua.applyNativeChrome(root, darkMode)

    // Demo mode for screenshots: scroll the article under the glass chrome so
    // the backdrop blur is visible.
    Timer {
        interval: 1800
        running: demoScroll === true
        repeat: false
        onTriggered: articleWeb.scrollBy(150)
    }

    Connections {
        target: favorites
        function onChanged() {
            root.favRev++;
        }
    }

    Shortcut {
        sequence: "Ctrl+K"
        onActivated: searchField.inputItem.forceActiveFocus()
    }
    Connections {
        target: dictList
        function onAudioVolumeWarning(message) {
            root.toast(message);
        }
        function onAudioPlaybackFailed(message) {
            root.toast(message);
        }
        function onAudioPlaybackStarted(report) {
            root.toast(qsTr("🔊 %1").arg(report));
        }
    }
    Connections {
        target: aqua
        function onGlobalHotkeyTriggered(word) {
            scanPopup.openFor(word.length > 0 ? word : lookup.currentWord)
        }
    }
    Shortcut {
        sequence: "Alt+Left"
        onActivated: lookup.goBack()
    }
    Shortcut {
        sequence: "Alt+Right"
        onActivated: lookup.goForward()
    }

    Shortcut {
        sequence: "Ctrl+D"
        onActivated: {
            if (lookup.currentWord.length > 0)
                favorites.toggle(lookup.currentWord);
        }
    }
    Shortcut {
        sequence: "Ctrl+B"
        onActivated: root.sidebarVisible = !root.sidebarVisible
    }
    Shortcut {
        sequence: "Ctrl+,"
        onActivated: aqua.showSettings()
    }
    Shortcut {
        sequence: "Ctrl+Alt+X"
        onActivated: scanPopup.openFor(lookup.currentWord)
    }
    Shortcut {
        sequence: "Alt+S"
        onActivated: {
            if (!dictList.playWordSound(lookup.currentWord))
                root.toast(qsTr("这本词典没有该词条的发音"))
        }
    }

    // ---------------- toast ----------------
    Rectangle {
        id: toastBubble
        visible: root.toastText.length > 0
        z: 200
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: dictBar.height + 24
        width: toastLabel.implicitWidth + 32
        height: 36
        radius: 18
        color: Theme.dark ? Qt.rgba(0.15, 0.15, 0.17, 0.96) : Qt.rgba(1, 1, 1, 0.97)
        border.width: 1
        border.color: Theme.separator
        opacity: visible ? 1 : 0

        Behavior on opacity { NumberAnimation { duration: 160 } }

        Text {
            id: toastLabel
            anchors.centerIn: parent
            text: root.toastText
            font.pixelSize: 12
            color: Theme.label
        }
    }
    SettingsWindow {
        id: settingsWin
        visible: false
    }

    ScanPopup {
        id: scanPopup
    }

    // Pre-create the scan popup (off-screen) and warm its WebEngine once the
    // main window is fully up, so the first hotkey does not pay the cold-start
    // cost.
    Timer {
        interval: 2500
        repeat: false
        running: true
        onTriggered: scanPopup.warmUp()
    }

    Connections {
        target: aqua
        function onSettingsRequested() {
            settingsWin.show();
            settingsWin.raise();
        }
        function onScanPopupRequested(word) {
            scanPopup.openFor(word);
        }
    }

    // ================================================================
    // Content layer — everything the glass chrome samples / floats above
    // ================================================================
    Item {
        id: contentRoot
        anchors.fill: parent

        SidebarView {
            id: sidebar
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: root.sidebarVisible ? Theme.sidebarWidth : 0
            clip: true
            contentTopInset: root.toolbarH

            Behavior on width {
                NumberAnimation { duration: 220; easing.type: Easing.OutCubic }
            }

            onPagePicked: function (index) {
                sidebar.currentPage = index;
                root.page = index === 0 ? "lookup" : (index === 1 ? "favorites" : "history");
            }
            onGroupPicked: function (name) {
                dictList.activeGroup = (name === qsTr("全部词典")) ? "" : name;
                lookup.rerender();
            }
        }

        Item {
            id: content
            anchors.left: sidebar.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom

            // ---------------- lookup page ----------------
            Item {
                id: lookupPage
                anchors.fill: parent
                visible: root.page === "lookup"

                ArticleWeb {
                    id: articleWeb
                    anchors.fill: parent
                    pageHtml: lookup.pageHtml
                }

                // ---------------- translation composer (mode 2) ----------------
                Rectangle {
                    id: translateCard
                    visible: lookup.mode === 2
                    z: 20
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.top: parent.top
                    anchors.topMargin: root.toolbarH + root.crumbH + 8
                    width: Math.min(760, parent.width - Metrics.pageMarginX * 2)
                    height: 118
                    radius: 14
                    color: Theme.surface1
                    border.width: 1
                    border.color: Theme.separator

                    Column {
                        anchors.fill: parent
                        anchors.margins: Metrics.gapL
                        spacing: Metrics.gapS

                        TextArea {
                            id: translateInput
                            width: parent.width
                            height: 62
                            placeholderText: qsTr("粘贴单词或句子，Ctrl+Enter 翻译（逐词释义，离线）")
                            wrapMode: TextArea.Wrap
                            font.pixelSize: 14
                            color: Theme.label
                            background: null
                            selectByMouse: true
                            onTextChanged: {
                                if (text !== lookup.translateText)
                                    lookup.translateText = text;
                            }
                            Keys.onPressed: function (event) {
                                if (event.key === Qt.Key_Return && (event.modifiers & Qt.ControlModifier)) {
                                    lookup.submit(translateInput.text);
                                    event.accepted = true;
                                }
                            }
                            Component.onCompleted: text = lookup.translateText
                        }

                        Row {
                            anchors.right: parent.right
                            spacing: 8

                            AquaButton {
                                text: qsTr("清空")
                                onClicked: {
                                    translateInput.text = "";
                                    lookup.submitTranslation("");
                                }
                            }
                            AquaButton {
                                text: qsTr("翻译")
                                primary: true
                                onClicked: lookup.submit(translateInput.text)
                            }
                        }
                    }
                }
                // floating dictionary index
                Rectangle {
                    id: tocFab
                    anchors.right: parent.right
                    anchors.rightMargin: 20
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: dictBar.height + 18
                    width: 38
                    height: 38
                    radius: 19
                    color: Theme.surface1
                    border.width: 1
                    border.color: Theme.separator

                    AquaIcon {
                        anchors.centerIn: parent
                        name: "list"
                        color: tocMouse.containsMouse ? Theme.accent : Theme.label2
                        iconSize: 17
                    }

                    MouseArea {
                        id: tocMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: tocPopup.open()
                    }
                }

                Popup {
                    id: tocPopup
                    x: parent.width - 230
                    y: parent.height - height - dictBar.height - 14
                    width: 210
                    padding: 6
                    closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside
                    // 仅在用户点击目录按钮时打开；高度超出屏幕时限制可滚动区域
                    height: Math.min(parent.height - 120, lookup.sectionNames.length * 34 + 12)

                    background: Rectangle {
                        color: Theme.surface1
                        border.color: Theme.separator
                        radius: 11
                    }

                    contentItem: Column {
                        spacing: 2

                        Repeater {
                            model: lookup.sectionNames

                            Rectangle {
                                id: tocRow
                                required property int index
                                required property string modelData

                                width: tocPopup.width - 12
                                height: 28
                                radius: 6
                                color: tocRowMouse.containsMouse ? Theme.fillHover : "transparent"

                                Row {
                                    anchors.verticalCenter: parent.verticalCenter
                                    anchors.left: parent.left
                                    anchors.leftMargin: 10
                                    spacing: 8

                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: String(tocRow.index + 1)
                                        font.pixelSize: 10
                                        color: Theme.label3
                                        width: 14
                                    }

                                    Text {
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 160
                                        text: tocRow.modelData
                                        font.pixelSize: 12
                                        color: Theme.label
                                        elide: Text.ElideRight
                                    }
                                }

                                MouseArea {
                                    id: tocRowMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: {
                                        articleWeb.goSection(tocRow.index);
                                        tocPopup.close();
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // ---------------- history page ----------------
            Item {
                id: historyPage
                anchors.fill: parent
                visible: root.page === "history"

                Text {
                    visible: history.count === 0
                    anchors.centerIn: parent
                    text: qsTr("还没有查询历史")
                    font.pixelSize: 14
                    color: Theme.label3
                }

                Row {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: Metrics.pageMarginX
                    anchors.rightMargin: Metrics.pageMarginX
                    anchors.top: parent.top
                    anchors.topMargin: root.toolbarH + root.crumbH + 8
                    height: 24

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("查询历史 · %1 条").arg(history.count)
                        font.pixelSize: 12
                        color: Theme.label3
                    }
                    Item { width: parent.width - 220; height: 1 }
                    LinkButton {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("导出")
                        onClicked: {
                            const path = history.exportToFile();
                            root.toast(path.length > 0 ? qsTr("已导出：%1").arg(path)
                                                       : qsTr("导出失败"));
                        }
                    }
                    Item { width: 12; height: 1 }
                    LinkButton {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("清空")
                        danger: true
                        enabled: history.count > 0
                        onClicked: {
                            history.clear();
                            root.toast(qsTr("已清空查询历史"));
                        }
                    }
                }

                ListView {
                    id: historyList
                    anchors.fill: parent
                    anchors.leftMargin: Metrics.pageMarginX
                    anchors.rightMargin: Metrics.pageMarginX
                    anchors.topMargin: root.toolbarH + root.crumbH + 40
                    anchors.bottomMargin: dictBar.height + 14
                    clip: true
                    model: history
                    spacing: Metrics.listRowGap
                    visible: history.count > 0

                    delegate: Rectangle {
                        required property int index
                        required property string term
                        required property string timeStr
                        required property string dateStr
                        required property int hits

                        width: historyList.width - historyList.leftMargin - historyList.rightMargin
                        height: Metrics.listRowHeight
                        radius: Metrics.listRowRadius
                        color: histMouse.containsMouse ? Theme.fill : Theme.surface1
                        border.width: 1
                        border.color: Theme.separator

                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            text: term
                            font.pixelSize: 14
                            font.weight: Font.Medium
                            color: Theme.label
                        }

                        Text {
                            anchors.right: hitsLabel.left
                            anchors.rightMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            text: dateStr + " " + timeStr
                            font.pixelSize: 12
                            color: Theme.label3
                        }

                        Text {
                            id: hitsLabel
                            anchors.right: parent.right
                            anchors.rightMargin: 14
                            anchors.verticalCenter: parent.verticalCenter
                            text: hits + " 本命中"
                            font.pixelSize: 12
                            color: Theme.label3
                        }

                        MouseArea {
                            id: histMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                lookup.submit(term);
                                sidebar.currentPage = 0;
                                root.page = "lookup";
                            }
                        }

                        AquaIconButton {
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            icon: "close"
                            iconSize: 12
                            opacity: histMouse.containsMouse ? 1 : 0
                            visible: opacity > 0
                            tooltip: qsTr("删除这条记录")
                            onClicked: history.removeAt(index)
                        }
                    }
                }
            }

            // ---------------- favorites page ----------------
            Item {
                id: favoritesPage
                anchors.fill: parent
                visible: root.page === "favorites"

                Text {
                    visible: favorites.count === 0
                    anchors.centerIn: parent
                    text: qsTr("生词本还是空的 · 按 Ctrl+D 加入当前词")
                    font.pixelSize: 14
                    color: Theme.label3
                }

                Row {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: Metrics.pageMarginX
                    anchors.rightMargin: Metrics.pageMarginX
                    anchors.top: parent.top
                    anchors.topMargin: root.toolbarH + root.crumbH + 8
                    height: 24

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("生词本 · %1 条").arg(favorites.count)
                        font.pixelSize: 12
                        color: Theme.label3
                    }
                    Item { width: parent.width - 220; height: 1 }
                    LinkButton {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("导出")
                        onClicked: {
                            const path = favorites.exportToFile();
                            root.toast(path.length > 0 ? qsTr("已导出：%1").arg(path)
                                                       : qsTr("导出失败"));
                        }
                    }
                    Item { width: 12; height: 1 }
                    LinkButton {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("清空")
                        danger: true
                        enabled: favorites.count > 0
                        onClicked: {
                            favorites.clear();
                            root.toast(qsTr("已清空生词本"));
                        }
                    }
                }

                ListView {
                    id: favList
                    anchors.fill: parent
                    anchors.leftMargin: Metrics.pageMarginX
                    anchors.rightMargin: Metrics.pageMarginX
                    anchors.topMargin: root.toolbarH + root.crumbH + 40
                    anchors.bottomMargin: dictBar.height + 14
                    clip: true
                    model: favorites
                    spacing: Metrics.listRowGap
                    visible: favorites.count > 0

                    delegate: Rectangle {
                        required property int index
                        required property string term

                        width: favList.width - favList.leftMargin - favList.rightMargin
                        height: Metrics.listRowHeight
                        radius: Metrics.listRowRadius
                        color: favMouse.containsMouse ? Theme.fill : Theme.surface1
                        border.width: 1
                        border.color: Theme.separator

                        MouseArea {
                            id: favMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: {
                                lookup.submit(term);
                                sidebar.currentPage = 0;
                                root.page = "lookup";
                            }
                        }

                        AquaIconButton {
                            anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            icon: "starFill"
                            accent: true
                            iconSize: 15
                            tooltip: qsTr("从生词本删除")
                            onClicked: favorites.removeAt(index)
                        }

                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 44
                            anchors.verticalCenter: parent.verticalCenter
                            text: term
                            font.pixelSize: 14
                            font.weight: Font.Medium
                            color: Theme.label
                        }

                        AquaIconButton {
                            anchors.right: parent.right
                            anchors.rightMargin: 6
                            anchors.verticalCenter: parent.verticalCenter
                            icon: "close"
                            iconSize: 12
                            opacity: favMouse.containsMouse ? 1 : 0
                            visible: opacity > 0
                            tooltip: qsTr("从生词本删除")
                            onClicked: favorites.removeAt(index)
                        }
                    }
                }
            }
        }
    }

    // ================================================================
    // Glass chrome — floats above the content layer
    // ================================================================
    GlassBar {
        id: toolbarGlass
        source: contentRoot
        tint: Theme.toolbar
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.top: parent.top
        height: root.toolbarH

        // window drag region (empty toolbar space)
        MouseArea {
            anchors.fill: parent
            z: -1
            onPressed: root.startSystemMove()
        }

        Row {
            id: leftCluster
            anchors.left: parent.left
            anchors.leftMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            TrafficLights {
                anchors.verticalCenter: parent.verticalCenter
            }

            Item {
                width: 10
                height: 1
            }

            AquaIconButton {
                icon: "sidebar"
                tooltip: qsTr("显示/隐藏侧栏 (Ctrl+B)")
                accent: root.sidebarVisible
                onClicked: root.sidebarVisible = !root.sidebarVisible
            }
            AquaIconButton {
                icon: "back"
                tooltip: qsTr("后退 (Alt+←)")
                enabled: lookup.canGoBack
                onClicked: lookup.goBack()
            }
            AquaIconButton {
                icon: "forward"
                tooltip: qsTr("前进 (Alt+→)")
                enabled: lookup.canGoForward
                onClicked: lookup.goForward()
            }
        }

        CapsuleSearchField {
            id: searchField
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(600, root.width * 0.44)
            // One-way from the controller into the field only when it differs:
            // binding `text` outright plus assigning on textEdited breaks the
            // binding (and then back/forward/hotkey updates never reach the field).
            Connections {
                target: lookup
                function onQueryChanged() {
                    if (searchField.inputItem.text !== lookup.query)
                        searchField.inputItem.text = lookup.query;
                }
            }
            onTextEdited: lookup.query = text
            suggestions: lookup.suggestions
            modeIndex: lookup.mode
            onAccepted: function (word) {
                lookup.submit(word);
            }
            onSuggestionChosen: function (word) {
                lookup.submit(word);
                searchField.inputItem.forceActiveFocus();
            }
            onModePicked: function (index) {
                lookup.mode = index;
            }
        }

        Row {
            id: rightCluster
            anchors.right: parent.right
            anchors.rightMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            spacing: 2

            Rectangle {
                id: groupBtn
                width: groupRow.implicitWidth + 20
                height: 30
                radius: 8
                color: groupMouse.containsMouse ? Theme.fillHover : Theme.fill

                Row {
                    id: groupRow
                    anchors.centerIn: parent
                    spacing: 7

                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: 7
                        height: 7
                        radius: 3.5
                        color: Theme.accent
                    }

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: dictList.activeGroup === "" ? qsTr("全部词典") : dictList.activeGroup
                        font.pixelSize: 13
                        color: Theme.label
                    }

                    AquaIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevronDown"
                        color: Theme.label2
                        iconSize: 12
                    }
                }

                MouseArea {
                    id: groupMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: groupMenu.open()
                }

                Menu {
                    id: groupMenu
                    y: groupBtn.height + 4

                    background: Rectangle {
                        color: Theme.surface1
                        border.color: Theme.separator
                        radius: 10
                    }

                    Repeater {
                        model: aqua.groupNames

                        MenuItem {
                            required property string modelData

                            text: modelData
                            font.pixelSize: 13
                            height: 30
                            leftPadding: 12
                            onTriggered: aqua.groupName = modelData
                        }
                    }
                }
            }

            AquaIconButton {
                icon: (favorites.revision, favorites.isFavorite(lookup.currentWord))
                          ? "starFill" : "star"
                accent: (favorites.revision, favorites.isFavorite(lookup.currentWord))
                tooltip: qsTr("加入生词本 (Ctrl+D)")
                onClicked: favorites.toggle(lookup.currentWord)
            }
            AquaIconButton {
                icon: "speaker"
                enabled: lookup.currentWord.length > 0
                tooltip: qsTr("朗读 (Alt+S)")
                onClicked: {
                    if (!dictList.playWordSound(lookup.currentWord))
                        root.toast(qsTr("这本词典没有该词条的发音"))
                }
            }
            AquaIconButton {
                icon: "sliders"
                tooltip: qsTr("设置 (Ctrl+,)")
                onClicked: aqua.showSettings()
            }
            AquaIconButton {
                icon: "contrast"
                tooltip: qsTr("浅色 / 深色")
                onClicked: Theme.dark = !Theme.dark
            }
        }
    }

    // breadcrumb strip, also glass
    GlassBar {
        id: crumbGlass
        source: contentRoot
        tint: Theme.toolbar
        anchors.left: parent.left
        anchors.leftMargin: root.sidebarEdge
        anchors.right: parent.right
        anchors.top: toolbarGlass.bottom
        height: root.crumbH

        Text {
            anchors.left: parent.left
            anchors.leftMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("「%1」的查询结果").arg(lookup.currentWord)
            font.pixelSize: 12
            color: Theme.label2
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 20
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10

            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("%1 / %2 本词典命中").arg(lookup.sectionCount).arg(dictList.visibleDictCount)
                font.pixelSize: 12
                color: Theme.label3
            }

            Rectangle {
                width: sortRow.implicitWidth + 16
                height: 24
                radius: 6
                color: sortMouse.containsMouse ? Theme.fillHover : "transparent"

                Row {
                    id: sortRow
                    anchors.centerIn: parent
                    spacing: 5

                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("相关度")
                        font.pixelSize: 12
                        color: Theme.label2
                    }

                    AquaIcon {
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevronDown"
                        color: Theme.label2
                        iconSize: 11
                    }
                }

                MouseArea {
                    id: sortMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                }
            }
        }
    }

    // Swallow pointer events over the article while the dictionary bar is being
    // resized or its chips reordered: otherwise WebEngine starts a text selection
    // (popping its floating selection toolbar) and the bar flickers.
    Item {
        id: dragShield
        anchors.fill: contentRoot
        visible: dictBar.resizing || dictBar.chipDragging
        enabled: visible
        z: 50

        MouseArea {
            anchors.fill: parent
            preventStealing: true
            hoverEnabled: true
        }
    }

    // dictionary chip bar
    DictChipBar {
        id: dictBar
        source: contentRoot
        anchors.left: parent.left
        anchors.leftMargin: root.sidebarEdge
        anchors.right: parent.right
        anchors.bottom: parent.bottom
    }

    // ================================================================
    // Frameless window chrome: traffic lights + native resize handles
    // ================================================================
    component LinkButton: Text {
        id: linkRoot
        property bool danger: false
        signal clicked
        font.pixelSize: 12
        color: !linkRoot.enabled ? Theme.label3
               : (linkHover.containsMouse ? (danger ? "#ff453a" : Theme.accent) : Theme.label2)
        HoverHandler { id: linkHover; cursorShape: Qt.PointingHandCursor }
        MouseArea {
            anchors.fill: parent
            anchors.margins: -4
            enabled: linkRoot.enabled
            onClicked: linkRoot.clicked()
        }
    }
    component TrafficLights: Row {
        spacing: 8

        Repeater {
            model: 3

            Rectangle {
                id: light
                required property int index

                width: 12
                height: 12
                radius: 6
                color: ["#ff5f57", "#febc2e", "#28c840"][light.index]
                border.width: 1
                border.color: Qt.rgba(0, 0, 0, 0.08)

                Text {
                    anchors.centerIn: parent
                    text: lightMouse.containsMouse ? ["×", "−", "+"][light.index] : ""
                    font.pixelSize: 9
                    font.weight: Font.Bold
                    color: Qt.rgba(0, 0, 0, 0.45)
                }

                MouseArea {
                    id: lightMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: Qt.PointingHandCursor
                    onClicked: {
                        if (light.index === 0)
                            root.close();
                        else if (light.index === 1)
                            root.showMinimized();
                        else
                            root.visibility === Window.Maximized ? root.showNormal()
                                                                 : root.showMaximized();
                    }
                }
            }
        }
    }

    Item {
        id: resizeLayer
        anchors.fill: parent
        z: 100

        readonly property int g: 6
        readonly property bool canResize: root.visibility !== Window.Maximized

        function begin(edges) {
            if (canResize)
                root.startSystemResize(edges);
        }

        MouseArea {
            x: 0; y: 0; width: 12; height: 12
            cursorShape: Qt.SizeFDiagCursor
            onPressed: resizeLayer.begin(Qt.TopEdge | Qt.LeftEdge)
        }
        MouseArea {
            anchors.right: parent.right; y: 0; width: 12; height: 12
            cursorShape: Qt.SizeBDiagCursor
            onPressed: resizeLayer.begin(Qt.TopEdge | Qt.RightEdge)
        }
        MouseArea {
            x: 0; anchors.bottom: parent.bottom; width: 12; height: 12
            cursorShape: Qt.SizeBDiagCursor
            onPressed: resizeLayer.begin(Qt.BottomEdge | Qt.LeftEdge)
        }
        MouseArea {
            anchors.right: parent.right; anchors.bottom: parent.bottom; width: 12; height: 12
            cursorShape: Qt.SizeFDiagCursor
            onPressed: resizeLayer.begin(Qt.BottomEdge | Qt.RightEdge)
        }
        MouseArea {
            x: 0; y: 12; width: resizeLayer.g; height: parent.height - 24
            cursorShape: Qt.SizeHorCursor
            onPressed: resizeLayer.begin(Qt.LeftEdge)
        }
        MouseArea {
            anchors.right: parent.right; y: 12; width: resizeLayer.g; height: parent.height - 24
            cursorShape: Qt.SizeHorCursor
            onPressed: resizeLayer.begin(Qt.RightEdge)
        }
        MouseArea {
            y: 0; x: 12; height: resizeLayer.g; width: parent.width - 24
            cursorShape: Qt.SizeVerCursor
            onPressed: resizeLayer.begin(Qt.TopEdge)
        }
        MouseArea {
            anchors.bottom: parent.bottom; x: 12; height: resizeLayer.g; width: parent.width - 24
            cursorShape: Qt.SizeVerCursor
            onPressed: resizeLayer.begin(Qt.BottomEdge)
        }
    }
}
