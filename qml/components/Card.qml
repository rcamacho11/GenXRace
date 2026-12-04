import QtQuick
import QtQuick.Layouts
import GenXRace

// Surface card, 16 px radius, hairline border, optional uppercase title with an icon.
// Children go below the header; headerRight holds items placed at the right of the title.
Rectangle {
    id: card

    property string title
    property string icon
    property int spacing: 14
    default property alias content: body.data
    property alias headerRight: headerRightRow.data

    implicitWidth: column.implicitWidth + 40
    implicitHeight: column.implicitHeight + 18 + 20
    radius: Theme.radiusCard
    color: Theme.surface
    border.color: Theme.border
    border.width: 1

    ColumnLayout {
        id: column
        anchors.fill: parent
        anchors.topMargin: 18
        anchors.leftMargin: 20
        anchors.rightMargin: 20
        anchors.bottomMargin: 20
        spacing: card.spacing

        RowLayout {
            visible: card.title.length > 0
            Layout.fillWidth: true
            spacing: 8

            MaterialIcon {
                visible: card.icon.length > 0
                name: card.icon
                size: 20
                color: Theme.accentStrong
            }

            Text {
                Layout.fillWidth: true
                text: card.title
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeLabel
                font.weight: Font.Bold
                font.capitalization: Font.AllUppercase
                font.letterSpacing: Theme.sizeLabel * 0.08
                elide: Text.ElideRight
                Accessible.role: Accessible.Heading
            }

            RowLayout {
                id: headerRightRow
                spacing: 8
            }
        }

        ColumnLayout {
            id: body
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: card.spacing
        }
    }
}
