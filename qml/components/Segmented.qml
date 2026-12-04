import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GenXRace

// Material 3 segmented button. options is a list of labels; the chosen one shows a check.
Rectangle {
    id: seg

    property var options: []
    property int currentIndex: 0
    property string namePrefix: "segment"
    signal activated(int index)

    implicitHeight: 40
    implicitWidth: row.implicitWidth
    radius: height / 2
    color: "transparent"
    border.color: Theme.border
    border.width: 1
    clip: true

    RowLayout {
        id: row
        anchors.fill: parent
        spacing: 0

        Repeater {
            model: seg.options

            delegate: AbstractButton {
                id: option

                required property string modelData
                required property int index
                readonly property bool isOn: seg.currentIndex === index

                objectName: seg.namePrefix + modelData
                Layout.fillHeight: true
                implicitWidth: label.implicitWidth + (isOn ? 26 : 0) + 36
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                text: modelData
                Accessible.name: modelData
                Accessible.checked: isOn
                onClicked: {
                    seg.currentIndex = index
                    seg.activated(index)
                }

                background: Rectangle {
                    color: option.isOn ? Theme.accentSoft
                         : option.hovered || option.visualFocus ? Theme.tint(Theme.ink, 0.05) : "transparent"

                    Rectangle {
                        visible: option.index > 0
                        width: 1
                        height: parent.height
                        color: Theme.border
                    }
                }

                contentItem: Item {
                    RowLayout {
                        anchors.centerIn: parent
                        spacing: 6

                        MaterialIcon {
                            visible: option.isOn
                            name: "check_circle"
                            size: 18
                            color: Theme.accentStrong
                        }

                        Text {
                            id: label
                            text: option.modelData
                            color: option.isOn ? Theme.accentStrong : Theme.ink
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeText
                            font.weight: Font.DemiBold
                        }
                    }
                }
            }
        }
    }
}
