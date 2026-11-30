import QtQuick
import QtQuick.Controls

// Unified-toolbar search capsule: magnifier + text input + scope segmented
// control + headword suggestions popup.
Item {
    id: root

    property alias text: input.text
    property alias inputItem: input
    property var suggestions: []
    property int modeIndex: 0
    property var modeItems: [qsTr("词库"), qsTr("全文"), qsTr("翻译")]

    signal accepted(string text)
    signal suggestionChosen(string word)
    signal modePicked(int index)
    signal textEdited()

    implicitHeight: 34

    onSuggestionsChanged: {
        if (root.suggestions.length > 0 && input.activeFocus && input.text.length > 0)
            popup.open();
        else
            popup.close();
    }

    Rectangle {
        id: capsule
        anchors.fill: parent
        radius: height / 2
        color: input.activeFocus ? Theme.window : Theme.fill
        border.width: input.activeFocus ? 1.5 : 1
        border.color: input.activeFocus ? Theme.accent : Theme.dark ? "transparent" : Theme.hairline
        Behavior on color { ColorAnimation { duration: 150 } }
    }

    AquaIcon {
        id: magnifier
        anchors.left: parent.left
        anchors.leftMargin: 13
        anchors.verticalCenter: parent.verticalCenter
        name: "search"
        color: Theme.label3
        iconSize: 15
    }

    TextInput {
        id: input
        anchors.left: magnifier.right
        anchors.leftMargin: 8
        anchors.right: segmented.left
        anchors.rightMargin: 6
        anchors.verticalCenter: parent.verticalCenter
        font.pixelSize: 14
        font.family: "Segoe UI"
        color: Theme.label
        selectionColor: Theme.accent
        selectedTextColor: "#ffffff"
        selectByMouse: true
        clip: true
        verticalAlignment: TextInput.AlignVCenter

        Text {
            anchors.fill: parent
            visible: input.text.length === 0 && !input.activeFocus
            text: qsTr("查词  ·  ⌘K")
            color: Theme.label3
            font.pixelSize: 14
            verticalAlignment: Text.AlignVCenter
        }

        onAccepted: root.accepted(input.text)
        onTextEdited: {
            root.textEdited();
            if (input.text.length === 0)
                popup.close();
        }
        Keys.onEscapePressed: popup.close()
    }

    AquaSegmented {
        id: segmented
        anchors.right: parent.right
        anchors.rightMargin: 3
        anchors.verticalCenter: parent.verticalCenter
        items: root.modeItems
        currentIndex: root.modeIndex
        onActivated: function (index) {
            root.modeIndex = index;
            root.modePicked(index);
        }
    }

    Popup {
        id: popup
        x: 0
        y: root.height + 8
        width: root.width
        height: suggestionColumn.implicitHeight + 12
        padding: 6
        closePolicy: Popup.CloseOnEscape | Popup.CloseOnPressOutside

        background: Rectangle {
            color: Theme.surface1
            border.color: Theme.separator
            radius: 11
        }

        contentItem: Column {
            id: suggestionColumn
            spacing: 2

            Repeater {
                model: root.suggestions

                Rectangle {
                    id: suggestionRow
                    required property int index
                    required property string modelData

                    width: popup.width - 12
                    height: 28
                    radius: 6
                    color: rowMouse.containsMouse ? Theme.fillHover : "transparent"

                    Row {
                        anchors.verticalCenter: parent.verticalCenter
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        spacing: 8

                        AquaIcon {
                            anchors.verticalCenter: parent.verticalCenter
                            name: "search"
                            color: Theme.label3
                            iconSize: 12
                        }
                        Text {
                            anchors.verticalCenter: parent.verticalCenter
                            text: suggestionRow.modelData
                            font.pixelSize: 13
                            color: Theme.label
                        }
                    }

                    MouseArea {
                        id: rowMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            popup.close();
                            root.suggestionChosen(suggestionRow.modelData);
                        }
                    }
                }
            }
        }
    }
}
