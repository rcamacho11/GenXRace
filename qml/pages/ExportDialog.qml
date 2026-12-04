import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import GenXRace

// Export one session, or all of them, as JSON and CSV into a folder the driver picks.
Dialog {
    id: dialog

    property var sessionId: 0 // 0 exports every session
    property url folder: App.defaultExportFolder()

    function openFor(id) {
        sessionId = id
        open()
    }

    function openAll() {
        sessionId = 0
        open()
    }

    parent: Overlay.overlay
    anchors.centerIn: parent
    width: 540
    modal: true
    dim: true
    padding: 28

    Overlay.modal: Rectangle {
        color: Theme.tint(Theme.scrim, Theme.scrimOpacity)
    }

    background: Rectangle {
        radius: Theme.radiusDialog
        color: Theme.surfaceRaised
    }

    FolderDialog {
        id: picker
        title: "Export to"
        currentFolder: dialog.folder
        onAccepted: dialog.folder = selectedFolder
    }

    contentItem: ColumnLayout {
        spacing: 16

        Text {
            Layout.fillWidth: true
            text: dialog.sessionId > 0 ? "Export this session" : "Export all sessions"
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: 22
            font.weight: Font.Bold
        }

        Text {
            Layout.fillWidth: true
            text: "A JSON file with the session, its laps, sectors, tyres, corners and calls, and a CSV with one row per lap."
            color: Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
            wrapMode: Text.WordWrap
        }

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            TextField {
                id: path
                objectName: "exportFolder"
                Layout.fillWidth: true
                readOnly: true
                text: decodeURIComponent(dialog.folder.toString().replace(/^file:\/{2,3}/, ""))
            }

            TextButton {
                iconName: "folder_open"
                text: "Browse"
                onClicked: picker.open()
            }
        }

        CheckBox {
            id: samples
            objectName: "exportSamples"
            text: "Also write every lap's samples, one CSV per lap (every 5 m)"
        }

        RowLayout {
            Layout.alignment: Qt.AlignRight
            spacing: 8

            TextButton {
                kind: "text"
                text: "Cancel"
                onClicked: dialog.close()
            }

            TextButton {
                objectName: "exportAccept"
                kind: "filled"
                iconName: "download"
                text: "Export"
                onClicked: {
                    if (dialog.sessionId > 0)
                        App.exportSession(dialog.sessionId, dialog.folder, samples.checked)
                    else
                        App.exportAll(dialog.folder, samples.checked)
                    dialog.close()
                }
            }
        }
    }
}
