import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GenXRace

// Logo tile on top, then Live, Review, Sessions and Settings. The active one sits on a tonal pill.
Rectangle {
    id: rail

    property int currentIndex: 0

    readonly property var destinations: [
        { icon: "speed", label: "Live" },
        { icon: "show_chart", label: "Review" },
        { icon: "history", label: "Sessions" },
        { icon: "settings", label: "Settings" }
    ]

    implicitWidth: Theme.railWidth
    color: Theme.surface

    Rectangle {
        anchors.right: parent.right
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        width: 1
        color: Theme.border
    }

    ColumnLayout {
        anchors.top: parent.top
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.topMargin: 24
        spacing: 20

        Image {
            objectName: "railLogo"
            Layout.alignment: Qt.AlignHCenter
            Layout.preferredWidth: 52
            Layout.preferredHeight: 52
            Layout.bottomMargin: 8
            source: "qrc:/qt/qml/GenXRace/assets/genxrace-app-icon.png"
            sourceSize: Qt.size(256, 256)
            fillMode: Image.PreserveAspectFit
            mipmap: true
            smooth: true
            Accessible.name: "GenXRace"
        }

        Repeater {
            model: rail.destinations

            delegate: AbstractButton {
                id: item

                required property var modelData
                required property int index
                readonly property bool active: rail.currentIndex === index

                objectName: "nav" + modelData.label
                Layout.alignment: Qt.AlignHCenter
                implicitWidth: 72
                implicitHeight: column.implicitHeight
                hoverEnabled: true
                focusPolicy: Qt.StrongFocus
                text: modelData.label
                Accessible.name: modelData.label
                onClicked: rail.currentIndex = index

                contentItem: Item {}
                background: Item {}

                ColumnLayout {
                    id: column
                    anchors.horizontalCenter: parent.horizontalCenter
                    spacing: 4

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        implicitWidth: 60
                        implicitHeight: 32
                        radius: height / 2
                        color: item.active ? Theme.accentSoft
                             : (item.hovered || item.visualFocus) ? Theme.tint(Theme.ink, 0.06)
                             : "transparent"

                        MaterialIcon {
                            anchors.centerIn: parent
                            name: item.modelData.icon
                            color: item.active ? Theme.accentStrong : Theme.ink2
                        }
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: item.modelData.label
                        color: item.active ? Theme.ink : Theme.ink2
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.sizeCaption
                        font.weight: item.active ? Font.Bold : Font.DemiBold
                    }
                }
            }
        }
    }
}
