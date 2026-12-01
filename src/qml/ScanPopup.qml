import QtQuick
import QtQuick.Window

// Scan popup — a floating, frameless card that mirrors the current article.
// (Global hotkey/clipboard hooks come later; this is the M4 shell.)
Window {
    id: pop

    property string word: scanLookup.currentWord
    // Warm-up: the first hotkey used to pay for native-window creation and the
    // first WebEngine load (~600-800 ms). This creates the window off-screen and
    // loads a tiny page once after startup so the first real popup is warm.
    property bool warmed: false
    readonly property string loadingText: qsTr("正在载入…")
    readonly property string warmHtml:
        "<html><body style='margin:0;background:transparent;display:flex;"
        + "align-items:center;justify-content:center;height:100vh;font-family:sans-serif;"
        + "color:#888;font-size:13px'>" + loadingText + "</body></html>"
    // True while the article for a newly selected word is being built.
    property bool pending: false

    width: 480
    height: 360
    // Tool window: never takes OS activation, so it cannot steal the keyboard
    // from the main window's search field.
    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
    color: "transparent"
    title: qsTr("Aqua 取词")
    visible: false

    x: (Screen.width - width) / 2
    y: Screen.height * 0.18

    Item {
        id: popupRoot
        anchors.fill: parent
        anchors.margins: 14

        // Soft layered shadow so the floating card does not need a hard border.
        Rectangle {
            anchors.fill: card
            anchors.margins: -1
            radius: card.radius + 1
            color: Theme.dark ? "#50000000" : "#28000000"
        }
        Rectangle {
            anchors.fill: card
            anchors.margins: -5
            radius: card.radius + 5
            color: Theme.dark ? "#30000000" : "#14000000"
        }

        Rectangle {
            id: card
            anchors.fill: parent
            radius: 14
            color: Theme.window
            border.width: 0

            Column {
                anchors.fill: parent
                anchors.margins: 1
                spacing: 0

                // ---- header ----
                Rectangle {
                    width: parent.width
                    height: 38
                    // Opaque: the popup window itself is transparent (rounded
                    // corners), so the translucent toolbar colour would let the
                    // desktop show through the header.
                    color: Theme.dark ? "#26262A" : "#F7F7F9"
                    topLeftRadius: 13
                    topRightRadius: 13

                    Row {
                        anchors.left: parent.left
                        anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8

                        Rectangle {
                            width: 7
                            height: 7
                            radius: 3.5
                            color: Theme.accent
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: pop.word.length > 0 ? pop.word : qsTr("取词")
                            font.pixelSize: 13
                            font.weight: Font.DemiBold
                            color: Theme.label
                        }
                    }

                    Row {
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 0

                        AquaIconButton {
                            icon: "forward"
                            tooltip: qsTr("在主窗口打开")
                            iconSize: 15
                            onClicked: {
                                lookup.submit(pop.word);
                                pop.close();
                                aqua.activateMainWindow();
                            }
                        }
                        AquaIconButton {
                            icon: "close"
                            tooltip: qsTr("关闭")
                            iconSize: 13
                            onClicked: pop.close()
                        }
                    }
                }

                // ---- article (leaves 12px for the rounded bottom corners) ----
                ArticleWeb {
                    width: parent.width
                    height: parent.height - 38 - 12
                    // Popup-specific top padding is baked into the HTML (no JS
                    // race); pageTopInset stays as a second line of defence.
                    pageHtml: pop.visible
                              ? (pop.pending ? pop.warmHtml
                                            : scanLookup.pageHtmlForInset(12))
                              : (pop.warmed ? pop.warmHtml : "")
                    pageTopInset: 12
                }

                Rectangle {
                    width: parent.width
                    height: 12
                    color: Theme.window
                    bottomLeftRadius: 13
                    bottomRightRadius: 13
                }
            }

            MouseArea {
                id: hover
                anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.NoButton
                onExited: if (aqua.scanPopupAutoHide) autoHideTimer.restart()
                onEntered: autoHideTimer.stop()
            }
        }
    }

    Timer {
        id: warmHideTimer
        interval: 250
        repeat: false
        onTriggered: pop.hide()
    }

    Timer {
        id: autoHideTimer
        interval: 500
        repeat: false
        onTriggered: if (aqua.scanPopupAutoHide) pop.close()
    }

    function warmUp() {
        if (warmed)
            return;
        const oldX = pop.x;
        const oldY = pop.y;
        pop.x = -20000;
        pop.y = -20000;
        warmed = true;
        pop.show();
        warmHideTimer.restart();
    }

    function openFor(word) {
        if (word === undefined || word === null || word.length === 0)
            word = scanLookup.currentWord;
        // Nothing to look up (empty selection and no current word): keep the
        // popup closed instead of flashing a blank/welcome card.
        if (word === undefined || word === null || word.length === 0)
            return;
        // Show the window first: building the article HTML and loading the web
        // view takes a few hundred ms, and the user should see the popup
        // immediately (it updates in place once the lookup is ready).
        const placement = aqua.scanPopupPlacement(pop.width, pop.height);
        if (placement && placement.x !== undefined) {
            pop.x = placement.x;
            pop.y = placement.y;
        }
        pending = word !== scanLookup.currentWord;
        pop.show();
        pop.raise();
        if (pending) {
            scanLookup.submit(word);
            pending = false;
        }
    }

    onClosing: autoHideTimer.stop()
}
