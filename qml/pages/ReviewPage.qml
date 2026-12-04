import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GenXRace

// After the session: lap times, a trace against the best lap, where the time went, the
// engineer's debrief and the driver's notes.
Item {
    id: page
    objectName: "ReviewPage"

    readonly property var review: App.review
    readonly property bool hasSession: review.hasSession ?? false

    // Leaving Review stops the debrief.
    onVisibleChanged: {
        if (!visible)
            App.stopDebrief()
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pagePadH
        anchors.rightMargin: Theme.pagePadH
        anchors.topMargin: Theme.pagePadV
        anchors.bottomMargin: Theme.pagePadV
        spacing: Theme.pageGap

        PageHeader {
            Layout.fillWidth: true
            title: "Session review"
            subtitle: page.review.subtitle ?? ""

            TextButton {
                objectName: "reviewExport"
                visible: page.hasSession
                iconName: "folder_open"
                text: "Export CSV"
                onClicked: exportDialog.openFor(page.review.sessionId)
            }
        }

        // Everything under the header scrolls, like Settings: a long debrief makes the page taller.
        ScrollView {
            id: scroll
            objectName: "reviewScroll"
            visible: page.hasSession
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            ColumnLayout {
                width: scroll.availableWidth
                spacing: Theme.pageGap

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    Repeater {
                        model: [
                            { name: "reviewBest", label: "Best lap", key: "best" },
                            { name: "reviewTheoretical", label: "Theoretical best", key: "theoretical" },
                            { name: "reviewAverage", label: "Average", key: "average" },
                            { name: "reviewConsistency", label: "Consistency", key: "consistency" }
                        ]

                        delegate: StatTile {
                            required property var modelData
                            readonly property var tileData: page.review[modelData.key] ?? ({})

                            objectName: modelData.name
                            Layout.fillWidth: true
                            Layout.preferredWidth: 1
                            label: modelData.label
                            value: tileData.value ?? ""
                            sub: tileData.sub ?? ""
                            valueColor: Theme[tileData.valueTone ?? "ink"] ?? Theme.ink
                            subColor: Theme[tileData.subTone ?? "ink2"] ?? Theme.ink2
                        }
                    }
                }

                // The charts keep the height they have in Figma; the page scrolls below them.
                RowLayout {
                    Layout.fillWidth: true
                    Layout.preferredHeight: 313
                    spacing: 16

                    Card {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 5
                        title: "Lap times"
                        icon: "bar_chart"

                        LapChart {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            laps: page.review.laps ?? []
                            minS: page.review.chartMinS ?? 0
                            maxS: page.review.chartMaxS ?? 1
                            selectedLap: page.review.selectedLap ?? -1
                            onLapClicked: lap => App.selectReviewLap(lap)
                        }
                    }

                    Card {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 7
                        title: page.review.traceTitle ?? "Trace"
                        icon: "compare_arrows"
                        headerRight: [
                            Segmented {
                                id: channelPicker
                                objectName: "traceChannel"
                                namePrefix: "trace"
                                options: ["Speed", "Brake", "Throttle"]
                            }
                        ]

                        TraceChart {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            review: page.review
                            channel: channelPicker.currentIndex
                        }
                    }
                }

                // The selected lap's line, each corner or sector coloured against your best.
                TrackMap {
                    objectName: "trackMapCard"
                    Layout.fillWidth: true
                    mapData: page.review.trackMap ?? ({})
                }

                // As tall as the taller card: the debrief grows with its text.
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 16

                    Card {
                        objectName: "timeTable"
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 7
                        title: "Where the time went"
                        icon: "trending_down"

                        GridLayout {
                            Layout.fillWidth: true
                            columns: 4
                            columnSpacing: 20
                            rowSpacing: 0

                            Repeater {
                                model: ["Corner", "Lost", "Cause", "What the data shows"]

                                delegate: Text {
                                    required property string modelData
                                    Layout.bottomMargin: 8
                                    Layout.fillWidth: modelData === "What the data shows"
                                    text: modelData
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                    font.weight: Font.Bold
                                    font.capitalization: Font.AllUppercase
                                    font.letterSpacing: 0.8
                                }
                            }

                            Repeater {
                                model: {
                                    const cells = []
                                    for (const row of (page.review.corners ?? [])) {
                                        cells.push({ text: row.corner, tone: "ink", bold: true })
                                        cells.push({ text: row.lost, tone: "critical", bold: true })
                                        cells.push({ text: row.cause, tone: "ink2", bold: false })
                                        cells.push({ text: row.detail, tone: "ink", bold: false })
                                    }
                                    return cells
                                }

                                delegate: Text {
                                    required property var modelData
                                    required property int index
                                    Layout.fillWidth: index % 4 === 3
                                    Layout.topMargin: 10
                                    Layout.bottomMargin: 10
                                    text: modelData.text
                                    color: Theme[modelData.tone]
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.sizeText
                                    font.weight: modelData.bold ? Font.DemiBold : Font.Normal
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        Text {
                            visible: (page.review.corners ?? []).length === 0
                            Layout.fillWidth: true
                            text: "No corner lost time on this lap against the best lap."
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeText
                            wrapMode: Text.WordWrap
                        }

                        Item { Layout.fillHeight: true }
                    }

                    Card {
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        Layout.preferredWidth: 5
                        title: "Engineer debrief"
                        icon: "headset_mic"

                        ColumnLayout {
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            spacing: 12

                            Text {
                                objectName: "debriefText"
                                Layout.fillWidth: true
                                text: page.review.debrief ?? ""
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.sizeBody
                                lineHeight: 1.25
                                wrapMode: Text.WordWrap
                            }

                            RowLayout {
                                spacing: 8

                                TextButton {
                                    objectName: "askFollowUp"
                                    kind: "tonal"
                                    iconName: "mic"
                                    text: "Ask a follow-up"
                                    enabled: App.engineerOn
                                    onClicked: askField.visible = !askField.visible
                                }

                                // Play aloud turns into Pause while the debrief plays.
                                TextButton {
                                    readonly property bool playing: App.debriefPlayback === "playing"

                                    objectName: "playAloud"
                                    kind: "text"
                                    iconName: playing ? "pause" : "play_arrow"
                                    text: playing ? "Pause" : "Play aloud"
                                    onClicked: playing ? App.pauseDebrief() : App.playDebrief()
                                }
                            }

                            TextField {
                                id: askField
                                objectName: "askField"
                                visible: false
                                Layout.fillWidth: true
                                placeholderText: "Type your question and press Enter"
                                onAccepted: {
                                    App.askEngineer(text)
                                    text = ""
                                    visible = false
                                }
                            }

                            Text {
                                Layout.topMargin: 6
                                text: "Notes"
                                color: Theme.ink2
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.sizeLabel
                                font.weight: Font.Bold
                                font.capitalization: Font.AllUppercase
                                font.letterSpacing: 1
                            }

                            TextArea {
                                id: notes
                                objectName: "sessionNotes"
                                Layout.fillWidth: true
                                placeholderText: "What you felt that the data cannot show"
                                wrapMode: TextEdit.Wrap
                                text: page.review.notes ?? ""
                                onEditingFinished: {
                                    if (text !== (page.review.notes ?? ""))
                                        App.saveNotes(page.review.sessionId, text)
                                }
                            }

                            // Keeps the text at the top when the time table makes the row taller.
                            Item { Layout.fillHeight: true }
                        }
                    }
                }
            }
        }

        // No session yet.
        ColumnLayout {
            visible: !page.hasSession
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            Item { Layout.fillHeight: true }

            MaterialIcon {
                Layout.alignment: Qt.AlignHCenter
                name: "show_chart"
                size: 48
                color: Theme.muted
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: "Nothing to review yet"
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: 18
                font.weight: Font.Bold
            }

            Text {
                Layout.alignment: Qt.AlignHCenter
                text: "Drive a few laps in Assetto Corsa. The session opens here when you go back to the menu."
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeText
            }

            Item { Layout.fillHeight: true }
        }
    }

    ExportDialog {
        id: exportDialog
    }
}
