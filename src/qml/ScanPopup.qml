import QtQuick
import QtQuick.Window

// Scan popup — a floating, frameless card that mirrors the current article.
// (Global hotkey/clipboard hooks come later; this is the M4 shell.)
Window {
    id: pop

    property string word: lookup.currentWord

    width: 480
    height: 360
    // Tool window: never takes OS activation, so it cannot steal the keyboard\n    // from the main window's search field.\n    flags: Qt.Tool | Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint | Qt.WindowDoesNotAcceptFocus
    color: "transparent"
    title: qsTr("Aqua 取词")
    visible: false

    x: (Screen.width - width) / 2
    y: Screen.height * 0.18

    Rectangle {
        id: card
        anchors.fill: parent
        radius: 14
        color: Theme.window
        border.width: 1
        border.color: Theme.separator

        Column {
            anchors.fill: parent
            anchors.margins: 1
            spacing: 0

            // ---- header ----
            Rectangle {
                width: parent.width
                height: 38
                color: Theme.toolbar
                topLeftRadius: 14
                topRightRadius: 14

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

            // ---- article ----
            ArticleWeb {
                width: parent.width
                height: parent.height - 38
                pageHtml: pop.visible ? lookup.pageHtml : ""
                pageTopInset: 12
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

    Timer {
        id: autoHideTimer
        interval: 500
        repeat: false
        onTriggered: if (aqua.scanPopupAutoHide) pop.close()
    }

    function openFor(word) {
        if (word !== undefined && word.length > 0 && word !== lookup.currentWord)
            lookup.submit(word);
        pop.show();
        pop.raise();
        pop.requestActivate();
    }

    onClosing: autoHideTimer.stop()
}
