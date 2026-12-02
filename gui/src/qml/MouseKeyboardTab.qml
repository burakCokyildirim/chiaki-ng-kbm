import QtQuick
import QtQuick.Layouts
import QtQuick.Controls
import QtQuick.Controls.Material

import org.streetpea.chiaking

import "controls" as C

// Mouse look and key layout settings. They are read when a stream starts.
Item {
    id: tab
    property alias flick: tabFlick
    property alias firstItem: mouseLookBox
    property bool hasBackup: false
    property string layoutMessage: ""

    function refreshBackup() { hasBackup = Kbm.hasLayoutBackup(Chiaki.settings.currentProfile) }
    function conflictFor(key) {
        if (!key)
            return "";
        for (const m of Chiaki.settings.controllerMapping) {
            if (m.keyName === key)
                return qsTr("also bound to %1, which won't work").arg(m.buttonName);
        }
        return "";
    }
    Component.onCompleted: refreshBackup()
    // The stream saves measurements while this tab isn't looking
    onVisibleChanged: if (visible) { refreshBackup(); Kbm.refresh(); }

    Flickable {
        id: tabFlick
        anchors {
            fill: parent
            topMargin: 20
            bottomMargin: 20
        }
        clip: true
        contentWidth: Math.max(width, grid.width)
        contentHeight: grid.height
        flickableDirection: Flickable.AutoFlickIfNeeded
        ScrollBar.vertical: ScrollBar {
            policy: ScrollBar.AlwaysOn
            visible: tabFlick.contentHeight > tabFlick.height
        }

        GridLayout {
            id: grid
            anchors {
                top: parent.top
                horizontalCenter: parent.horizontalCenter
            }
            columns: 3
            rowSpacing: 10
            columnSpacing: 20

            Label {
                Layout.columnSpan: 3
                Layout.alignment: Qt.AlignHCenter
                text: qsTr("Changes apply the next time a stream starts.")
            }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Mouse look on at stream start") }
            C.CheckBox {
                id: mouseLookBox
                firstInFocusChain: true
                checked: Kbm.mouseLookEnabled
                onToggled: Kbm.mouseLookEnabled = checked
            }
            Label { text: qsTr("(Checked)") }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Raw mouse input (ignores macOS pointer speed and acceleration)"); visible: Qt.platform.os === "osx" }
            C.CheckBox {
                visible: Qt.platform.os === "osx"
                checked: Kbm.rawInput
                onToggled: Kbm.rawInput = checked
            }
            Label { text: qsTr("(Checked)"); visible: Qt.platform.os === "osx" }

            Label {
                Layout.columnSpan: 3
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 8
                font.bold: true
                text: qsTr("Measured camera")
            }
            Label {
                Layout.columnSpan: 3
                Layout.alignment: Qt.AlignHCenter
                Layout.maximumWidth: 640
                wrapMode: Text.WordWrap
                horizontalAlignment: Text.AlignHCenter
                text: Kbm.measured
                    ? qsTr("The mouse turns the camera by a fixed angle per distance, whatever the game's own sensitivity. Measure again after changing camera settings in the game.")
                    : qsTr("Not measured yet. While streaming, stand still in the game and press %1. The app turns the camera; press %1 each time an object passes the centre of the screen. Takes about two minutes, with a weapon for aiming.").arg(Kbm.calibrateKey)
            }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Looking around") }
            Label { text: Kbm.lookMeasurement || qsTr("not measured") }
            Label { text: "" }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Aiming") }
            Label { text: Kbm.aimMeasurement || (Kbm.measured ? qsTr("not measured, uses looking around") : qsTr("not measured")) }
            C.Button {
                text: qsTr("Forget measurements")
                enabled: Kbm.measured
                onClicked: root.showConfirmDialog(qsTr("Forget measurements"),
                    qsTr("Go back to the unmeasured mouse settings? You can measure again any time."), () => Kbm.forgetMeasurements())
            }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Mouse distance for a full turn"); enabled: Kbm.measured }
            C.Slider {
                Layout.preferredWidth: 250
                enabled: Kbm.measured
                from: 5; to: 80; stepSize: 1
                value: Kbm.cmPerTurn
                onMoved: Kbm.cmPerTurn = value
            }
            Label { text: qsTr("%1 cm (30)").arg(Kbm.cmPerTurn.toFixed(0)); enabled: Kbm.measured }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Mouse DPI"); enabled: Kbm.measured }
            C.Slider {
                Layout.preferredWidth: 250
                enabled: Kbm.measured
                from: 400; to: 6400; stepSize: 100
                value: Kbm.dpi
                onMoved: Kbm.dpi = value
            }
            Label { text: qsTr("%1 (1000)").arg(Kbm.dpi); enabled: Kbm.measured }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Vertical speed"); enabled: Kbm.measured }
            C.Slider {
                Layout.preferredWidth: 250
                enabled: Kbm.measured
                from: 0.2; to: 1.5; stepSize: 0.05
                value: Kbm.verticalRatio
                onMoved: Kbm.verticalRatio = value
            }
            Label { text: qsTr("%1 (0.55)").arg(Kbm.verticalRatio.toFixed(2)); enabled: Kbm.measured }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Finish fast flicks at full speed"); enabled: Kbm.measured }
            C.CheckBox {
                enabled: Kbm.measured
                checked: Kbm.catchUp
                onToggled: Kbm.catchUp = checked
            }
            Label { text: qsTr("(Checked)"); enabled: Kbm.measured }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Measure key") }
            C.Button {
                id: calibrateButton
                Layout.preferredWidth: 170
                text: Kbm.calibrateKey
                onClicked: captureDialog.show("mouselook_calibrate", calibrateButton)
            }
            Label { text: tab.conflictFor(Kbm.calibrateKey) || qsTr("(N)") }

            Label {
                Layout.columnSpan: 3
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 8
                font.bold: true
                text: Kbm.measured ? qsTr("Without measurements (not used now)") : qsTr("Without measurements")
            }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Mouse sensitivity") }
            C.Slider {
                Layout.preferredWidth: 250
                from: 0.5; to: 20; stepSize: 0.5
                value: Kbm.sensitivity
                onMoved: Kbm.sensitivity = value
            }
            Label { text: qsTr("%1 (10)").arg(Kbm.sensitivity.toFixed(1)) }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Deadzone offset") }
            C.Slider {
                Layout.preferredWidth: 250
                from: 0; to: 0.5; stepSize: 0.01
                value: Kbm.deadzone
                onMoved: Kbm.deadzone = value
            }
            Label { text: qsTr("%1 (0.20)").arg(Kbm.deadzone.toFixed(2)) }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Response curve") }
            C.Slider {
                Layout.preferredWidth: 250
                from: 0.2; to: 3; stepSize: 0.1
                value: Kbm.curve
                onMoved: Kbm.curve = value
            }
            Label { text: qsTr("%1 (0.8)").arg(Kbm.curve.toFixed(1)) }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Smoothing") }
            C.Slider {
                Layout.preferredWidth: 250
                from: 0; to: 0.95; stepSize: 0.05
                value: Kbm.smoothing
                onMoved: Kbm.smoothing = value
            }
            Label { text: qsTr("%1 (0.40)").arg(Kbm.smoothing.toFixed(2)) }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Invert vertical axis") }
            C.CheckBox {
                checked: Kbm.invertY
                onToggled: Kbm.invertY = checked
            }
            Label { text: qsTr("(Unchecked)") }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Detect vehicles (GTA VI)") }
            C.CheckBox {
                checked: Kbm.vehicleDetect
                onToggled: Kbm.vehicleDetect = checked
            }
            Label { text: qsTr("(Checked)") }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Mouse look on/off key") }
            C.Button {
                id: toggleButton
                Layout.preferredWidth: 170
                text: Kbm.toggleKey
                onClicked: captureDialog.show("mouselook_toggle", toggleButton)
            }
            Label { text: tab.conflictFor(Kbm.toggleKey) || qsTr("(F8)") }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Vehicle mode key") }
            C.Button {
                id: vehicleButton
                Layout.preferredWidth: 170
                text: Kbm.vehicleKey
                onClicked: captureDialog.show("drive_mode_toggle", vehicleButton)
            }
            Label { text: tab.conflictFor(Kbm.vehicleKey) || qsTr("(V)") }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Focus mode key (L3 + R3)") }
            C.Button {
                id: focusButton
                Layout.preferredWidth: 170
                text: Kbm.focusKey
                onClicked: captureDialog.show("focus_mode", focusButton)
            }
            Label { text: tab.conflictFor(Kbm.focusKey) || qsTr("(CapsLock)") }

            Label { Layout.alignment: Qt.AlignRight; text: qsTr("Key layout") }
            C.Button {
                id: layoutButton
                text: qsTr("Use GTA VI layout")
                onClicked: root.showConfirmDialog(qsTr("GTA VI layout"),
                    qsTr("Replace the current keys with the GTA VI layout? Keyboard as controller is turned on. Your keys are backed up and can be restored here."), () => {
                        const ok = Kbm.applyGtaLayout(Chiaki.settings.currentProfile);
                        tab.refreshBackup();
                        tab.layoutMessage = ok ? qsTr("GTA VI layout applied") : qsTr("The settings could not be saved");
                    })
            }
            C.Button {
                lastInFocusChain: true
                text: qsTr("Restore my keys")
                enabled: tab.hasBackup
                onClicked: root.showConfirmDialog(qsTr("Restore keys"),
                    qsTr("Put back the keys saved before the GTA VI layout was applied?"), () => {
                        const ok = Kbm.restoreLayout(Chiaki.settings.currentProfile);
                        layoutButton.forceActiveFocus(Qt.TabFocusReason);
                        tab.refreshBackup();
                        tab.layoutMessage = ok ? qsTr("Your keys are restored") : qsTr("The settings could not be saved");
                    })
            }

            Label {
                Layout.columnSpan: 3
                Layout.alignment: Qt.AlignHCenter
                visible: tab.layoutMessage.length > 0
                text: tab.layoutMessage
            }

            Label {
                Layout.columnSpan: 3
                Layout.alignment: Qt.AlignHCenter
                Layout.topMargin: 10
                font.bold: true
                text: qsTr("GTA VI layout")
            }

            GtaLayoutList {
                Layout.columnSpan: 3
                Layout.alignment: Qt.AlignHCenter
            }
        }
    }

    Dialog {
        id: captureDialog
        property string action
        property Item source
        parent: Overlay.overlay
        x: Math.round((root.width - width) / 2)
        y: Math.round((root.height - height) / 2)
        title: qsTr("Key Capture")
        modal: true
        standardButtons: Dialog.Close
        closePolicy: Popup.CloseOnPressOutside
        Material.roundedScale: Material.MediumScale
        onOpened: captureLabel.forceActiveFocus(Qt.TabFocusReason)
        onClosed: if (source) source.forceActiveFocus(Qt.TabFocusReason)

        function show(name, item) {
            action = name;
            source = item;
            captureLabel.text = qsTr("Press any key, or Esc to cancel");
            open();
        }

        Label {
            id: captureLabel
            focus: true
            // The release of the key that opened the dialog must not be captured
            property bool pressed: false
            onActiveFocusChanged: pressed = false
            Keys.onPressed: (event) => {
                if (!event.isAutoRepeat)
                    pressed = true;
                event.accepted = true;
            }
            Keys.onReleased: (event) => {
                event.accepted = true;
                if (!pressed || event.isAutoRepeat)
                    return;
                if (event.key === Qt.Key_Escape) // cancel
                    captureDialog.close();
                else if (Kbm.setActionKey(captureDialog.action, event.key))
                    captureDialog.close();
                else
                    text = qsTr("That key can't be used. Press another one.");
            }
        }
    }
}
