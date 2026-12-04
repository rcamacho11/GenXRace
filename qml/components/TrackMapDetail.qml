import QtQuick
import QtQuick.Layouts
import GenXRace

// The panel beside the track map: the corner or sector under the pointer, its time against your
// best, its data (corners) or the corners in it (sectors), and what was said there on this lap.
Rectangle {
    id: panel

    property var segment: ({})
    property bool sectors: false

    function toneFor(rating) {
        return rating === "fastest" ? Theme.best
             : rating === "good" ? Theme.good
             : rating === "okay" ? Theme.warning
             : rating === "bad" ? Theme.critical
             : Theme.muted
    }

    readonly property color tone: toneFor(segment.rating ?? "none")

    implicitWidth: 420
    implicitHeight: column.implicitHeight + 28
    radius: 14
    color: Theme.surfaceRaised
    border.color: Theme.border
    border.width: 1

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.margins: 14
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        spacing: 12

        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            Rectangle {
                implicitWidth: 12
                implicitHeight: 12
                radius: 6
                color: panel.tone
            }

            Text {
                objectName: "trackMapDetailTitle"
                Layout.fillWidth: true
                text: panel.segment.name ?? ""
                color: Theme.ink
                font.family: Theme.fontFamily
                font.pixelSize: 18
                font.weight: Font.Bold
                elide: Text.ElideRight
            }

            Rectangle {
                implicitWidth: rateText.implicitWidth + 20
                implicitHeight: rateText.implicitHeight + 6
                radius: height / 2
                color: Theme.tint(panel.tone, Theme.tintOpacity)

                Text {
                    id: rateText
                    anchors.centerIn: parent
                    text: panel.segment.ratingLabel ?? ""
                    color: panel.tone
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.sizeCaption
                    font.weight: Font.DemiBold
                }
            }
        }

        Text {
            Layout.fillWidth: true
            text: panel.segment.summary ?? ""
            color: Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
            font.features: { "tnum": 1 }
            wrapMode: Text.WordWrap
        }

        // Corners: brake point, minimum speed, full throttle, each against your best.
        RowLayout {
            visible: !panel.sectors
            Layout.fillWidth: true
            spacing: 16

            Repeater {
                model: panel.sectors ? [] : (panel.segment.metrics ?? [])

                delegate: ColumnLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    Layout.preferredWidth: 1
                    spacing: 2

                    Text {
                        text: modelData.label
                        color: Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        font.weight: Font.Bold
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: 0.8
                    }

                    Text {
                        text: modelData.value
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: 16
                        font.weight: Font.Bold
                        font.features: { "tnum": 1 }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: modelData.sub
                        color: Theme.ink2
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.sizeCaption
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }

        // Corners: the line against the AI racing line, close up, when the layout has one.
        RowLayout {
            id: lineView
            objectName: "trackMapLine"
            readonly property var line: panel.sectors ? ({}) : (panel.segment.line ?? ({}))
            visible: (line.rows ?? []).length > 0
            Layout.fillWidth: true
            spacing: 14

            Rectangle {
                implicitWidth: 128
                implicitHeight: 112
                radius: 10
                color: Theme.surface
                border.color: Theme.border
                border.width: 1

                TrackMapItem {
                    anchors.fill: parent
                    anchors.margins: 4
                    closed: false
                    outline: lineView.line.outline ?? []
                    reference: lineView.line.reference ?? []
                    marks: lineView.line.marks ?? []
                    baseColor: panel.tone
                    referenceColor: Theme.ink
                    markColor: Theme.critical
                    lineWidth: 5
                }
            }

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 4

                Text {
                    text: "Line"
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    font.weight: Font.Bold
                    font.capitalization: Font.AllUppercase
                    font.letterSpacing: 0.8
                }

                Repeater {
                    model: lineView.line.rows ?? []

                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 8

                        Text {
                            Layout.preferredWidth: 56
                            text: modelData.label
                            color: Theme.ink2
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeText
                        }

                        Text {
                            Layout.fillWidth: true
                            text: modelData.value
                            color: modelData.off ? Theme.critical : Theme.ink
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeText
                            font.weight: Font.DemiBold
                            font.features: { "tnum": 1 }
                            elide: Text.ElideRight
                        }
                    }
                }

                Text {
                    Layout.fillWidth: true
                    text: "Your lap against the AI line, thin"
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.sizeCaption
                    wrapMode: Text.WordWrap
                }
            }
        }

        // Sectors: the corners in this sector.
        ColumnLayout {
            visible: panel.sectors
            Layout.fillWidth: true
            spacing: 6

            Text {
                text: "Corners in this sector"
                color: Theme.muted
                font.family: Theme.fontFamily
                font.pixelSize: 11
                font.weight: Font.Bold
                font.capitalization: Font.AllUppercase
                font.letterSpacing: 0.8
            }

            Repeater {
                model: panel.sectors ? (panel.segment.corners ?? []) : []

                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 8

                    Rectangle {
                        implicitWidth: 8
                        implicitHeight: 8
                        radius: 4
                        color: panel.toneFor(modelData.rating)
                    }

                    Text {
                        Layout.fillWidth: true
                        text: modelData.name
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.sizeText
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                    }

                    Text {
                        text: modelData.text
                        color: Theme.ink2
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.sizeText
                        font.features: { "tnum": 1 }
                    }
                }
            }
        }

        Rectangle {
            Layout.fillWidth: true
            implicitHeight: 1
            color: Theme.border
        }

        Text {
            text: "What the engineer said"
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: 11
            font.weight: Font.Bold
            font.capitalization: Font.AllUppercase
            font.letterSpacing: 0.8
        }

        Text {
            visible: (panel.segment.calls ?? []).length === 0
            Layout.fillWidth: true
            text: "Nothing was said about this on this lap."
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
            wrapMode: Text.WordWrap
        }

        Repeater {
            model: panel.segment.calls ?? []

            delegate: RowLayout {
                required property var modelData
                Layout.fillWidth: true
                spacing: 10

                MaterialIcon {
                    Layout.alignment: Qt.AlignTop
                    name: modelData.source === "Coach" ? "bolt" : modelData.source === "You" ? "mic" : "headset_mic"
                    size: 18
                    color: Theme.accentStrong
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6

                        Text {
                            text: modelData.source
                            color: Theme.ink2
                            font.family: Theme.fontFamily
                            font.pixelSize: 11
                            font.weight: Font.Bold
                            font.capitalization: Font.AllUppercase
                            font.letterSpacing: 0.8
                        }

                        Text {
                            Layout.fillWidth: true
                            text: modelData.meta
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeCaption
                        }

                        Text {
                            text: modelData.time
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.sizeCaption
                            font.features: { "tnum": 1 }
                        }
                    }

                    Text {
                        Layout.fillWidth: true
                        text: modelData.text
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.sizeText
                        wrapMode: Text.WordWrap
                    }
                }
            }
        }
    }
}
