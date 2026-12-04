import QtQuick
import QtQuick.Layouts
import GenXRace

// A setting: title and an optional caption on the left, the control on the right.
RowLayout {
    id: row

    property string title
    property string caption
    default property alias control: controlSlot.data

    spacing: 16

    ColumnLayout {
        Layout.fillWidth: true
        spacing: 2

        Text {
            Layout.fillWidth: true
            text: row.title
            color: Theme.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeBody
            font.weight: Font.DemiBold
            elide: Text.ElideRight
        }

        Text {
            Layout.fillWidth: true
            visible: row.caption.length > 0
            text: row.caption
            color: Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: Theme.sizeLabel
            wrapMode: Text.WordWrap
        }
    }

    RowLayout {
        id: controlSlot
        spacing: 8
    }
}
