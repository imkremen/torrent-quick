import QtQuick
import QtQuick.Dialogs

/** What most people want to set. Nothing is changed before the button is pressed. */
LookDialog {
    id: settings

    required property Engine engine
    required property Memory memory

    component Heading: Text {
        topPadding: 6
        color: Look.dim
        font { pixelSize: Look.textSize - 1; weight: Font.DemiBold }
    }

    // Numbers are typed in the way of the language: 1,5 as well as 1.5.
    function number(text: string): real {
        const trimmed = text.trim().replace(",", ".")
        return trimmed === "" ? 0 : Number(trimmed)
    }
    function whole(text: string): real {
        const value = number(text)
        return Number.isInteger(value) ? value : NaN
    }

    title: qsTr("Settings")
    accept: qsTr("Save")
    width: 520
    check: () => engine.change({
        folder: folder.text.trim(), downloadLimit: whole(downloadLimit.text), uploadLimit: whole(uploadLimit.text), slowDownload: whole(slowDownload.text), slowUpload: whole(slowUpload.text), port: whole(port.text), forwarding: forwarding.checked,
        dht: dht.checked, pex: pex.checked, lsd: lsd.checked, ratio: number(ratio.text), active: whole(active.text)
    })
    onAccepted: {
        memory.setValue("tray", tray.checked)
        memory.setValue("closeToTray", closeToTray.checked)
        memory.setValue("notify", notify.checked)
    }
    onAboutToShow: {
        tray.checked = memory.value("tray", true)
        closeToTray.checked = memory.value("closeToTray", true)
        notify.checked = memory.value("notify", true)
        const now = engine.settings()
        folder.text = now.folder
        downloadLimit.text = now.downloadLimit
        uploadLimit.text = now.uploadLimit
        slowDownload.text = now.slowDownload
        slowUpload.text = now.slowUpload
        port.text = now.port
        forwarding.checked = now.forwarding
        dht.checked = now.dht
        pex.checked = now.pex
        lsd.checked = now.lsd
        ratio.text = Number(now.ratio).toLocaleString(Qt.locale(), "f", 2).replace(/[.,]?0+$/, "") || "0"
        active.text = now.active
    }

    Heading { text: qsTr("Folder for new torrents"); topPadding: 0 }
    Item {
        width: parent.width
        height: Look.control
        LookField {
            id: folder
            objectName: "folder"
            anchors { left: parent.left; right: choose.left; rightMargin: 8 }
            Accessible.name: qsTr("Folder for new torrents")
        }
        LookButton {
            id: choose
            anchors.right: parent.right
            text: qsTr("Choose…")
            onClicked: folders.open()
        }
    }
    FolderDialog {
        id: folders
        onAccepted: folder.text = settings.engine.localPath(selectedFolder)
    }

    Heading { text: qsTr("Speed and order") }
    SettingsLine { id: downloadLimit; field.objectName: "downloadLimit"; name: qsTr("Download, at most"); hint: qsTr("KiB/s; 0 means no limit") }
    SettingsLine { id: uploadLimit; name: qsTr("Upload, at most"); hint: qsTr("KiB/s; 0 means no limit") }
    SettingsLine { id: slowDownload; field.objectName: "slowDownload"; name: qsTr("The other download limit"); hint: qsTr("KiB/s; turned on at the foot of the window or in the tray") }
    SettingsLine { id: slowUpload; name: qsTr("The other upload limit"); hint: qsTr("KiB/s; 0 means no limit") }
    SettingsLine { id: active; name: qsTr("Downloads at a time"); hint: qsTr("0 means all of them") }
    SettingsLine { id: ratio; name: qsTr("Seed up to a ratio of"); hint: qsTr("0 means without an end") }

    Heading { text: qsTr("Network") }
    SettingsLine { id: port; field.objectName: "port"; name: qsTr("Port"); hint: qsTr("1–65535") }
    LookCheck { id: forwarding; text: qsTr("Ask the router to open the port (UPnP, NAT-PMP)") }
    LookCheck { id: dht; text: qsTr("Find peers without a tracker (DHT)") }
    LookCheck { id: pex; text: qsTr("Exchange peers with other peers (PeX)") }
    LookCheck { id: lsd; objectName: "lsd"; text: qsTr("Find peers in the local network") }

    Heading { text: qsTr("Window") }
    LookCheck { id: tray; text: qsTr("Icon beside the clock") }
    LookCheck { id: closeToTray; objectName: "closeToTray"; enabled: tray.checked; opacity: enabled ? 1 : 0.4; text: qsTr("Closing the window leaves the program running there") }
    LookCheck { id: notify; enabled: tray.checked; opacity: enabled ? 1 : 0.4; text: qsTr("Tell when a download has finished") }
}
