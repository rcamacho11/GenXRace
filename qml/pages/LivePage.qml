import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GenXRace

// Timing, sectors, tyres and the engineer feed, the Race engineer switch and the push-to-talk bar.
// Readable at a glance between runs; while driving, everything important is spoken.
Item {
    id: page
    objectName: "LivePage"

    readonly property var live: App.live

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pagePadH
        anchors.rightMargin: Theme.pagePadH
        anchors.topMargin: Theme.pagePadV
        anchors.bottomMargin: Theme.pagePadV
        spacing: Theme.pageGap

        PageHeader {
            Layout.fillWidth: true
            title: "Live"
            subtitle: page.live.subtitle ?? ""

            StatusChip {
                objectName: "acChip"
                icon: "sports_motorsports"
                text: App.acStateText
                tone: App.acState === "waiting" ? "ink2" : "good"
            }

            StatusChip {
                objectName: "engineerChip"
                icon: "headset_mic"
                text: App.engineerStateText
                tone: App.engineerState === "ready" || App.engineerState === "busy" ? "accent"
                    : App.engineerState === "off" ? "ink2"
                    : App.engineerState === "needs_login" || App.engineerState === "missing" ? "critical" : "warning"
            }

            EngineerSwitch {
                checked: App.engineerOn
                onToggled: on => App.engineerOn = on
            }
        }

        // Session strip
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 70
            radius: Theme.radiusCard
            color: Theme.surface
            border.color: Theme.border
            border.width: 1

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 20
                anchors.rightMargin: 20
                spacing: 28

                Repeater {
                    model: [
                        { icon: "directions_car", title: page.live.car ?? "", sub: page.live.carSub ?? "" },
                        { icon: "route", title: page.live.track ?? "", sub: page.live.trackSub ?? "" },
                        { icon: "partly_cloudy_day", title: page.live.weather ?? "", sub: "weather preset" },
                        { icon: "thermostat", title: page.live.temps ?? "", sub: "temperatures" },
                        { icon: "flag", title: page.live.grip ?? "", sub: "track surface" }
                    ]

                    delegate: RowLayout {
                        required property var modelData
                        spacing: 10

                        MaterialIcon {
                            name: modelData.icon
                            size: 22
                            color: Theme.accentStrong
                        }

                        ColumnLayout {
                            spacing: 0

                            Text {
                                text: modelData.title
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.sizeBody
                                font.weight: Font.DemiBold
                            }

                            Text {
                                text: modelData.sub
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.sizeCaption
                            }
                        }
                    }
                }

                Item {
                    Layout.fillWidth: true
                }

                StatusChip {
                    icon: "timer"
                    text: page.live.sessionChip ?? ""
                    tone: "accent"
                }
            }
        }

        // Timing tiles
        RowLayout {
            Layout.fillWidth: true
            spacing: 16

            Repeater {
                model: [
                    { name: "tileCurrent", label: "Current lap", key: "current" },
                    { name: "tileLast", label: "Last lap", key: "last" },
                    { name: "tileBest", label: "Best lap", key: "best" },
                    { name: "tileTheoretical", label: "Theoretical best", key: "theoretical" }
                ]

                delegate: StatTile {
                    required property var modelData
                    readonly property var tileData: page.live[modelData.key] ?? ({})

                    objectName: modelData.name
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    label: modelData.label
                    value: tileData.value ?? "-:--.---"
                    sub: tileData.sub ?? ""
                    valueColor: Theme[tileData.valueTone ?? "ink"] ?? Theme.ink
                    subColor: Theme[tileData.subTone ?? "ink2"] ?? Theme.ink2
                }
            }
        }

        // Sectors
        RowLayout {
            Layout.fillWidth: true
            spacing: 12

            Repeater {
                model: page.live.sectors ?? []

                delegate: SectorBar {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    label: modelData.label
                    value: modelData.value
                    note: modelData.note
                    tone: modelData.tone
                }
            }
        }

        // Feed and tyres
        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 16

            Card {
                objectName: "feedCard"
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.preferredWidth: 5
                title: "Engineer"
                icon: "headset_mic"

                // Race engineer off: the empty state.
                ColumnLayout {
                    objectName: "engineerOffState"
                    visible: !App.engineerOn
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    spacing: 10

                    Item { Layout.fillHeight: true }

                    Rectangle {
                        Layout.alignment: Qt.AlignHCenter
                        implicitWidth: 64
                        implicitHeight: 64
                        radius: 32
                        color: Theme.surface2

                        MaterialIcon {
                            anchors.centerIn: parent
                            name: "headset_off"
                            size: 30
                            color: Theme.muted
                        }
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        text: "Race engineer is off"
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: 18
                        font.weight: Font.Bold
                    }

                    Text {
                        Layout.alignment: Qt.AlignHCenter
                        Layout.maximumWidth: 480
                        horizontalAlignment: Text.AlignHCenter
                        text: "No calls, no push-to-talk, and Claude Code is stopped. Laps are still recorded, so Review and Sessions work as usual."
                        color: Theme.ink2
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.sizeText
                        wrapMode: Text.WordWrap
                    }

                    Item { Layout.fillHeight: true }
                }

                Text {
                    visible: App.engineerOn && App.feed.length === 0
                    Layout.fillWidth: true
                    text: "Calls, lap debriefs and your questions show here as they happen."
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.sizeText
                    wrapMode: Text.WordWrap
                }

                ListView {
                    objectName: "feedList"
                    visible: App.engineerOn
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    spacing: 18
                    model: App.feed
                    boundsBehavior: Flickable.StopAtBounds

                    delegate: EngineerFeedItem {
                        required property var modelData
                        width: ListView.view.width
                        source: modelData.source
                        meta: modelData.meta
                        time: modelData.time
                        text: modelData.text
                    }

                    ScrollBar.vertical: ScrollBar {}
                }
            }

            Card {
                objectName: "tyreCard"
                Layout.fillHeight: true
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: 2
                Layout.minimumWidth: 340
                Layout.maximumWidth: 420
                title: "Tyres"
                icon: "tire_repair"

                // Cells shrink to one line when the window is short.
                GridLayout {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    columns: 2
                    rowSpacing: 12
                    columnSpacing: 12

                    Repeater {
                        model: page.live.tyres ?? []

                        delegate: TyreCell {
                            required property var modelData
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.preferredWidth: 1
                            Layout.minimumHeight: 44
                            Layout.maximumHeight: 102
                            wheel: modelData.wheel
                            temp: modelData.temp
                            psi: modelData.psi
                            wear: modelData.wear
                            tone: modelData.tone
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: page.live.tyreWindow ?? ""
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.sizeCaption
                    wrapMode: Text.WordWrap
                }

                Item { Layout.fillHeight: true }
            }
        }

        PushToTalkBar {
            objectName: "pttBar"
            Layout.fillWidth: true
            mode: !App.engineerOn ? "off" : App.listening ? "listening" : "idle"
            text: page.live.pttText ?? ""
            device: page.live.pttDevice ?? ""
            voice: page.live.voiceName ?? ""
            note: App.listenNote
        }
    }
}
