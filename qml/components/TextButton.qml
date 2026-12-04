import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import GenXRace

// Material 3 button: "filled", "tonal", "outlined" or "text", with an optional leading icon.
AbstractButton {
    id: button

    property string iconName
    property string kind: "outlined"
    property string tone: "accent" // "accent" or "critical"

    readonly property color toneColor: tone === "critical" ? Theme.critical : Theme.accentStrong
    readonly property color contentColor: !enabled ? Theme.muted
                                        : kind === "filled" ? Theme.onAccent
                                        : toneColor

    implicitHeight: 40
    implicitWidth: row.implicitWidth + (kind === "text" ? 24 : 40)
    hoverEnabled: true
    focusPolicy: Qt.StrongFocus
    Accessible.name: text

    background: Rectangle {
        radius: height / 2
        color: {
            if (!button.enabled)
                return button.kind === "filled" || button.kind === "tonal" ? Theme.surface2 : "transparent"
            if (button.kind === "filled")
                return button.down ? Qt.darker(button.toneColor, 1.1) : button.toneColor
            if (button.kind === "tonal")
                return button.hovered ? Qt.darker(Theme.accentSoft, 1.04) : Theme.accentSoft
            return button.hovered || button.visualFocus ? Theme.tint(button.toneColor, 0.08) : "transparent"
        }
        border.width: button.kind === "outlined" ? 1 : 0
        border.color: button.visualFocus ? button.toneColor : Theme.border
    }

    contentItem: Item {
        implicitWidth: row.implicitWidth
        implicitHeight: row.implicitHeight

        RowLayout {
            id: row
            anchors.centerIn: parent
            spacing: 8

            MaterialIcon {
                visible: button.iconName.length > 0
                name: button.iconName
                size: 18
                color: button.contentColor
            }

            Text {
                text: button.text
                color: button.contentColor
                font.family: Theme.fontFamily
                font.pixelSize: Theme.sizeText
                font.weight: Font.DemiBold
            }
        }
    }
}
