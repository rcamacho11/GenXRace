import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GenXRace

// Every session saved on this computer; opening one shows its review.
Item {
    id: page
    objectName: "SessionsPage"

    property var pending: ({})

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pagePadH
        anchors.rightMargin: Theme.pagePadH
        anchors.topMargin: Theme.pagePadV
        anchors.bottomMargin: Theme.pagePadV
        spacing: Theme.pageGap

        PageHeader {
            Layout.fillWidth: true
            title: "Sessions"
            subtitle: (App.sessionCount === 1 ? "1 session" : App.sessionCount + " sessions")
                      + " saved on this computer, " + App.databaseSize
                      + (App.readOnly ? ". Read only: this file comes from a newer GenXRace." : "")

            ComboBox {
                id: filter
                objectName: "trackFilter"
                Layout.preferredWidth: 220
                model: App.trackFilters
                textRole: "name"
                currentIndex: App.filterIndex
                onActivated: index => App.filterIndex = index
                Accessible.name: "Filter by track"
            }

            TextButton {
                objectName: "exportAll"
                iconName: "download"
                text: "Export all"
                enabled: App.sessionCount > 0
                onClicked: exportDialog.openAll()
            }

            TextButton {
                objectName: "deleteAll"
                iconName: "delete"
                tone: "critical"
                text: "Delete all"
                enabled: App.sessionCount > 0 && !App.readOnly
                onClicked: deleteAllDialog.open()
            }
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            radius: Theme.radiusCard
            color: Theme.surface
            border.color: Theme.border
            border.width: 1
            visible: App.sessions.length > 0

            ListView {
                id: list
                objectName: "sessionList"
                anchors.fill: parent
                anchors.margins: 20
                anchors.topMargin: 6
                anchors.bottomMargin: 6
                clip: true
                model: App.sessions
                boundsBehavior: Flickable.StopAtBounds
                ScrollBar.vertical: ScrollBar {}

                delegate: ItemDelegate {
                    id: row

                    required property var modelData
                    required property int index

                    objectName: "sessionRow" + index
                    width: ListView.view.width
                    height: 76
                    padding: 0
                    hoverEnabled: true
                    onClicked: App.openReview(modelData.id)
                    Accessible.name: modelData.track + ", " + modelData.sub + ", " + modelData.best

                    background: Rectangle {
                        color: row.hovered ? Theme.tint(Theme.ink, 0.03) : "transparent"

                        Rectangle {
                            visible: row.index > 0
                            width: parent.width
                            height: 1
                            color: Theme.border
                        }
                    }

                    contentItem: RowLayout {
                        spacing: 16

                        Rectangle {
                            implicitWidth: 44
                            implicitHeight: 44
                            radius: 12
                            color: Theme.accentSoft

                            MaterialIcon {
                                anchors.centerIn: parent
                                name: "route"
                                size: 22
                                color: Theme.accentStrong
                            }
                        }

                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 2

                            Text {
                                objectName: "sessionTrack"
                                Layout.fillWidth: true
                                text: row.modelData.track
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.sizeBody
                                font.weight: Font.DemiBold
                                elide: Text.ElideRight
                            }

                            Text {
                                Layout.fillWidth: true
                                text: row.modelData.sub + ", " + row.modelData.type.toLowerCase()
                                color: Theme.ink2
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.sizeLabel
                                elide: Text.ElideRight
                            }
                        }

                        StatusChip {
                            visible: row.modelData.carClass.length > 0
                            icon: "directions_car"
                            text: row.modelData.carClass
                            tone: "accent"
                        }

                        ColumnLayout {
                            Layout.preferredWidth: 130
                            spacing: 0

                            Text {
                                objectName: "sessionBest"
                                Layout.alignment: Qt.AlignRight
                                text: row.modelData.best
                                color: row.modelData.isPb ? Theme.best : row.modelData.hasBest ? Theme.ink : Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: row.modelData.hasBest ? 18 : Theme.sizeText
                                font.weight: Font.Bold
                                font.features: { "tnum": 1 }
                            }

                            Text {
                                objectName: row.modelData.isPb ? "pbMarker" : "bestMarker"
                                Layout.alignment: Qt.AlignRight
                                text: row.modelData.isPb ? "personal best" : "best lap"
                                visible: row.modelData.hasBest
                                color: row.modelData.isPb ? Theme.best : Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.sizeCaption
                            }
                        }

                        Text {
                            Layout.preferredWidth: 110
                            horizontalAlignment: Text.AlignRight
                            text: row.modelData.date
                            color: Theme.ink2
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeLabel
                        }

                        ToolButton {
                            objectName: "sessionMenu"
                            Accessible.name: "Session options"
                            contentItem: MaterialIcon {
                                name: "more_vert"
                                size: 20
                                color: Theme.ink2
                            }
                            onClicked: menu.popup()

                            Menu {
                                id: menu

                                MenuItem {
                                    text: "Open review"
                                    onTriggered: App.openReview(row.modelData.id)
                                }
                                MenuItem {
                                    text: "Export"
                                    onTriggered: exportDialog.openFor(row.modelData.id)
                                }
                                MenuItem {
                                    objectName: "menuDelete"
                                    text: "Delete"
                                    enabled: !App.readOnly
                                    onTriggered: {
                                        page.pending = row.modelData
                                        deleteDialog.open()
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }

        // Nothing saved yet.
        ColumnLayout {
            visible: App.sessions.length === 0
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            Item { Layout.fillHeight: true }

            MaterialIcon {
                Layout.alignment: Qt.AlignHCenter
                name: "history"
                size: 48
                color: Theme.muted
            }

            Text {
                objectName: "sessionsEmpty"
                Layout.alignment: Qt.AlignHCenter
                text: App.sessionCount > 0 ? "No sessions on this track" : "No sessions yet"
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: 18
                font.weight: Font.Bold
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: "Every drive in Assetto Corsa is saved here with its laps."
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeText
            }

            Item { Layout.fillHeight: true }
        }
    }

    ConfirmDialog {
        id: deleteDialog
        objectName: "deleteDialog"
        heading: "Delete this session?"
        body: "This deletes " + (page.pending.track ?? "") + " in the " + (page.pending.car ?? "") + " on "
              + (page.pending.dateLong ?? "") + ", with its laps and calls. It cannot be undone."
        onConfirmed: App.deleteSession(page.pending.id)
    }

    ConfirmDialog {
        id: deleteAllDialog
        objectName: "deleteAllDialog"
        heading: "Delete all sessions?"
        body: "This deletes all " + App.sessionCount + " sessions with their laps and calls. Your driver profile and goals stay. It cannot be undone."
        confirmText: "Delete all"
        onConfirmed: App.deleteAllSessions()
    }

    ExportDialog {
        id: exportDialog
    }
}
