import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1100
    height: 760
    minimumWidth: 780
    minimumHeight: 480
    visible: true
    title: "Notebook"
    color: theme.background

    Material.theme: theme.dark ? Material.Dark : Material.Light
    Material.accent: theme.accent
    Material.foreground: theme.foreground
    Material.background: theme.background
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    // The note in the editor, by id so it stays put when the list changes
    // under it. It is also the note under the keyboard cursor.
    property string openId: ""
    // The editor holds words the file does not have yet.
    property bool dirty: false
    // Set while the editor is filled from the file, so that is not a change.
    property bool loading: false
    // The section the name field is renaming; empty when it adds a new one.
    property string renamingId: ""
    property bool justDeleted: false

    readonly property var notes: backend.notes
    readonly property var sections: backend.sections
    // Focus: both lists are away and the note has the whole window.
    readonly property bool focusMode: !backend.sectionsShown && !backend.notesShown
    readonly property bool searching: backend.query.trim() !== ""
    readonly property bool writing: titleInput.activeFocus || body.activeFocus
    // The field with the keys: "section", "search", "title", "text" or "".
    readonly property string field: sectionInput.input.activeFocus ? "section"
                                  : searchInput.input.activeFocus ? "search"
                                  : titleInput.activeFocus ? "title"
                                  : body.activeFocus ? "text" : ""
    readonly property bool typing: writing || sectionInput.input.activeFocus || searchInput.input.activeFocus

    readonly property string metaText: {
        // Read so that the text follows a language switch.
        translator.language
        if (sections.length === 0)
            return qsTr("Nothing written yet")
        return qsTr("%1 · %2").arg(qsTr("%n notes", "", backend.noteCount)).arg(qsTr("%n sections", "", sections.length))
    }

    function noteIndex(id) {
        for (let i = 0; i < notes.length; i++)
            if (notes[i].id === id)
                return i
        return -1
    }

    function sectionIndex(id) {
        for (let i = 0; i < sections.length; i++)
            if (sections[i].id === id)
                return i
        return -1
    }

    function dateLabel(milliseconds) {
        translator.language
        if (!milliseconds)
            return ""
        const date = new Date(milliseconds)
        const sameYear = date.getFullYear() === new Date().getFullYear()
        return date.toLocaleDateString(Qt.locale(), sameYear ? "d MMM" : "d MMM yyyy")
    }

    // Writes the editor to the file, if it holds anything new.
    function flush() {
        saveTimer.stop()
        if (!dirty || openId === "")
            return
        dirty = false
        backend.save(openId, titleInput.text, body.text)
    }

    function load() {
        loading = true
        const note = openId === "" ? ({}) : backend.note(openId)
        titleInput.text = note.title || ""
        body.text = note.text || ""
        loading = false
        dirty = false
    }

    function open(id) {
        if (id === openId)
            return
        flush()
        openId = id
        load()
        const index = noteIndex(id)
        if (index >= 0)
            noteList.positionViewAtIndex(index, ListView.Contain)
    }

    function touch() {
        if (loading || openId === "")
            return
        dirty = true
        justDeleted = false
        saveTimer.restart()
    }

    // Keeps the editor true to the file after any change to it.
    function sync() {
        if (openId !== "" && !backend.has(openId)) {
            // Deleted elsewhere: there is nothing left to save it into.
            saveTimer.stop()
            dirty = false
            openId = ""
            load()
        } else if (openId !== "" && !dirty) {
            const note = backend.note(openId)
            if (note.title !== titleInput.text || note.text !== body.text)
                load()
        }
        // The list no longer shows the open note (another section, a
        // search): open the first one it does show.
        if (!writing && noteIndex(openId) < 0)
            open(notes.length > 0 ? notes[0].id : "")
    }

    function move(by) {
        if (notes.length === 0)
            return
        const index = noteIndex(openId)
        open(notes[index < 0 ? (by > 0 ? 0 : notes.length - 1) : Math.max(0, Math.min(notes.length - 1, index + by))].id)
        keys.forceActiveFocus()
    }

    function reorder(by) {
        if (openId === "" || searching)
            return
        flush()
        backend.reorder(openId, by)
        noteList.positionViewAtIndex(noteIndex(openId), ListView.Contain)
    }

    function selectSection(id) {
        flush()
        backend.query = ""
        backend.section = id
        keys.forceActiveFocus()
    }

    function moveSection(by) {
        if (sections.length === 0)
            return
        const index = sectionIndex(backend.section)
        selectSection(sections[Math.max(0, Math.min(sections.length - 1, index + by))].id)
    }

    function newNote() {
        flush()
        backend.query = ""
        const id = backend.addNote("")
        if (id === "")
            return
        justDeleted = false
        open(id)
        titleInput.forceActiveFocus()
    }

    function editNote() {
        if (openId === "")
            return
        body.forceActiveFocus()
        body.cursorPosition = body.length
    }

    function removeNote(id) {
        if (id === "")
            return
        // Saved first, so that what comes back with Ctrl + Z is the latest.
        flush()
        const index = noteIndex(id)
        const next = notes[index + 1] || notes[index - 1] || null
        if (id === openId) {
            openId = next ? next.id : ""
            load()
        }
        backend.removeNote(id)
        justDeleted = true
        keys.forceActiveFocus()
    }

    function newSection() {
        backend.sectionsShown = true
        renamingId = ""
        sectionInput.text = ""
        sectionInput.take()
    }

    function renameSection() {
        const index = sectionIndex(backend.section)
        if (index < 0)
            return
        backend.sectionsShown = true
        renamingId = backend.section
        sectionInput.text = sections[index].name
        sectionInput.takeAll()
    }

    function submitSection() {
        const name = sectionInput.text.trim()
        if (name === "")
            return
        justDeleted = false
        if (renamingId !== "") {
            backend.renameSection(renamingId, name)
        } else {
            flush()
            backend.query = ""
            backend.addSection(name)
        }
        leaveSectionInput()
    }

    function leaveSectionInput() {
        renamingId = ""
        sectionInput.text = ""
        keys.forceActiveFocus()
    }

    function removeSection(id) {
        if (id === "")
            return
        flush()
        backend.removeSection(id)
        justDeleted = true
        keys.forceActiveFocus()
    }

    // A list that goes away gives the keys back, so no hidden field has them.
    function showSections(shown) {
        if (!shown && sectionInput.input.activeFocus)
            leaveSectionInput()
        backend.sectionsShown = shown
    }

    function showNotes(shown) {
        if (!shown && searchInput.input.activeFocus)
            keys.forceActiveFocus()
        backend.notesShown = shown
    }

    function toggleFocus() {
        const show = focusMode
        showSections(show)
        showNotes(show)
    }

    function restore() {
        if (!backend.canRestore)
            return
        flush()
        const id = backend.restore()
        if (id !== "")
            open(id)
        justDeleted = false
    }

    // The fields Tab goes through, in the order they stand in the window.
    // A field in a hidden list, or of a note that is not open, is not one.
    function tabFields() {
        const fields = []
        if (backend.sectionsShown)
            fields.push(sectionInput.input)
        if (backend.notesShown)
            fields.push(searchInput.input)
        if (openId !== "")
            fields.push(titleInput, body)
        return fields
    }

    // Tab goes to the next field and Shift + Tab to the one before, round
    // and round. From outside the fields, Tab starts at the note's title and
    // Shift + Tab at its text.
    function tab(by) {
        const fields = tabFields()
        if (fields.length === 0)
            return
        let from = -1
        for (let i = 0; i < fields.length; i++)
            if (fields[i].activeFocus)
                from = i
        let to
        if (from >= 0)
            to = (from + by + fields.length) % fields.length
        else if (openId !== "")
            to = fields.indexOf(by > 0 ? titleInput : body)
        else
            to = by > 0 ? 0 : fields.length - 1
        // A rename that is left is dropped, like with Escape.
        if (sectionInput.input.activeFocus && renamingId !== "") {
            renamingId = ""
            sectionInput.text = ""
        }
        const field = fields[to]
        field.forceActiveFocus(by > 0 ? Qt.TabFocusReason : Qt.BacktabFocusReason)
        // A one-line field is taken whole, so typing replaces it; the text
        // of the note keeps its cursor.
        if (field !== body)
            field.selectAll()
    }

    // Escape leaves the editor; what was typed is saved.
    function leaveEditor() {
        flush()
        keys.forceActiveFocus()
    }

    Connections {
        target: backend
        function onChanged() { win.sync() }
    }
    Component.onCompleted: sync()
    onClosing: flush()

    // Typing is saved by itself, a moment after the last key.
    Timer { id: saveTimer; interval: 600; onTriggered: win.flush() }

    // The scale works while typing too.
    Shortcut { sequence: "Ctrl+1"; context: Qt.ApplicationShortcut; onActivated: win.showSections(!backend.sectionsShown) }
    Shortcut { sequence: "Ctrl+2"; context: Qt.ApplicationShortcut; onActivated: win.showNotes(!backend.notesShown) }
    Shortcut { sequence: "Ctrl+Shift+F"; context: Qt.ApplicationShortcut; onActivated: win.toggleFocus() }
    Shortcut { sequence: "F"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.toggleFocus() }
    Shortcut { sequences: [StandardKey.ZoomIn, "Ctrl+=", "Ctrl+Shift+=", "Ctrl+Shift++"]; context: Qt.ApplicationShortcut; onActivated: backend.zoom += 0.1 }
    Shortcut { sequences: [StandardKey.ZoomOut]; context: Qt.ApplicationShortcut; onActivated: backend.zoom -= 0.1 }
    Shortcut { sequence: "Ctrl+0"; context: Qt.ApplicationShortcut; onActivated: backend.zoom = 1 }
    // Tab moves between the fields, also from the text of the note.
    Shortcut { sequence: "Tab"; context: Qt.ApplicationShortcut; enabled: !win.helpVisible; onActivated: win.tab(1) }
    Shortcut { sequences: ["Shift+Tab", "Shift+Backtab"]; context: Qt.ApplicationShortcut; enabled: !win.helpVisible; onActivated: win.tab(-1) }
    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Escape"; context: Qt.ApplicationShortcut; enabled: win.helpVisible; onActivated: win.helpVisible = false }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: { win.flush(); Qt.quit() } }
    Shortcut { sequence: "N"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.newNote() }
    Shortcut { sequence: "S"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.newSection() }
    Shortcut { sequence: "R"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.renameSection() }
    Shortcut { sequence: "/"; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: { backend.notesShown = true; searchInput.takeAll() } }
    Shortcut { sequences: ["E", "Return", "Enter"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.editNote() }
    Shortcut { sequences: ["D", "Delete"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.removeNote(win.openId) }
    Shortcut { sequences: ["Shift+D", "Shift+Delete"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.removeSection(backend.section) }
    Shortcut { sequences: [StandardKey.Undo]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.restore() }
    Shortcut { sequences: ["Down", "J"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.move(1) }
    Shortcut { sequences: ["Up", "K"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.move(-1) }
    Shortcut { sequences: ["Alt+Down", "Alt+J"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.reorder(1) }
    Shortcut { sequences: ["Alt+Up", "Alt+K"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.reorder(-1) }
    Shortcut { sequences: ["Right", "L"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.moveSection(1) }
    Shortcut { sequences: ["Left", "H"]; context: Qt.ApplicationShortcut; enabled: !win.typing; onActivated: win.moveSection(-1) }

    component Hairline: Rectangle {
        Layout.fillWidth: true
        height: 1
        color: theme.line
    }

    // The line between two panes, with a small arrow on it that closes and
    // opens the list on its near side.
    component Handle: Item {
        id: handle
        property bool open: true
        signal toggled()

        Layout.fillHeight: true
        implicitWidth: 16

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            width: 1
            height: parent.height
            color: theme.line
        }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 7
            width: 16
            height: 22
            radius: Math.min(4, theme.radius)
            color: handleHover.hovered ? theme.surface : theme.background
            border.width: 1
            border.color: handleHover.hovered ? theme.dim : theme.line

            Label {
                anchors.centerIn: parent
                // Points the way the list will go; mirrored with the window.
                text: handle.open !== (Qt.application.layoutDirection === Qt.RightToLeft) ? "‹" : "›"
                font.pixelSize: 13
                color: handleHover.hovered ? theme.foreground : theme.dim
            }
        }
        HoverHandler { id: handleHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: handle.toggled() }
    }

    // One line to type in, boxed, with its hint shown while it is empty.
    component Field: Rectangle {
        id: field
        property alias input: fieldInput
        property alias text: fieldInput.text
        property string hint
        signal accepted()
        signal edited()
        signal escaped()

        function take() { fieldInput.forceActiveFocus() }
        function takeAll() { fieldInput.forceActiveFocus(); fieldInput.selectAll() }

        Layout.fillWidth: true
        height: 36
        radius: theme.radius
        color: fieldInput.activeFocus ? theme.surface : "transparent"
        border.width: 1
        border.color: fieldInput.activeFocus ? theme.dim : theme.line

        TextInput {
            id: fieldInput
            anchors.fill: parent
            anchors.leftMargin: 10
            anchors.rightMargin: 10
            verticalAlignment: TextInput.AlignVCenter
            color: theme.foreground
            font.pixelSize: 14
            clip: true
            selectByMouse: true
            maximumLength: 200
            selectionColor: theme.accent
            selectedTextColor: theme.accentForeground
            onAccepted: field.accepted()
            onTextEdited: field.edited()
            Keys.onEscapePressed: field.escaped()
        }

        Label {
            anchors.fill: fieldInput
            verticalAlignment: Text.AlignVCenter
            visible: fieldInput.text === ""
            text: field.hint
            font.pixelSize: 14
            color: theme.dim
            elide: Text.ElideRight
        }
    }

    // The small cross at the end of a row.
    component Cross: Rectangle {
        id: cross
        property bool shown: false
        signal clicked()

        width: 24
        height: 24
        radius: Math.min(4, theme.radius)
        color: crossHover.hovered ? theme.line : "transparent"
        opacity: shown ? 1 : 0

        Label {
            anchors.centerIn: parent
            text: "×"
            font.pixelSize: 16
            color: crossHover.hovered ? theme.urgent : theme.dim
        }
        HoverHandler { id: crossHover; cursorShape: Qt.PointingHandCursor }
        TapHandler { onTapped: cross.clicked() }
    }

    // Right-to-left languages mirror the window; the Translator sets the
    // application's layout direction.
    Item {
        id: keys
        // Laid out at the window's size divided by the scale, then drawn at
        // the scale: everything grows together and still fills the window.
        width: parent.width / backend.zoom
        height: parent.height / backend.zoom
        scale: backend.zoom
        transformOrigin: Item.TopLeft
        focus: true
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 24
            anchors.bottomMargin: 14
            spacing: 14

            // Header: the mark, the name, and the count in capitals.
            RowLayout {
                Layout.fillWidth: true
                spacing: 14

                Mark {
                    size: 34
                    color: theme.foreground
                    opacity: backend.noteCount > 0 ? 1 : 0.5
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2
                    Label { text: "Notebook"; font.pixelSize: 16; font.bold: true }
                    Label {
                        Layout.fillWidth: true
                        text: win.metaText
                        font.pixelSize: 13
                        font.capitalization: Font.AllUppercase
                        font.letterSpacing: 1.5
                        color: theme.dim
                        elide: Text.ElideRight
                    }
                }

                // Focus: the note alone. Boxed while it is on.
                Rectangle {
                    implicitWidth: focusLabel.implicitWidth + 20
                    height: 28
                    radius: Math.min(4, theme.radius)
                    color: win.focusMode || focusHover.hovered ? theme.surface : "transparent"
                    border.width: 1
                    border.color: win.focusMode ? theme.dim : "transparent"

                    Label {
                        id: focusLabel
                        anchors.centerIn: parent
                        text: qsTr("Focus")
                        font.pixelSize: 13
                        font.bold: win.focusMode
                        color: win.focusMode ? theme.foreground : theme.dim
                    }
                    HoverHandler { id: focusHover; cursorShape: Qt.PointingHandCursor }
                    TapHandler { onTapped: win.toggleFocus() }
                }
            }

            Hairline {}

            Label {
                visible: backend.problem !== ""
                Layout.fillWidth: true
                text: backend.problem
                textFormat: Text.PlainText
                wrapMode: Text.WordWrap
                font.pixelSize: 13
                color: theme.urgent
            }

            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 8

                // Sections.
                ColumnLayout {
                    visible: backend.sectionsShown
                    Layout.preferredWidth: 210
                    Layout.maximumWidth: 210
                    Layout.fillHeight: true
                    spacing: 10

                    Field {
                        id: sectionInput
                        hint: win.renamingId !== "" ? qsTr("Section") : qsTr("New section")
                        onAccepted: win.submitSection()
                        onEscaped: win.leaveSectionInput()
                    }

                    ListView {
                        id: sectionList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        // Rows follow the count, so a change to one section
                        // does not rebuild the list.
                        model: win.sections.length
                        spacing: 2

                        delegate: Rectangle {
                            id: sectionRow
                            required property int index
                            readonly property var entry: win.sections[index] || ({})
                            readonly property bool isSelected: entry.id === backend.section && !win.searching
                            width: sectionList.width
                            height: 36
                            radius: theme.radius
                            color: isSelected || sectionHover.hovered ? theme.surface : "transparent"
                            border.width: isSelected ? 1 : 0
                            border.color: theme.dim

                            HoverHandler { id: sectionHover }
                            TapHandler {
                                onTapped: win.selectSection(sectionRow.entry.id)
                                onDoubleTapped: { win.selectSection(sectionRow.entry.id); win.renameSection() }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 6
                                spacing: 8

                                Label {
                                    Layout.fillWidth: true
                                    text: sectionRow.entry.name || ""
                                    textFormat: Text.PlainText
                                    font.pixelSize: 14
                                    font.bold: sectionRow.isSelected
                                    color: sectionRow.isSelected ? theme.foreground : theme.dim
                                    elide: Text.ElideRight
                                }
                                Label {
                                    visible: !sectionHover.hovered
                                    Layout.rightMargin: 6
                                    text: sectionRow.entry.count || ""
                                    font.pixelSize: 13
                                    color: theme.dim
                                }
                                Cross {
                                    visible: sectionHover.hovered
                                    shown: true
                                    onClicked: win.removeSection(sectionRow.entry.id)
                                }
                            }
                        }
                    }
                }

                Handle { open: backend.sectionsShown; onToggled: win.showSections(!backend.sectionsShown) }

                // The notes of the section, or what the search found.
                ColumnLayout {
                    visible: backend.notesShown
                    Layout.preferredWidth: 290
                    Layout.maximumWidth: 290
                    Layout.fillHeight: true
                    spacing: 10

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        Field {
                            id: searchInput
                            hint: qsTr("Search")
                            onEdited: backend.query = text
                            onAccepted: keys.forceActiveFocus()
                            onEscaped: { text = ""; backend.query = ""; keys.forceActiveFocus() }

                            // The search is also cleared from outside the
                            // field, by opening a section.
                            Connections {
                                target: backend
                                function onChanged() { if (backend.query === "" && searchInput.text !== "") searchInput.text = "" }
                            }
                        }

                        Rectangle {
                            implicitWidth: newLabel.implicitWidth + 24
                            height: 36
                            radius: theme.radius
                            color: newHover.hovered ? theme.surface : "transparent"
                            border.width: 1
                            border.color: theme.foreground

                            Label {
                                id: newLabel
                                anchors.centerIn: parent
                                text: qsTr("New")
                                font.pixelSize: 14
                                font.bold: true
                            }
                            HoverHandler { id: newHover; cursorShape: Qt.PointingHandCursor }
                            TapHandler { onTapped: win.newNote() }
                        }
                    }

                    Label {
                        visible: win.notes.length === 0
                        Layout.fillWidth: true
                        text: win.searching ? qsTr("No note has these words.")
                                            : qsTr("No notes here yet. Press N to write one.")
                        wrapMode: Text.WordWrap
                        font.pixelSize: 14
                        color: theme.dim
                    }

                    ListView {
                        id: noteList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        model: win.notes.length
                        spacing: 2
                        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

                        delegate: Rectangle {
                            id: noteRow
                            required property int index
                            readonly property var entry: win.notes[index] || ({})
                            readonly property bool isSelected: entry.id === win.openId
                            width: noteList.width
                            height: 54
                            radius: theme.radius
                            color: isSelected || noteHover.hovered ? theme.surface : "transparent"
                            border.width: isSelected ? 1 : 0
                            border.color: theme.dim

                            HoverHandler { id: noteHover }
                            TapHandler {
                                onTapped: { win.open(noteRow.entry.id); keys.forceActiveFocus() }
                                onDoubleTapped: { win.open(noteRow.entry.id); win.editNote() }
                            }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 12
                                anchors.rightMargin: 6
                                spacing: 8

                                ColumnLayout {
                                    Layout.fillWidth: true
                                    spacing: 3

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 8
                                        Label {
                                            Layout.fillWidth: true
                                            text: noteRow.entry.heading || qsTr("Untitled")
                                            textFormat: Text.PlainText
                                            font.pixelSize: 14
                                            font.bold: true
                                            color: noteRow.entry.heading ? theme.foreground : theme.dim
                                            elide: Text.ElideRight
                                        }
                                        Label {
                                            text: win.dateLabel(noteRow.entry.modified)
                                            font.pixelSize: 12
                                            color: theme.dim
                                        }
                                    }
                                    Label {
                                        Layout.fillWidth: true
                                        // A search goes through every section,
                                        // so each find says where it is.
                                        text: win.searching ? (noteRow.entry.sectionName || "") : (noteRow.entry.preview || "")
                                        textFormat: Text.PlainText
                                        font.pixelSize: 13
                                        color: theme.dim
                                        elide: Text.ElideRight
                                    }
                                }
                                Cross {
                                    shown: noteRow.isSelected || noteHover.hovered
                                    onClicked: win.removeNote(noteRow.entry.id)
                                }
                            }
                        }
                    }
                }

                Handle { open: backend.notesShown; onToggled: win.showNotes(!backend.notesShown) }

                // The open note: its title, then its text.
                ColumnLayout {
                    Layout.fillWidth: true
                    Layout.leftMargin: 8
                    Layout.fillHeight: true
                    spacing: 10

                    Label {
                        visible: win.openId === ""
                        Layout.fillWidth: true
                        Layout.topMargin: 8
                        text: qsTr("No note is open.")
                        font.pixelSize: 14
                        color: theme.dim
                    }

                    Item {
                        visible: win.openId !== ""
                        Layout.fillWidth: true
                        height: 36

                        TextInput {
                            id: titleInput
                            anchors.fill: parent
                            verticalAlignment: TextInput.AlignVCenter
                            color: theme.foreground
                            font.pixelSize: 20
                            font.bold: true
                            clip: true
                            selectByMouse: true
                            maximumLength: 200
                            selectionColor: theme.accent
                            selectedTextColor: theme.accentForeground
                            onTextEdited: win.touch()
                            onAccepted: body.forceActiveFocus()
                            Keys.onDownPressed: body.forceActiveFocus()
                            Keys.onEscapePressed: win.leaveEditor()
                        }
                        Label {
                            anchors.fill: titleInput
                            verticalAlignment: Text.AlignVCenter
                            visible: titleInput.text === ""
                            text: qsTr("Title")
                            font.pixelSize: 20
                            font.bold: true
                            color: theme.dim
                        }
                    }

                    Hairline { visible: win.openId !== "" }

                    Flickable {
                        id: bodyFlick
                        visible: win.openId !== ""
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        contentWidth: width
                        contentHeight: Math.max(body.implicitHeight, height)
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        ScrollBar.vertical: ScrollBar { id: bodyScroll; policy: ScrollBar.AsNeeded }

                        // Scrolls so that the line being typed stays in view.
                        function follow(rectangle) {
                            if (rectangle.y < contentY)
                                contentY = rectangle.y
                            else if (rectangle.y + rectangle.height > contentY + height)
                                contentY = rectangle.y + rectangle.height - height
                        }

                        TextEdit {
                            id: body
                            width: bodyFlick.width - bodyScroll.width - 6
                            height: Math.max(implicitHeight, bodyFlick.height)
                            textFormat: TextEdit.PlainText
                            wrapMode: TextEdit.Wrap
                            color: theme.foreground
                            font.pixelSize: 15
                            selectByMouse: true
                            persistentSelection: true
                            selectionColor: theme.accent
                            selectedTextColor: theme.accentForeground
                            onTextChanged: win.touch()
                            onCursorRectangleChanged: if (activeFocus) bodyFlick.follow(cursorRectangle)
                            Keys.onEscapePressed: win.leaveEditor()
                            // A text field keeps Tab from the shortcuts to
                            // write it; here it goes on to the next field.
                            Keys.onTabPressed: win.tab(1)
                            Keys.onBacktabPressed: win.tab(-1)

                            Label {
                                visible: body.text === "" && !body.activeFocus
                                text: qsTr("Press Enter and write.")
                                font.pixelSize: 15
                                color: theme.dim
                            }
                        }
                    }
                }
            }

            Hairline {}

            RowLayout {
                Layout.fillWidth: true

                Label {
                    Layout.fillWidth: true
                    text: win.justDeleted && backend.canRestore ? qsTr("Deleted. Ctrl + Z puts it back.") : ""
                    font.pixelSize: 13
                    color: theme.dim
                    elide: Text.ElideRight
                }
                Label {
                    text: qsTr("? for the keys")
                    font.pixelSize: 13
                    color: theme.dim
                }
            }
        }

        // Every key, shown over the window.
        Rectangle {
            visible: win.helpVisible
            anchors.fill: parent
            color: Qt.rgba(theme.background.r, theme.background.g, theme.background.b, 0.92)

            TapHandler { onTapped: win.helpVisible = false }

            Rectangle {
                anchors.centerIn: parent
                width: Math.min(parent.width - 48, 520)
                height: helpColumn.implicitHeight + 40
                radius: theme.radius
                color: theme.background
                border.width: 1
                border.color: theme.dim

                Column {
                    id: helpColumn
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.margins: 20
                    spacing: 8

                    Label { text: qsTr("Keys"); font.pixelSize: 15; font.bold: true }

                    Repeater {
                        model: [
                            ["N", qsTr("New note")],
                            ["Enter", qsTr("Write in the note")],
                            ["Esc", qsTr("Leave the text; it is saved")],
                            ["Tab", qsTr("Next field; with Shift, the one before")],
                            ["↑ ↓", qsTr("Move through the notes")],
                            ["← →", qsTr("Move through the sections")],
                            ["Alt + ↑ ↓", qsTr("Move the note up or down")],
                            ["/", qsTr("Search in all notes")],
                            ["D", qsTr("Delete the note")],
                            ["S", qsTr("New section")],
                            ["R", qsTr("Rename the section")],
                            ["Shift + D", qsTr("Delete the section with its notes")],
                            ["Ctrl + Z", qsTr("Put the last deleted back")],
                            ["F", qsTr("Focus: hide or show both lists")],
                            ["Ctrl + 1", qsTr("Hide or show the sections")],
                            ["Ctrl + 2", qsTr("Hide or show the notes")],
                            ["Ctrl + + −", qsTr("Larger or smaller")],
                            ["Ctrl + 0", qsTr("Normal size")],
                            ["?", qsTr("Show or hide this list")],
                            ["Q", qsTr("Quit")]
                        ]
                        Row {
                            required property var modelData
                            spacing: 12
                            Label { width: 110; text: modelData[0]; font.pixelSize: 14; font.bold: true }
                            Label { text: modelData[1]; font.pixelSize: 14; color: theme.dim }
                        }
                    }
                }
            }
        }
    }
}
