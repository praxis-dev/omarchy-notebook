# Notebook

A note-taking app for Omarchy: a window (`notebook`, C++ and Qt Quick) and
commands, on one notes file. "Notebook" is a placeholder name; the real name
is not chosen. Private for now. Keep personal details out of code, tests,
commits and pictures: the pictures use made-up notes.

Makase (`../omarchy-makase`) is the design reference: same header, hairlines,
rows, fields, key overlay, colors, wording and README shape. A change to the
look here should keep the two alike.

- `src/store.*`: the notes file and every change to it. The only code that
  writes the file.
- `src/backend.*`: the sections and notes for the window; follows the file.
- `src/main.cpp`: the commands, and the window when there is no command.
- `src/Main.qml`: the window. `src/Mark.qml`: the mark, three lines of
  writing; `pkgbuild/notebook.svg` repeats it for the app list.
- `src/theme.*`, `src/translator.*`: the same files as in Makase.

## Rules

- The notes file is `$XDG_DATA_HOME/notebook/notes.json` and holds the
  user's real notes. Never delete or rewrite it in a check; try things with
  `XDG_DATA_HOME` set to a scratch folder.
- Only `Store` writes the file: under a lock, read, change, write beside and
  rename.
- A file that is not a notebook is left as it is and reported; nothing is
  written over it.
- A new version must read the file an older one wrote. Add fields with a
  default; never rename or repurpose one. Fields the code does not know are
  kept on save (`Note::raw`, `Section::raw`, `Data::raw`).
- Titles, names and text come from the user and from a file: every `Text`
  that shows one sets `textFormat: Text.PlainText`, and they reach a command
  only as an argument or on standard input.
- Every visible string is translated: `src/i18n/` (the English text is the
  key). A test fails when a `qsTr` string has no Russian.
- Do not name a component's property or signal after an `Item` one (`left`,
  `top`, `state`).
- Never edit `/usr/share/omarchy`.

## Checks

```bash
bin/test
```

After a change to `src/`, run `bin/install --user` (or `bin/install`, which
asks for the password).
