import QtQuick
import QtQuick.Layouts
import GenXRace

// Page title and subtitle on the left; chips, switches or buttons on the right.
RowLayout {
    id: header

    property string title
    property string subtitle
    default property alias actions: actionsRow.data

    spacing: 12

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2

        Text {
            objectName: "pageTitle"
            Layout.fillWidth: true
            text: header.title
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeTitle
            font.weight: Font.Bold
            font.letterSpacing: -Theme.sizeTitle * 0.01
            elide: Text.ElideRight
            Accessible.role: Accessible.Heading
        }

        Text {
            Layout.fillWidth: true
            visible: header.subtitle.length > 0
            text: header.subtitle
            color: Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeText
            elide: Text.ElideRight
        }
    }

    RowLayout {
        id: actionsRow
        spacing: 12
    }
}
