import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import GenXRace

// Push-to-talk, microphone, voice, appearance, the driver and their goals, how much the engineer
// talks, the Assetto Corsa folder and Claude Code.
Item {
    id: page
    objectName: "SettingsPage"

    readonly property var s: App.settings

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: Theme.pagePadH
        anchors.rightMargin: Theme.pagePadH
        anchors.topMargin: Theme.pagePadV
        anchors.bottomMargin: 0
        spacing: Theme.pageGap

        PageHeader {
            Layout.fillWidth: true
            title: "Settings"
            subtitle: "Saved to settings.ini next to your sessions"

            StatusChip {
                icon: "sports_motorsports"
                text: App.acStateText
                tone: App.acState === "waiting" ? "ink2" : "good"
            }

            StatusChip {
                icon: "headset_mic"
                text: App.engineerStateText
                tone: App.engineerState === "ready" || App.engineerState === "busy" ? "accent"
                    : App.engineerState === "off" ? "ink2" : "warning"
            }
        }

        ScrollView {
            id: scroll
            objectName: "settingsScroll"
            Layout.fillWidth: true
            Layout.fillHeight: true
            contentWidth: availableWidth
            clip: true

            RowLayout {
                width: scroll.availableWidth
                spacing: 16

                // Left column
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    spacing: 16

                    Card {
                        objectName: "pttCard"
                        Layout.fillWidth: true
                        title: "Push-to-talk"
                        icon: "mic"

                        Rectangle {
                            Layout.fillWidth: true
                            implicitHeight: 76
                            radius: 14
                            color: Theme.surface2

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 16
                                anchors.rightMargin: 16
                                spacing: 14

                                MaterialIcon {
                                    name: "sports_esports"
                                    size: 28
                                    color: Theme.ink2
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0

                                    Text {
                                        objectName: "pttButton"
                                        text: page.s.bindingButton ?? ""
                                        color: Theme.ink
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 18
                                        font.weight: Font.Bold
                                    }

                                    Text {
                                        Layout.fillWidth: true
                                        text: page.s.bindingDevice ?? ""
                                        color: Theme.ink2
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.sizeLabel
                                        elide: Text.ElideRight
                                    }
                                }

                                TextButton {
                                    objectName: "bindChange"
                                    kind: "filled"
                                    iconName: "sync"
                                    text: "Change"
                                    onClicked: bindDialog.open()
                                }
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            title: "Microphone"

                            ComboBox {
                                objectName: "micPicker"
                                Layout.preferredWidth: 300
                                model: ["Windows default"].concat(App.microphones)
                                currentIndex: Math.max(0, App.microphones.indexOf(page.s.mic ?? "") + 1)
                                onActivated: index => App.setSetting("mic", index === 0 ? "" : App.microphones[index - 1])
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            title: "Beep when listening"
                            caption: "A short tone when the button is pressed and released"

                            Switch {
                                objectName: "beepSwitch"
                                checked: page.s.beep ?? true
                                onToggled: App.setSetting("beep", checked)
                            }
                        }

                        Text {
                            visible: (App.voiceStatus.sttMissing ?? "").length > 0
                            Layout.fillWidth: true
                            text: "Push-to-talk is off until this file is there: " + (App.voiceStatus.sttMissing ?? "")
                            color: Theme.warning
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeLabel
                            wrapMode: Text.WrapAnywhere
                        }
                    }

                    Card {
                        objectName: "voiceCard"
                        Layout.fillWidth: true
                        title: "Voice"
                        icon: "record_voice_over"

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 12

                            ComboBox {
                                objectName: "voicePicker"
                                Layout.fillWidth: true
                                model: App.voices
                                textRole: "label"
                                currentIndex: page.s.voiceIndex ?? 0
                                onActivated: index => App.setSetting("voiceId", App.voices[index].id)
                            }

                            TextButton {
                                objectName: "voicePreview"
                                kind: "tonal"
                                iconName: "play_arrow"
                                text: "Preview"
                                onClicked: App.previewVoice()
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            title: "Volume"

                            Slider {
                                objectName: "volumeSlider"
                                Layout.preferredWidth: 260
                                from: 0.1
                                to: 1.0
                                value: page.s.volume ?? 0.85
                                onMoved: App.setSetting("volume", value)
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            title: "Speaking rate"

                            Slider {
                                objectName: "rateSlider"
                                Layout.preferredWidth: 260
                                from: 0.7
                                to: 1.4
                                value: page.s.rate ?? 1.0
                                onMoved: App.setSetting("rate", value)
                            }
                        }

                        Text {
                            visible: (App.voiceStatus.ttsMissing ?? "").length > 0
                            Layout.fillWidth: true
                            text: "Calls show as text only until this file is there: " + (App.voiceStatus.ttsMissing ?? "")
                            color: Theme.warning
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeLabel
                            wrapMode: Text.WrapAnywhere
                        }
                    }

                    Card {
                        objectName: "appearanceCard"
                        Layout.fillWidth: true
                        title: "Appearance"
                        icon: "contrast"

                        SettingRow {
                            Layout.fillWidth: true
                            title: "Theme"
                            caption: "System follows your Windows setting"

                            Segmented {
                                objectName: "themePicker"
                                namePrefix: "theme"
                                options: ["System", "Light", "Dark"]
                                currentIndex: ["system", "light", "dark"].indexOf(page.s.theme ?? "light")
                                onActivated: index => App.setSetting("theme", ["system", "light", "dark"][index])
                            }
                        }
                    }

                    Card {
                        objectName: "hudCard"
                        Layout.fillWidth: true
                        title: "HUD"
                        icon: "picture_in_picture_alt"

                        SettingRow {
                            Layout.fillWidth: true
                            title: "Show HUD"
                            caption: "Stays on top of Assetto Corsa in windowed or borderless mode. Clicks go through to the game."

                            Switch {
                                objectName: "hudSwitch"
                                checked: page.s.hudOn ?? false
                                onToggled: App.setSetting("hudOn", checked)
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            enabled: page.s.hudOn ?? false
                            title: "Layout"

                            Segmented {
                                objectName: "hudLayoutPicker"
                                namePrefix: "hudLayout"
                                options: ["Stacked", "Side by side"]
                                currentIndex: Math.max(0, ["stacked", "side"].indexOf(page.s.hudLayout ?? "stacked"))
                                onActivated: index => App.setSetting("hudLayout", ["stacked", "side"][index])
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            enabled: page.s.hudOn ?? false
                            title: "Position"

                            Segmented {
                                objectName: "hudPositionPicker"
                                namePrefix: "hudPosition"
                                options: ["Top left", "Top centre", "Top right", "Bottom centre"]
                                currentIndex: Math.max(0, ["topLeft", "topCentre", "topRight", "bottomCentre"].indexOf(page.s.hudPosition ?? "topLeft"))
                                onActivated: index => App.setSetting("hudPosition", ["topLeft", "topCentre", "topRight", "bottomCentre"][index])
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            enabled: page.s.hudOn ?? false
                            title: "Captions"
                            caption: "What the engineer says while it is spoken, and what it heard you ask"

                            Switch {
                                objectName: "hudCaptionsSwitch"
                                checked: page.s.hudCaptions ?? true
                                onToggled: App.setSetting("hudCaptions", checked)
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            enabled: page.s.hudOn ?? false
                            title: "Telemetry"
                            caption: "Speed, throttle and brake against your best lap"

                            Switch {
                                objectName: "hudTelemetrySwitch"
                                checked: page.s.hudTelemetry ?? true
                                onToggled: App.setSetting("hudTelemetry", checked)
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            enabled: page.s.hudOn ?? false
                            title: "Next corner"
                            caption: "The corner ahead and the last call for it"

                            Switch {
                                objectName: "hudCornerSwitch"
                                checked: page.s.hudCorner ?? true
                                onToggled: App.setSetting("hudCorner", checked)
                            }
                        }
                    }

                    Card {
                        objectName: "driverCard"
                        Layout.fillWidth: true
                        title: "Driver"
                        icon: "person"

                        SettingRow {
                            Layout.fillWidth: true
                            title: "Name to be called by"

                            TextField {
                                id: driverName
                                objectName: "driverName"
                                Layout.preferredWidth: 260
                                text: App.driver.name ?? ""
                                placeholderText: "Your name"
                                onEditingFinished: page.saveDriver()
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            title: "Experience"

                            ComboBox {
                                id: experience
                                objectName: "driverExperience"
                                Layout.preferredWidth: 260
                                model: ["New", "Club", "Experienced", "Pro"]
                                currentIndex: ["new", "club", "experienced", "pro"].indexOf(App.driver.experience ?? "club")
                                onActivated: page.saveDriver()
                            }
                        }

                        TextArea {
                            id: driverNotes
                            objectName: "driverNotes"
                            Layout.fillWidth: true
                            placeholderText: "Notes for the engineer, for example: I left-foot brake"
                            wrapMode: TextEdit.Wrap
                            text: App.driver.notes ?? ""
                            onEditingFinished: page.saveDriver()
                        }
                    }

                    Card {
                        objectName: "goalsCard"
                        Layout.fillWidth: true
                        title: "Goals"
                        icon: "flag"

                        Repeater {
                            model: App.goals

                            delegate: RowLayout {
                                required property var modelData
                                required property int index
                                objectName: "goal" + index
                                Layout.fillWidth: true
                                spacing: 10
                                opacity: modelData.status === "active" ? 1.0 : 0.6

                                MaterialIcon {
                                    name: modelData.status === "done" ? "check_circle"
                                        : modelData.status === "dropped" ? "cancel" : "radio_button_unchecked"
                                    size: 20
                                    color: modelData.status === "done" ? Theme.good : Theme.ink2
                                }

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 0

                                    Text {
                                        objectName: "goalTitle"
                                        Layout.fillWidth: true
                                        text: modelData.title
                                        color: Theme.ink
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.sizeBody
                                        font.strikeout: modelData.status === "dropped"
                                        elide: Text.ElideRight
                                    }

                                    Text {
                                        text: modelData.focus + ", " + modelData.status
                                        color: Theme.muted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.sizeCaption
                                    }
                                }

                                TextButton {
                                    visible: modelData.status === "active"
                                    kind: "text"
                                    text: "Done"
                                    onClicked: App.setGoalStatus(modelData.id, "done")
                                }

                                TextButton {
                                    visible: modelData.status === "active"
                                    kind: "text"
                                    tone: "critical"
                                    text: "Drop"
                                    onClicked: App.setGoalStatus(modelData.id, "dropped")
                                }

                                TextButton {
                                    visible: modelData.status !== "active"
                                    kind: "text"
                                    text: "Reopen"
                                    onClicked: App.setGoalStatus(modelData.id, "active")
                                }
                            }
                        }

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            ComboBox {
                                id: goalFocus
                                objectName: "goalFocus"
                                Layout.preferredWidth: 150
                                model: ["braking", "corner", "exit", "consistency", "tyres", "fuel", "racecraft", "other"]
                            }

                            TextField {
                                id: goalTitle
                                objectName: "goalNew"
                                Layout.fillWidth: true
                                placeholderText: "What you are working on"
                                onAccepted: page.addGoal()
                            }

                            TextButton {
                                objectName: "goalAdd"
                                kind: "tonal"
                                iconName: "add"
                                text: "Add"
                                enabled: goalTitle.text.trim().length > 0
                                onClicked: page.addGoal()
                            }
                        }
                    }
                }

                // Right column
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    Layout.alignment: Qt.AlignTop
                    spacing: 16

                    Card {
                        objectName: "engineerCard"
                        Layout.fillWidth: true
                        title: "Engineer"
                        icon: "headset_mic"

                        SettingRow {
                            Layout.fillWidth: true
                            title: "How much to talk"
                            caption: "Quiet keeps to the biggest gain per lap"

                            Segmented {
                                objectName: "verbosityPicker"
                                namePrefix: "verbosity"
                                options: ["Quiet", "Normal", "Detailed"]
                                currentIndex: ["quiet", "normal", "detailed"].indexOf(page.s.verbosity ?? "normal")
                                onActivated: index => App.setSetting("verbosity", ["quiet", "normal", "detailed"][index])
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            title: "Lap debrief from Claude"
                            caption: "Sent after every valid lap, spoken on the next straight"

                            Switch {
                                objectName: "debriefSwitch"
                                checked: page.s.debrief ?? true
                                onToggled: App.setSetting("debrief", checked)
                            }
                        }

                        SettingRow {
                            Layout.fillWidth: true
                            title: "Calls during the lap"
                            caption: "Corner calls worked out on this computer"

                            Switch {
                                objectName: "callsSwitch"
                                checked: page.s.calls ?? true
                                onToggled: App.setSetting("calls", checked)
                            }
                        }
                    }

                    Card {
                        objectName: "acCard"
                        Layout.fillWidth: true
                        title: "Assetto Corsa"
                        icon: "sports_motorsports"

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 10

                            TextField {
                                objectName: "acPath"
                                Layout.fillWidth: true
                                readOnly: true
                                text: App.acInstall.path ?? ""
                                placeholderText: "Install folder"
                            }

                            TextButton {
                                objectName: "acBrowse"
                                iconName: "folder_open"
                                text: "Browse"
                                onClicked: acPicker.open()
                            }
                        }

                        StatusChip {
                            objectName: "acCounts"
                            icon: App.acInstall.found ? "check_circle" : "error"
                            text: App.acInstall.text ?? ""
                            tone: App.acInstall.found ? "good" : "warning"
                        }
                    }

                    Card {
                        objectName: "claudeCard"
                        Layout.fillWidth: true
                        title: "Claude Code"
                        icon: "bolt"

                        RowLayout {
                            Layout.fillWidth: true

                            StatusChip {
                                objectName: "claudeStatus"
                                icon: App.engineerState === "ready" || App.engineerState === "busy" ? "check_circle"
                                    : App.engineerState === "off" ? "power_settings_new" : "error"
                                text: App.engineerState === "ready" || App.engineerState === "busy"
                                      ? "Connected, started with GenXRace" : App.engineerStateText
                                tone: App.engineerState === "ready" || App.engineerState === "busy" ? "good"
                                    : App.engineerState === "off" ? "ink2" : "warning"
                            }

                            Item { Layout.fillWidth: true }

                            TextButton {
                                objectName: "claudeRestart"
                                kind: "text"
                                iconName: "sync"
                                text: "Restart"
                                enabled: App.engineerOn
                                onClicked: App.restartEngineer()
                            }
                        }

                        Text {
                            Layout.fillWidth: true
                            visible: App.engineerState !== "ready" && App.engineerState !== "busy"
                            text: App.engineerDetail
                            color: Theme.ink2
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeLabel
                            wrapMode: Text.WordWrap
                        }

                        Text {
                            Layout.fillWidth: true
                            text: "Uses your own Claude login. Only lap summaries and your questions are sent; audio and raw telemetry stay on this computer."
                            color: Theme.ink2
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeLabel
                            wrapMode: Text.WordWrap
                        }
                    }
                }
            }
        }
    }

    function saveDriver() {
        App.saveDriver(driverName.text, ["new", "club", "experienced", "pro"][experience.currentIndex], driverNotes.text)
    }

    function addGoal() {
        if (goalTitle.text.trim().length === 0)
            return
        App.addGoal(goalFocus.currentText, goalTitle.text)
        goalTitle.text = ""
    }

    BindButtonDialog {
        id: bindDialog
        objectName: "bindDialog"
    }

    FolderDialog {
        id: acPicker
        title: "Pick the assettocorsa folder"
        onAccepted: App.setAcFolder(selectedFolder)
    }
}
