import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GenXRace

// A Material 3 dialog with scrim that asks before something cannot be undone.
Dialog {
    id: dialog

    property string heading
    property string body
    property string confirmText: "Delete"
    signal confirmed()

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 460
    modal: true
    dim: true
    padding: 28
    topPadding: 28

    Overlay.modal: Rectangle {
        color: Theme.tint(Theme.scrim, Theme.scrimOpacity)
    }

    background: Rectangle {
        radius: Theme.radiusDialog
        color: Theme.surfaceRaised
    }

    contentItem: ColumnLayout {
        spacing: 16

        Text {
            Layout.fillWidth: true
            text: dialog.heading
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: 22
            font.weight: Font.Bold
            wrapMode: Text.WordWrap
        }

        Text {
            Layout.fillWidth: true
            text: dialog.body
            color: Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
            wrapMode: Text.WordWrap
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 8
            spacing: 8

            TextButton {
                objectName: "confirmCancel"
                kind: "text"
                text: "Cancel"
                onClicked: dialog.close()
            }

            TextButton {
                objectName: "confirmAccept"
                kind: "filled"
                tone: "critical"
                text: dialog.confirmText
                onClicked: {
                    dialog.close()
                    dialog.confirmed()
                }
            }
        }
    }
}
