import QtQuick

/** Until when to seed, and what to do then. Of the numbers -2 means as usual and -1 without an end. */
Column {
    id: root

    /** There is something above that says what is usual. */
    property bool usual: true
    property var value: ({ ratio: -2, time: -2, idle: -2, mode: "usual", action: "usual" })
    readonly property bool sound: ratio.sound && time.sound && idle.sound

    /** Set it by this, so that the fields follow. */
    function put(limits: var) {
        value = Object.assign({ ratio: usual ? -2 : -1, time: usual ? -2 : -1, idle: usual ? -2 : -1, mode: usual ? "usual" : "any", action: usual ? "usual" : "stop" }, limits)
        for (const one of [ratio, time, idle])
            one.show(value[one.key])
    }
    function set(key: string, next: var) {
        value = Object.assign({}, value, { [key]: next })
    }

    component Limit: Item {
        id: limit
        required property string key
        required property string name
        property string hint
        property bool broken: false
        readonly property bool sound: kind.value !== 0 || (amount.text.trim() !== "" && Number(amount.text.replace(",", ".")) >= 0 && (!broken ? Number.isInteger(Number(amount.text)) : true))

        function show(number: real) {
            kind.value = number >= 0 ? 0 : number
            amount.text = number >= 0 ? (broken ? String(Math.round(number * 100) / 100).replace(".", Qt.locale().decimalPoint) : number) : ""
        }

        width: root.width
        height: Math.max(Look.control, title.implicitHeight)
        Text { id: title; textFormat: Text.PlainText; anchors { left: parent.left; verticalCenter: parent.verticalCenter } width: 170; text: limit.name; color: Look.text; font.pixelSize: Look.textSize; wrapMode: Text.Wrap; maximumLineCount: 2; elide: Text.ElideRight }
        LookChoice {
            id: kind
            anchors { left: parent.left; leftMargin: 178 }
            width: 130
            choices: (root.usual ? [{ value: -2, text: qsTr("As usual") }] : []).concat([{ value: -1, text: qsTr("Without an end") }, { value: 0, text: qsTr("Up to") }])
            Accessible.name: limit.name
            onChosen: value => {
                root.set(limit.key, value)
                if (value === 0 && !kind.activeFocus) // with the arrows somebody may go on to the next
                    amount.forceActiveFocus()
            }
        }
        LookField {
            id: amount
            anchors { left: kind.right; leftMargin: 8 }
            width: 76
            visible: kind.value === 0
            horizontalAlignment: Text.AlignRight
            spoken: limit.name
            onTextEdited: if (limit.sound) root.set(limit.key, Number(text.replace(",", ".")))
        }
        Text { textFormat: Text.PlainText; anchors { left: amount.right; leftMargin: 8; right: parent.right; verticalCenter: parent.verticalCenter } visible: amount.visible; text: limit.hint; color: Look.dim; font.pixelSize: Look.textSize - 1; elide: Text.ElideRight }
    }

    Component.onCompleted: put(value)
    spacing: 8
    Limit { id: ratio; key: "ratio"; name: qsTr("Seed up to a ratio of"); broken: true }
    Limit { id: time; key: "time"; name: qsTr("Seed for"); hint: qsTr("minutes") }
    Limit { id: idle; key: "idle"; name: qsTr("Seed without anybody"); hint: qsTr("minutes") }
    ChoiceLine {
        name: qsTr("It is enough when")
        choices: (root.usual ? [{ value: "usual", text: qsTr("As usual") }] : []).concat([{ value: "any", text: qsTr("one of these is reached") }, { value: "all", text: qsTr("all of these are reached") }])
        choice.value: root.value.mode
        onChosen: value => root.set("mode", value)
    }
    ChoiceLine {
        name: qsTr("Then")
        choices: (root.usual ? [{ value: "usual", text: qsTr("As usual") }] : []).concat([{ value: "stop", text: qsTr("stop") }, { value: "remove", text: qsTr("remove from the list") }, { value: "removeWithFiles", text: qsTr("remove with the files") }, { value: "superSeeding", text: qsTr("begin super seeding") }])
        choice.value: root.value.action
        onChosen: value => root.set("action", value)
    }
}
