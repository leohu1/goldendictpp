import QtQuick
import Aqua
import QtQuick.Controls
import QtQuick.Dialogs

// Aqua settings window — System Settings style: nav column + form pages.
ApplicationWindow {
    id: win

    property string current: "appearance"
    property string dictFilter: ""
    readonly property var dictItems: {
        dictList.revision; // dependency: rebuild when the library changes
        return dictList.items(win.dictFilter);
    }

    readonly property var sections: [
        { key: "appearance", label: qsTr("外观"),   icon: "contrast" },
        { key: "dicts",      label: qsTr("词典库"), icon: "book" },
        { key: "scan",       label: qsTr("取词"),   icon: "search" },
        { key: "semantic",   label: qsTr("语义"),   icon: "book" },
        { key: "shortcuts",  label: qsTr("快捷键"), icon: "list" },
        { key: "about",      label: qsTr("关于"),   icon: "sidebar" }
    ]

    visible: false
    width: 920
    height: 620
    minimumWidth: 780
    minimumHeight: 520
    modality: Qt.NonModal
    title: qsTr("Aqua 设置")
    color: Theme.window

    Dialog {
        id: newGroupDialog
        title: qsTr("新建分组")
        modal: true
        anchors.centerIn: parent
        width: 320
        standardButtons: Dialog.Ok | Dialog.Cancel
        background: Rectangle { color: Theme.surface1; radius: 12; border.color: Theme.separator }

        TextField {
            id: groupNameField
            width: parent.width
            placeholderText: qsTr("分组名称，如 英汉双解")
            onAccepted: newGroupDialog.accept()
        }

        onAccepted: {
            if (groupNameField.text.trim().length > 0)
                dictList.createGroup(groupNameField.text.trim());
        }
    }

    Dialog {
        id: groupEditor
        title: qsTr("分组：%1").arg(groupPicker.currentText)
        modal: true
        anchors.centerIn: parent
        width: 520
        height: 460
        standardButtons: Dialog.Close
        background: Rectangle { color: Theme.surface1; radius: 12; border.color: Theme.separator }

        Column {
            spacing: 8
            width: parent.width

            Row {
                spacing: 8
                AquaCombo {
                    id: groupPicker
                    width: 220
                    model: dictList.groupNames
                }
                AquaButton {
                    text: qsTr("删除分组")
                    danger: true
                    onClicked: {
                        if (groupPicker.currentText.length > 0)
                            dictList.deleteGroup(groupPicker.currentText);
                        groupPicker.model = dictList.groupNames;
                    }
                }
            }

            Text {
                text: qsTr("勾选该分组包含的词典")
                font.pixelSize: 11
                color: Theme.label3
            }

            ListView {
                id: groupMemberList
                width: parent.width
                height: 300
                clip: true
                model: dictList
                spacing: 2

                ScrollBar.vertical: ScrollBar {}

                delegate: CheckBox {
                    required property int index
                    required property string name
                    required property string path

                    text: name
                    width: groupMemberList.width
                    checked: dictList.groupMembers(groupPicker.currentText).indexOf(path) >= 0
                    onToggled: dictList.setGroupMember(groupPicker.currentText, path, checked)
                }
            }
        }
    }

    Component.onCompleted: {
        // Screenshot/testing hook: jump straight to a page (e.g. "dicts").
        if (typeof shotPage !== "undefined" && shotPage.length > 0)
            win.current = shotPage;
    }

    FolderDialog {
        id: folderDialog
        title: qsTr("添加词典文件夹")
        onAccepted: dictList.addFolder(selectedFolder)
    }

    FolderDialog {
        id: semanticFolderDialog
        title: qsTr("选择语义模型目录（含 model_quantized.onnx / tokenizer.json）")
        onAccepted: semantic.modelDir = selectedFolder.toString().replace("file:///", "")
    }

    Row {
        anchors.fill: parent

        // ---- nav ----
        Rectangle {
            width: Metrics.navWidth
            height: parent.height
            color: Theme.sidebar

            Rectangle {
                anchors.right: parent.right
                width: 1
                height: parent.height
                color: Theme.hairline
            }

            Column {
                anchors.fill: parent
                anchors.topMargin: Metrics.gapXl
                spacing: Metrics.gapXs

                Text {
                    x: Metrics.navPaddingX
                    bottomPadding: Metrics.gapL
                    text: qsTr("设置")
                    font.pixelSize: 16
                    font.weight: Font.DemiBold
                    color: Theme.label
                }

                Repeater {
                    model: win.sections

                    Rectangle {
                        id: navRow
                        required property int index
                        required property var modelData

                        x: Metrics.navRowInsetX
                        width: parent.width - Metrics.navRowInsetX * 2
                        height: Metrics.navRowHeight
                        radius: Metrics.navRowRadius
                        color: win.current === modelData.key
                               ? Theme.accent
                               : (navMouse.containsMouse ? Theme.fillHover : "transparent")

                        Row {
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.left: parent.left
                            anchors.leftMargin: Metrics.navRowInsetX
                            spacing: Metrics.gapM

                            AquaIcon {
                                anchors.verticalCenter: parent.verticalCenter
                                name: navRow.modelData.icon
                                color: win.current === navRow.modelData.key ? "#ffffff" : Theme.label2
                                iconSize: 16
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: navRow.modelData.label
                                font.pixelSize: 13
                                color: win.current === navRow.modelData.key ? "#ffffff" : Theme.label
                            }
                        }

                        MouseArea {
                            id: navMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: win.current = navRow.modelData.key
                        }
                    }
                }

                Text {
                    x: Metrics.navPaddingX
                    topPadding: Metrics.gapXl
                    text: qsTr("v%1 · Qt %2").arg(aqua.version).arg(aqua.qtVersion)
                    font.pixelSize: 11
                    color: Theme.label3
                }
            }
        }

        // ---- content ----
        Item {
            width: parent.width - Metrics.navWidth
            height: parent.height

            Flickable {
                anchors.fill: parent
                contentWidth: width
                contentHeight: formColumn.implicitHeight + 48
                clip: true
                boundsBehavior: Flickable.StopAtBounds

                ScrollBar.vertical: AquaScroll {}

                Column {
                    id: formColumn
                    x: Metrics.pageMarginX
                    y: Metrics.pageMarginTop
                    width: parent.width - Metrics.pageMarginX * 2
                    spacing: Metrics.cardGap

                    // ================= appearance =================
                    Column {
                        visible: win.current === "appearance"
                        width: parent.width
                        spacing: Metrics.cardGap

                        SettingsHeader { text: qsTr("外观") }

                        SettingsRow {
                            label: qsTr("主题")
                            hint: qsTr("跟随系统 / 浅色 / 深色")

                            AquaSegmented {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                items: [qsTr("跟随系统"), qsTr("浅色"), qsTr("深色")]
                                currentIndex: Theme.mode === "system" ? 0 : (Theme.mode === "light" ? 1 : 2)
                                onActivated: function (i) {
                                    Theme.mode = ["system", "light", "dark"][i];
                                }
                            }
                        }

                        SettingsRow {
                            label: qsTr("语言")
                            hint: qsTr("中文 / English；切换后重启生效")

                            AquaSegmented {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                items: [qsTr("跟随系统"), qsTr("中文"), qsTr("English")]
                                currentIndex: aqua.language === "zh_CN" ? 1
                                            : (aqua.language === "en_US" ? 2 : 0)
                                onActivated: function (i) {
                                    aqua.language = ["system", "zh_CN", "en_US"][i];
                                }
                            }
                        }
                        SettingsRow {
                            label: qsTr("强调色")
                            hint: Theme.dark ? qsTr("读取自 Windows 系统强调色（深色变体）")
                                             : qsTr("读取自 Windows 系统强调色（浅色变体）")

                            Row {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: Theme.accent.toString().toUpperCase()
                                    font.family: "Consolas"
                                    font.pixelSize: 12
                                    color: Theme.label2
                                }

                                Rectangle {
                                    width: 22
                                    height: 22
                                    radius: 6
                                    color: Theme.accent
                                    border.width: 1
                                    border.color: Theme.separator
                                }
                            }
                        }

                        SettingsRow {
                            label: qsTr("毛玻璃材质")
                            hint: qsTr("工具栏与词典栏的实时背景模糊；软件渲染时自动降级")

                            AquaToggle {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                checked: Theme.materials
                                onClicked: Theme.materials = checked
                            }
                        }

                        SettingsRow {
                            label: qsTr("发音设备")
                            hint: qsTr("词典读音从哪个设备播放；点「测试发音」可当场验证")

                            AquaCombo {
                                id: audioDeviceCombo
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                width: 250
                                textRole: "name"
                                model: {
                                    const list = [{ id: "", name: qsTr("跟随系统默认") }];
                                    const devices = dictList.audioDevices();
                                    for (let i = 0; i < devices.length; ++i)
                                        list.push(devices[i]);
                                    return list;
                                }
                                currentIndex: {
                                    const selected = dictList.audioDevice();
                                    for (let i = 0; i < model.length; ++i) {
                                        if (model[i].id === selected)
                                            return i;
                                    }
                                    return 0;
                                }
                                onActivated: function (index) {
                                    dictList.setAudioDevice(model[index].id);
                                }
                            }

                            AquaButton {
                                anchors.right: audioDeviceCombo.left
                                anchors.rightMargin: 8
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("测试发音")
                                onClicked: {
                                    const tone = dictList.playTestTone();
                                    const state = dictList.audioEndpointStatus();
                                    audioTestLabel.text = qsTr("设备：%1\n%2\n%3")
                                        .arg(dictList.audioDevice().length > 0 ? qsTr("已选择")
                                                                              : qsTr("系统默认"),
                                             tone, state);
                                }
                            }
                        }

                        SettingsRow {
                            label: ""
                            hint: qsTr("测试发音会临时解除静音并把系统音量调到 80%")
                            visible: audioTestLabel.text.length > 0

                            Text {
                                id: audioTestLabel
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                font.family: "Consolas"
                                font.pixelSize: 11
                                color: Theme.label2
                                text: ""
                            }
                        }
                        SettingsRow {
                            label: qsTr("侧栏宽度")
                            hint: qsTr("资料库导航栏宽度（180–360 px）")

                            AquaSpin {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                value: Theme.sidebarWidth
                                onValueChanged: Theme.sidebarWidth = value
                            }
                        }
                    }

                    // ================= dictionaries =================
                    Column {
                        visible: win.current === "dicts"
                        width: parent.width
                        spacing: Metrics.cardGap

                        SettingsHeader { text: qsTr("词典库") }

                        // ---- summary ----
                        SettingsRow {
                            label: qsTr("%1 本词典 · 启用 %2 本")
                                       .arg(dictList.totalCount).arg(dictList.enabledCount)
                            hint: qsTr("%1 个文件夹 · %2 个词条 · 上次扫描 %3")
                                      .arg(dictList.folders.length)
                                      .arg(dictList.totalWords)
                                      .arg(dictList.lastScanText)

                            Row {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8

                                AquaButton {
                                    text: qsTr("添加文件夹")
                                    onClicked: folderDialog.open()
                                }
                                AquaButton {
                                    text: qsTr("重新扫描")
                                    onClicked: dictList.rescanAsync()
                                }
                            }
                        }

                        // ---- groups ----
                        SettingsRow {
                            label: qsTr("分组 %1 个").arg(dictList.groupNames.length)
                            hint: qsTr("按分组过滤查询；当前：%1")
                                      .arg(dictList.activeGroup === "" ? qsTr("全部词典")
                                                                       : dictList.activeGroup)

                            Row {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8

                                AquaButton {
                                    text: qsTr("新建分组")
                                    primary: true
                                    onClicked: {
                                        groupNameField.text = "";
                                        newGroupDialog.open();
                                    }
                                }
                                AquaButton {
                                    text: qsTr("管理成员")
                                    enabled: dictList.groupNames.length > 0
                                    onClicked: {
                                        groupPicker.currentIndex = 0;
                                        groupPicker.model = dictList.groupNames;
                                        groupEditor.open();
                                    }
                                }
                            }
                        }

                        // ---- full-text index ----
                        SettingsRow {
                            label: qsTr("全文索引 %1/%2 本词典")
                                       .arg(dictList.ftsReadyCount).arg(dictList.ftsTotalCount)
                            hint: dictList.ftsIndexing
                                  ? dictList.ftsProgressText
                                  : (dictList.ftsReadyCount >= dictList.ftsTotalCount && dictList.ftsTotalCount > 0)
                                    ? qsTr("已就绪，可在搜索框切到「全文」跨词典检索")
                                    : qsTr("首次建立较慢：大字词典（如汉典、牛津高阶）单本可能需数分钟，索引体积可达原词典数倍；已完成的词典会保留，中断后只补未完成的")

                            AquaButton {
                                text: dictList.ftsIndexing ? qsTr("取消建立")
                                                           : qsTr("建立全文索引")
                                danger: dictList.ftsIndexing
                                enabled: dictList.ftsIndexing || dictList.ftsTotalCount > 0
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                onClicked: {
                                    if (dictList.ftsIndexing)
                                        dictList.cancelFullTextIndexing();
                                    else
                                        dictList.buildFullTextIndexes();
                                }
                            }
                        }

                        SettingsRow {
                            label: qsTr("缓存与索引")
                            hint: dictList.headwordCacheText + " · " + dictList.fullTextIndexText

                            AquaButton {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("清理词表缓存")
                                onClicked: dictList.clearHeadwordCache()
                            }
                        }

                        SettingsRow {
                            label: qsTr("词典扫描")
                            hint: dictList.scanStatus
                            visible: dictList.scanning

                            AquaButton {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("取消扫描")
                                danger: true
                                onClicked: dictList.cancelScan()
                            }
                        }

                        // ---- folders ----
                        Repeater {
                            model: dictList.folders

                            FolderRow {}
                        }

                        // ---- dictionary list ----
                        SearchField {
                            id: dictSearch
                            width: parent.width
                            placeholder: qsTr("搜索词典名或路径")

                            onTextChanged: win.dictFilter = text
                        }

                        Row {
                            width: parent.width
                            spacing: 8

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("词典（%1 / %2）")
                                          .arg(win.dictItems.length).arg(dictList.totalCount)
                                font.pixelSize: 11
                                color: Theme.label3
                            }

                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                visible: dictList.lastError.length > 0
                                text: qsTr("· %1 个文件加载失败").arg(dictList.lastError.split("\n").length)
                                font.pixelSize: 11
                                color: Theme.red
                            }

                            Item { width: Math.max(0, parent.width - 360); height: 1 }

                            AquaButton {
                                text: dictList.enabledCount === dictList.totalCount ? qsTr("全部停用")
                                                                                     : qsTr("全部启用")
                                enabled: dictList.totalCount > 0
                                onClicked: dictList.setAllEnabled(dictList.enabledCount !== dictList.totalCount)
                            }
                        }

                        // empty state
                        Rectangle {
                            visible: win.dictItems.length === 0
                            width: parent.width
                            height: emptyColumn.implicitHeight + 36
                            radius: 10
                            color: Theme.surface1
                            border.width: 1
                            border.color: Theme.separator

                            Column {
                                id: emptyColumn
                                anchors.centerIn: parent
                                width: parent.width - 40
                                spacing: 6

                                Text {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    text: dictList.totalCount === 0
                                          ? qsTr("还没有词典")
                                          : qsTr("没有匹配的词典")
                                    font.pixelSize: 14
                                    font.weight: Font.Medium
                                    color: Theme.label2
                                }

                                Text {
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    text: dictList.totalCount === 0
                                          ? qsTr("把 StarDict 词典（*.ifo + *.idx + *.dict）放进词典文件夹，然后点「重新扫描」。")
                                          : qsTr("换个关键词试试，或清空搜索框。")
                                    font.pixelSize: 12
                                    color: Theme.label3
                                    wrapMode: Text.Wrap
                                }

                                Text {
                                    visible: dictList.totalCount === 0
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    text: dictList.defaultFolder()
                                    font.family: "Consolas"
                                    font.pixelSize: 11
                                    color: Theme.label3
                                    elide: Text.ElideMiddle
                                }
                            }
                        }

                        // dictionary rows
                        Repeater {
                            model: win.dictItems

                            DictRow {}
                        }

                        // load errors
                        Rectangle {
                            visible: dictList.lastError.length > 0
                            width: parent.width
                            height: errorText.implicitHeight + 24
                            radius: 10
                            color: Qt.alpha(Theme.red, 0.10)
                            border.width: 1
                            border.color: Qt.alpha(Theme.red, 0.35)

                            Text {
                                id: errorText
                                x: 14
                                y: 12
                                width: parent.width - 28
                                text: qsTr("加载失败：\n") + dictList.lastError
                                font.pixelSize: 11
                                color: Theme.red
                                wrapMode: Text.Wrap
                            }
                        }
                    }

                    // ================= scan popup =================
                    Column {
                        visible: win.current === "scan"
                        width: parent.width
                        spacing: Metrics.cardGap

                        SettingsHeader { text: qsTr("取词") }

                        SettingsRow {
                            label: qsTr("启用取词弹窗")
                            hint: qsTr("在其他应用中复制单个单词时自动弹出（Ctrl+Alt+X 也可手动唤起）")

                            AquaToggle {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                checked: aqua.scanPopupEnabled
                                onClicked: aqua.scanPopupEnabled = checked
                            }
                        }

                        SettingsRow {
                            label: qsTr("自动隐藏")
                            hint: qsTr("鼠标离开弹窗 500ms 后自动关闭")

                            AquaToggle {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                checked: aqua.scanPopupAutoHide
                                onClicked: aqua.scanPopupAutoHide = checked
                            }
                        }

                        SettingsRow {
                            label: qsTr("连按 Ctrl+C 取词")
                            hint: qsTr("在别的应用里选中文本后连按两次 Ctrl+C 打开取词弹窗")

                            AquaToggle {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                checked: aqua.doubleCopyEnabled
                                onClicked: aqua.doubleCopyEnabled = checked
                            }
                        }

                        SettingsRow {
                            label: qsTr("全局热键")
                            hint: qsTr("系统级快捷键，按下即打开取词弹窗")

                            Row {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                spacing: 8

                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: aqua.scanHotkey
                                    font.family: "Consolas"
                                    font.pixelSize: 12
                                    color: Theme.label2
                                }

                                AquaButton {
                                    text: qsTr("修改")
                                    onClicked: capturePopup.open()
                                }
                            }
                        }

                        SettingsRow {
                            label: qsTr("测试")
                            hint: qsTr("用当前词条打开取词弹窗")

                            AquaButton {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                text: qsTr("打开弹窗")
                                onClicked: aqua.showScanPopup(lookup.currentWord)
                            }
                        }

                        Text {
                            width: parent.width
                            topPadding: 6
                            text: qsTr("说明：剪贴板监听与 Ctrl+C+C 只在本应用不在前台时生效；全局热键可在上方修改。")
                            font.pixelSize: 12
                            color: Theme.label3
                            wrapMode: Text.Wrap
                        }
                    }

                    // ================= shortcuts =================
                    Column {
                        visible: win.current === "shortcuts"
                        width: parent.width
                        spacing: Metrics.cardGap

                        SettingsHeader { text: qsTr("快捷键") }

                        SettingsRow { label: qsTr("聚焦查词框");    hint: "Ctrl+K" }
                        SettingsRow { label: qsTr("收藏当前词");    hint: "Ctrl+D" }
                        SettingsRow { label: qsTr("显示/隐藏侧栏"); hint: "Ctrl+B" }
                        SettingsRow { label: qsTr("朗读");          hint: "Alt+S" }
                        SettingsRow { label: qsTr("打开设置");      hint: "Ctrl+," }
                        SettingsRow { label: qsTr("取词弹窗");      hint: "Ctrl+Alt+X" }
                    }

                    // ================= semantic =================
                    Column {
                        visible: win.current === "semantic"
                        width: parent.width
                        spacing: Metrics.cardGap

                        SettingsHeader { text: qsTr("语义搜索") }

                        SettingsRow {
                            label: qsTr("提供方")
                            hint: qsTr("离线模型（可选包，约 130 MB）或在线向量接口")

                            AquaCombo {
                                width: 200
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                model: [qsTr("离线模型"), qsTr("在线接口")]
                                currentIndex: semantic.provider === "online" ? 1 : 0
                                onActivated: function (index) {
                                    semantic.provider = index === 1 ? "online" : "local";
                                }
                            }
                        }

                        SettingsRow {
                            label: qsTr("离线模型目录")
                            hint: semantic.modelDir.length > 0
                                  ? semantic.modelDir
                                  : qsTr("未配置：运行 scripts/download-semantic-model.ps1 后选择该目录")

                            Row {
                                spacing: 8
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter

                                AquaButton {
                                    text: qsTr("选择")
                                    onClicked: semanticFolderDialog.open()
                                }
                                AquaButton {
                                    text: qsTr("打开")
                                    enabled: semantic.modelDir.length > 0
                                    onClicked: Qt.openUrlExternally(
                                        "file:///" + semantic.modelDir)
                                }
                            }
                        }

                        SettingsRow {
                            label: qsTr("语义索引")
                            hint: semantic.statusText

                            AquaButton {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                text: semantic.busy ? qsTr("取消")
                                                    : (semantic.ready ? qsTr("重建索引")
                                                                      : qsTr("建立索引"))
                                primary: !semantic.busy
                                danger: semantic.busy
                                enabled: semantic.busy || semantic.modelDir.length > 0
                                         || semantic.provider === "online"
                                onClicked: {
                                    if (semantic.busy)
                                        semantic.cancel();
                                    else
                                        semantic.buildIndex();
                                }
                            }
                        }

                        SettingsRow {
                            label: qsTr("接口地址")
                            hint: qsTr("OpenAI 兼容 /embeddings 接口；其他向量服务可在此填入")
                            visible: semantic.provider === "online"

                            InputField {
                                id: endpointField
                                width: 200
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                text: semantic.endpoint
                                placeholder: "https://api.openai.com/v1/embeddings"
                                onCommitted: function (value) { semantic.endpoint = value; }
                            }
                        }

                        SettingsRow {
                            label: qsTr("API Key")
                            hint: qsTr("保存在本地 settings.ini；请勿在共享电脑上填写")
                            visible: semantic.provider === "online"

                            InputField {
                                id: apiKeyField
                                width: 200
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                text: semantic.apiKey
                                echoMode: TextInput.Password
                                placeholder: "sk-…"
                                onCommitted: function (value) { semantic.apiKey = value; }
                            }
                        }

                        SettingsRow {
                            label: qsTr("在线模型名")
                            hint: qsTr("服务端的 embedding 模型 id")
                            visible: semantic.provider === "online"

                            InputField {
                                id: remoteModelField
                                width: 200
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                text: semantic.remoteModel
                                placeholder: "text-embedding-3-small"
                                onCommitted: function (value) { semantic.remoteModel = value; }
                            }
                        }

                        SettingsRow {
                            label: qsTr("索引文件")
                            hint: semantic.indexInfo

                            AquaButton {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("清理索引")
                                danger: true
                                enabled: !semantic.busy
                                onClicked: semantic.clearIndex()
                            }
                        }

                        SettingsRow {
                            label: qsTr("连接测试")
                            hint: semantic.message.length > 0
                                  ? semantic.message
                                  : qsTr("用当前提供方发送一条测试请求（离线模型/在线接口均可）")

                            AquaButton {
                                anchors.right: parent.right
                                anchors.rightMargin: Metrics.rowPaddingX
                                anchors.verticalCenter: parent.verticalCenter
                                text: semantic.testing ? qsTr("测试中…") : qsTr("测试连接")
                                enabled: !semantic.testing
                                onClicked: semantic.testConnection()
                            }
                        }

                        SettingsRow {
                            label: qsTr("用法")
                            hint: qsTr("在搜索框输入 sem:<一句话或词>，例如 sem:心情很好、sem:walk slowly");
                        }
                    }

                    // ================= about =================
                    Column {
                        visible: win.current === "about"
                        width: parent.width
                        spacing: Metrics.cardGap

                        SettingsHeader { text: qsTr("关于") }

                        SettingsRow {
                            label: qsTr("GoldenDict++ · Aqua")
                            hint: qsTr("Apple 设计语言的词典外壳，方案 B（QML 外壳 + C++ 引擎）")
                        }

                        SettingsRow { label: qsTr("版本");          hint: aqua.version }
                        SettingsRow { label: qsTr("构建");          hint: aqua.buildDate }
                        SettingsRow { label: qsTr("Qt");            hint: aqua.qtVersion }
                        SettingsRow {
                            label: qsTr("词典")
                            hint: qsTr("%1 本 · %2 词条 · %3 个文件夹")
                                      .arg(dictList.totalCount).arg(dictList.totalWords)
                                      .arg(dictList.folders.length)
                        }
                        SettingsRow {
                            label: qsTr("引擎")
                            hint: qsTr("goldendict-ng 引擎（MDX/MDD/StarDict/DSL/XDXF/Dictd）· QtWebEngine 文章渲染")
                        }
                        SettingsRow {
                            label: qsTr("数据目录")
                            hint: dictList.defaultFolder()
                        }
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------------
    // inline components
    // ------------------------------------------------------------------
    component SettingsHeader: Text {
        topPadding: Metrics.gapXl
        bottomPadding: Metrics.gapM
        font.pixelSize: 13
        font.weight: Font.DemiBold
        color: Theme.label3
    }

    component InputField: Rectangle {
        id: fieldRoot
        property alias text: fieldInput.text
        property alias echoMode: fieldInput.echoMode
        property string placeholder: ""
        signal committed(string value)

        implicitHeight: 28
        implicitWidth: 200
        radius: 7
        color: Theme.fill
        border.width: 1
        border.color: fieldInput.activeFocus ? Theme.accent : Theme.separator

        TextInput {
            id: fieldInput
            anchors.left: parent.left
            anchors.leftMargin: 10
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            font.pixelSize: 12
            color: Theme.label
            selectByMouse: true
            clip: true
            onEditingFinished: fieldRoot.committed(text)
            Text {
                anchors.verticalCenter: parent.verticalCenter
                visible: fieldInput.text.length === 0
                text: fieldRoot.placeholder
                font.pixelSize: 12
                color: Theme.label3
            }
        }
    }

    component SettingsRow: Rectangle {
        id: rowRoot

        property string label: ""
        property string hint: ""

        width: parent ? parent.width : 400
        height: Math.max(Metrics.rowMinHeight, textColumn.implicitHeight + 26)
        radius: Metrics.cardRadius
        color: Theme.surface1
        border.width: 1
        border.color: Theme.separator

        // Left text block: main title above, subtitle below, 3px apart.
        Column {
            id: textColumn
            x: Metrics.rowPaddingX
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 200
            spacing: Metrics.hintGap

            Text {
                width: parent.width
                text: rowRoot.label
                font.pixelSize: 13
                color: Theme.label
                elide: Text.ElideRight
            }

            Text {
                width: parent.width
                visible: rowRoot.hint.length > 0
                text: rowRoot.hint
                font.pixelSize: 11
                color: Theme.label3
                elide: Text.ElideRight
                maximumLineCount: 3
                wrapMode: Text.Wrap
            }
        }
    }

    component FolderRow: Rectangle {
        id: folderRow

        required property int index
        required property string modelData

        width: parent ? parent.width : 400
        height: 44
        radius: 10
        color: Theme.surface1
        border.width: 1
        border.color: Theme.separator

        Rectangle {
            id: folderBadge
            x: 12
            anchors.verticalCenter: parent.verticalCenter
            width: 24
            height: 24
            radius: 6
            color: Theme.fill

            AquaIcon {
                anchors.centerIn: parent
                name: "book"
                color: Theme.label2
                iconSize: 14
            }
        }

        Text {
            anchors.left: folderBadge.right
            anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            width: parent.width - 210
            text: folderRow.modelData
            font.family: "Consolas"
            font.pixelSize: 12
            color: Theme.label
            elide: Text.ElideMiddle
        }

        Text {
            anchors.right: folderButtons.left
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: {
                dictList.revision; // dependency: refresh counts after rescan
                return qsTr("%1 本").arg(dictList.dictionaryCountInFolder(folderRow.modelData));
            }
            font.pixelSize: 11
            color: Theme.label3
        }

        Row {
            id: folderButtons
            anchors.right: parent.right
            anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6

            AquaButton {
                text: qsTr("打开")
                onClicked: dictList.openFolder(folderRow.modelData)
            }
            AquaButton {
                text: qsTr("移除")
                onClicked: dictList.removeFolderAt(folderRow.index)
            }
        }
    }

    component DictRow: Rectangle {
        id: dictRow

        required property var modelData

        width: parent ? parent.width : 400
        height: 58
        radius: 10
        color: Theme.surface1
        border.width: 1
        border.color: Theme.separator
        opacity: modelData.enabled ? 1 : 0.62

        Rectangle {
            id: dictDot
            x: 14
            y: 16
            width: 8
            height: 8
            radius: 4
            color: Theme[dictRow.modelData.colorKey] || Theme.label3
        }

        Text {
            x: 32
            y: 12
            width: parent.width - 220
            text: dictRow.modelData.name
            font.pixelSize: 13
            font.weight: Font.Medium
            color: Theme.label
            elide: Text.ElideRight
        }

        Text {
            x: 32
            y: 32
            width: parent.width - 220
            text: qsTr("%1 词 · %2").arg(dictRow.modelData.wordCount).arg(dictRow.modelData.size)
            font.pixelSize: 11
            color: Theme.label3
        }

        Text {
            x: 200
            y: 32
            width: parent.width - 390
            text: dictRow.modelData.path
            font.family: "Consolas"
            font.pixelSize: 11
            color: Theme.label3
            elide: Text.ElideMiddle
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            spacing: 8

            AquaIconButton {
                icon: "book"
                tooltip: qsTr("打开所在文件夹")
                iconSize: 15
                onClicked: dictList.openDictionaryFolder(dictRow.modelData.row)
            }

            AquaToggle {
                checked: dictRow.modelData.enabled
                onClicked: dictList.setEnabled(dictRow.modelData.row, checked)
            }
        }
    }

    component SearchField: Rectangle {
        id: searchRoot

        property alias text: searchInput.text
        property string placeholder: ""

        height: 34
        radius: 8
        color: searchInput.activeFocus ? Theme.window : Theme.fill
        border.width: searchInput.activeFocus ? 1.5 : 1
        border.color: searchInput.activeFocus ? Theme.accent
                                              : (Theme.dark ? "transparent" : Theme.hairline)

        AquaIcon {
            id: searchIcon
            x: 11
            anchors.verticalCenter: parent.verticalCenter
            name: "search"
            color: Theme.label3
            iconSize: 14
        }

        TextInput {
            id: searchInput
            anchors.left: searchIcon.right
            anchors.leftMargin: 8
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            font.pixelSize: 13
            color: Theme.label
            selectionColor: Theme.accent
            selectedTextColor: "#ffffff"
            selectByMouse: true
            clip: true

            Text {
                anchors.fill: parent
                verticalAlignment: Text.AlignVCenter
                visible: searchInput.text.length === 0
                text: searchRoot.placeholder
                font.pixelSize: 13
                color: Theme.label3
            }
        }
    }

    component AquaScroll: ScrollBar {
        width: 10
        background: Rectangle { color: "transparent" }
        contentItem: Rectangle {
            implicitWidth: 6
            radius: 3
            color: parent.pressed ? Theme.fillActive : Theme.fillHover
        }
    }

    component AquaToggle: Switch {
        id: toggleRoot

        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        rightPadding: 6

        indicator: Rectangle {
            implicitWidth: 44
            implicitHeight: 26
            radius: 13
            color: toggleRoot.checked ? Theme.accent : Theme.fill
            border.width: 1
            border.color: toggleRoot.checked ? Theme.accent : Theme.separator

            Rectangle {
                x: toggleRoot.checked ? parent.width - width - 3 : 3
                anchors.verticalCenter: parent.verticalCenter
                width: 22
                height: 22
                radius: 11
                color: "#ffffff"

                Behavior on x { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
            }
        }
    }

    // Hotkey capture dialog: press the desired combination (needs a modifier).
    Popup {
        id: capturePopup
        anchors.centerIn: Overlay.overlay
        width: 360
        height: 150
        modal: true
        padding: 0
        closePolicy: Popup.CloseOnEscape

        background: Rectangle {
            radius: 12
            color: Theme.surface1
            border.width: 1
            border.color: Theme.separator
        }

        onOpened: {
            captureHint.text = qsTr("按下新的组合键…");
            captureArea.forceActiveFocus();
        }

        function keyName(key) {
            if (key >= Qt.Key_A && key <= Qt.Key_Z)
                return String.fromCharCode(key);
            if (key >= Qt.Key_0 && key <= Qt.Key_9)
                return String.fromCharCode(key);
            if (key >= Qt.Key_F1 && key <= Qt.Key_F24)
                return "F" + (key - Qt.Key_F1 + 1);
            switch (key) {
            case Qt.Key_Space: return "Space";
            case Qt.Key_Up: return "Up";
            case Qt.Key_Down: return "Down";
            case Qt.Key_Left: return "Left";
            case Qt.Key_Right: return "Right";
            case Qt.Key_Home: return "Home";
            case Qt.Key_End: return "End";
            }
            return "";
        }

        Item {
            id: captureArea
            anchors.fill: parent
            focus: true

            Keys.onPressed: function (event) {
                event.accepted = true;
                if (event.key === Qt.Key_Escape) {
                    capturePopup.close();
                    return;
                }
                const name = capturePopup.keyName(event.key);
                if (name.length === 0)
                    return; // modifier-only press, keep waiting
                const mods = [];
                if (event.modifiers & Qt.ControlModifier)
                    mods.push("Ctrl");
                if (event.modifiers & Qt.AltModifier)
                    mods.push("Alt");
                if (event.modifiers & Qt.ShiftModifier)
                    mods.push("Shift");
                if (event.modifiers & Qt.MetaModifier)
                    mods.push("Win");
                if (mods.length === 0) {
                    captureHint.text = qsTr("请至少包含一个修饰键（Ctrl/Alt/Shift/Win）");
                    return;
                }
                const sequence = mods.join("+") + "+" + name;
                if (aqua.setScanHotkey(sequence)) {
                    capturePopup.close();
                } else {
                    captureHint.text = qsTr("%1 无效或已被占用").arg(sequence);
                }
            }

            Column {
                anchors.fill: parent
                anchors.margins: 18
                spacing: 10

                Text {
                    text: qsTr("设置全局热键")
                    font.pixelSize: 14
                    font.weight: Font.DemiBold
                    color: Theme.label
                }
                Text {
                    text: qsTr("当前：%1").arg(aqua.scanHotkey)
                    font.pixelSize: 12
                    color: Theme.label2
                }
                Text {
                    id: captureHint
                    text: qsTr("按下新的组合键…")
                    font.pixelSize: 12
                    color: Theme.label3
                }
            }
        }
    }


    // Compact stepper that replaces the stock SpinBox (which looked foreign in
    // the settings sheet): rounded field with −/+ zones and a centred value.
    component AquaSpin: Item {
        id: spinRoot
        property int value: 0
        property int from: 180
        property int to: 360
        property int stepSize: 12

        implicitWidth: 116
        implicitHeight: 28
        width: implicitWidth
        height: implicitHeight

        function apply(next) {
            const clamped = Math.max(spinRoot.from, Math.min(spinRoot.to, next));
            if (clamped !== spinRoot.value)
                spinRoot.value = clamped;
        }

        Rectangle {
            anchors.fill: parent
            radius: 7
            color: Theme.fill
            border.width: 1
            border.color: Theme.separator
        }

        Item {
            x: 2
            y: 2
            width: 28
            height: parent.height - 4

            Rectangle {
                anchors.fill: parent
                radius: 6
                color: minusArea.containsMouse && spinRoot.value > spinRoot.from
                       ? Theme.fillHover : "transparent"
            }
            Text {
                anchors.centerIn: parent
                text: "\u2212"
                font.pixelSize: 15
                color: spinRoot.value > spinRoot.from ? Theme.label : Theme.label3
            }
            MouseArea {
                id: minusArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                enabled: spinRoot.value > spinRoot.from
                onClicked: spinRoot.apply(spinRoot.value - spinRoot.stepSize)
            }
        }

        Text {
            anchors.centerIn: parent
            text: spinRoot.value
            font.pixelSize: 12
            font.family: "Consolas"
            color: Theme.label
        }

        Item {
            x: spinRoot.width - 30
            y: 2
            width: 28
            height: parent.height - 4

            Rectangle {
                anchors.fill: parent
                radius: 6
                color: plusArea.containsMouse && spinRoot.value < spinRoot.to
                       ? Theme.fillHover : "transparent"
            }
            Text {
                anchors.centerIn: parent
                text: "+"
                font.pixelSize: 15
                color: spinRoot.value < spinRoot.to ? Theme.label : Theme.label3
            }
            MouseArea {
                id: plusArea
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                enabled: spinRoot.value < spinRoot.to
                onClicked: spinRoot.apply(spinRoot.value + spinRoot.stepSize)
            }
        }
    }

    // Minimal ComboBox: same rounded field as the other settings controls, with
    // a rounded popup and hover-highlighted rows.
    component AquaCombo: ComboBox {
        id: combo
        implicitHeight: 28
        implicitWidth: 220
        font.pixelSize: 12
        hoverEnabled: true

        background: Rectangle {
            radius: 7
            color: combo.pressed ? Theme.fillActive
                 : (combo.hovered ? Theme.fillHover : Theme.fill)
            border.width: 1
            border.color: combo.activeFocus ? Theme.accent : Theme.separator
        }

        contentItem: Text {
            leftPadding: 10
            rightPadding: 26
            text: combo.displayText
            font.pixelSize: 12
            color: combo.enabled ? Theme.label : Theme.label3
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
        }

        indicator: Text {
            x: combo.width - width - 10
            y: (combo.height - height) / 2
            text: "\u25BE"
            font.pixelSize: 11
            color: Theme.label3
        }

        delegate: ItemDelegate {
            width: combo.width
            height: 26
            highlighted: combo.highlightedIndex === index
            contentItem: Text {
                leftPadding: 8
                text: model[combo.textRole] !== undefined
                      ? model[combo.textRole] : model.display
                font.pixelSize: 12
                color: Theme.label
                verticalAlignment: Text.AlignVCenter
                elide: Text.ElideRight
            }
            background: Rectangle {
                radius: 6
                color: parent.hovered || parent.highlighted ? Theme.fillHover : "transparent"
            }
        }

        popup: Popup {
            y: combo.height + 4
            width: combo.width
            padding: 4

            background: Rectangle {
                radius: 10
                color: Theme.surface1
                border.width: 1
                border.color: Theme.separator
            }
            contentItem: ListView {
                implicitHeight: contentHeight
                clip: true
                model: combo.popup.visible ? combo.delegateModel : null
                currentIndex: combo.highlightedIndex
            }
        }
    }
}