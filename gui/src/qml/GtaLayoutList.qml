import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material

import org.streetpea.chiaking

// What "Use GTA VI layout" binds. Keys come from the layout itself, so the list can't drift from it.
GridLayout {
    id: list
    columns: 3
    columnSpacing: 30
    rowSpacing: 4

    function k(name) { return Kbm.layoutKey(name) }
    readonly property var rows: [
        [qsTr("On foot"), "", ""],
        [qsTr("Move"), [k("left_stick_up"), k("left_stick_left"), k("left_stick_down"), k("left_stick_right")].join(" "), qsTr("Left stick")],
        [qsTr("Look"), qsTr("Mouse"), qsTr("Right stick")],
        [qsTr("Aim / interact"), qsTr("Right click") + " / " + k("l2"), "L2"],
        [qsTr("Shoot"), qsTr("Left click"), "R2"],
        [qsTr("Run"), k("l3"), "L3"],
        [qsTr("Jump / climb"), k("cross"), "✕"],
        [qsTr("Crouch"), k("moon"), "○"],
        [qsTr("Interact / enter vehicle"), k("pyramid"), "△"],
        [qsTr("Melee"), k("box"), "□"],
        [qsTr("Cover"), k("r1"), "R1"],
        [qsTr("Holster"), k("l1"), "L1"],
        [qsTr("Look behind"), qsTr("Middle click") + " / " + k("r3"), "R3"],
        [qsTr("Focus mode"), k("focus_mode"), "L3 + R3"],
        [qsTr("In a vehicle"), "", ""],
        [qsTr("Vehicle mode on/off"), k("drive_mode_toggle"), ""],
        [qsTr("Accelerate / brake"), k("left_stick_up") + " / " + k("left_stick_down"), "R2 / L2"],
        [qsTr("Steer"), k("left_stick_left") + " / " + k("left_stick_right"), qsTr("Left stick")],
        [qsTr("Shoot"), qsTr("Left click"), "R1"],
        [qsTr("Handbrake"), k("cross"), "✕"],
        [qsTr("Horn / nitrous"), k("l3"), "L3"],
        [qsTr("Headlights"), k("moon"), "○"],
        [qsTr("Exit vehicle"), k("pyramid"), "△"],
        [qsTr("Menus"), "", ""],
        [qsTr("Map"), k("touchpad"), qsTr("Touchpad")],
        [qsTr("Pause"), k("options"), "Options"],
        [qsTr("Phone / D-pad"), qsTr("Arrow keys"), "D-pad"],
        [qsTr("Confirm / back"), k("cross_alt") + " / " + k("moon_alt"), "✕ / ○"],
        [qsTr("PS button"), k("ps"), "PS"],
        [qsTr("Share"), k("share"), "Share"],
        [qsTr("Mouse look on/off"), k("mouselook_toggle") || Kbm.toggleKey, ""],
        [qsTr("Measure the camera"), Kbm.calibrateKey, ""]
    ]

    Repeater {
        model: list.rows.length * 3
        Label {
            readonly property var row: list.rows[Math.floor(index / 3)]
            readonly property bool heading: row[1] === ""
            text: row[index % 3]
            font.bold: heading || index % 3 === 1
            topPadding: heading && index >= 3 ? 10 : 0
            Layout.preferredWidth: index % 3 === 0 ? 230 : 160
        }
    }
}
