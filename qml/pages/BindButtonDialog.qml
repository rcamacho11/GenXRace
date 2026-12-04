import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GenXRace

// Press any button on any device (wheel, button box, controller or keyboard) to make it
// push-to-talk.
Dialog {
    id: dialog

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 480
    modal: true
    dim: true
    padding: 28
    closePolicy: Popup.CloseOnEscape

    onOpened: App.beginBind()
    onRejected: App.cancelBind()

    Overlay.modal: Rectangle {
        color: Theme.tint(Theme.scrim, Theme.scrimOpacity)
    }

    background: Rectangle {
        radius: Theme.radiusDialog
        color: Theme.surfaceRaised
    }

    contentItem: ColumnLayout {
        spacing: 16

        Rectangle {
            Layout.alignment: Qt.AlignHCenter
            implicitWidth: 88
            implicitHeight: 88
            radius: 44
            color: Theme.accentSoft

            MaterialIcon {
                anchors.centerIn: parent
                name: "sports_esports"
                size: 40
                color: Theme.accentStrong
            }
        }

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: "Press the button you want for push-to-talk"
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: 22
            font.weight: Font.Bold
            wrapMode: Text.WordWrap
        }

        Text {
            Layout.fillWidth: true
            horizontalAlignment: Text.AlignHCenter
            text: "Any button on any controller, wheel, button box or keyboard. Hold it to talk, let go to send."
            color: Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
            wrapMode: Text.WordWrap
        }

        StatusChip {
            objectName: "bindCandidate"
            Layout.alignment: Qt.AlignHCenter
            icon: App.bindCandidate.length > 0 ? "check_circle" : "hourglass_empty"
            text: App.bindCandidate.length > 0 ? App.bindCandidate : "Waiting for a button"
            tone: App.bindCandidate.length > 0 ? "good" : "ink2"
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            Layout.topMargin: 6
            spacing: 8

            TextButton {
                objectName: "bindCancel"
                kind: "text"
                text: "Cancel"
                onClicked: dialog.reject()
            }

            TextButton {
                objectName: "bindAccept"
                kind: "filled"
                text: "Use this button"
                enabled: App.bindCandidate.length > 0
                onClicked: {
                    App.acceptBind()
                    dialog.close()
                }
            }
        }
    }
}
