# Notebook

Notes in sections, for Omarchy. "Notebook" is a placeholder: the app has no
name yet.

![The Notebook window: the sections, the notes of one section, and the open note](screenshot.png)

## What it does

- **Window** (`notebook`, in the app list as Notebook): sections on the
  left, the notes of the open section in the middle, the open note on the
  right. A note is a title and plain text. What you type is saved by itself.
- **Focus** hides both lists and leaves the note alone in the window. Each
  list also closes and opens by itself, with the arrow on the line beside
  it. What is open, and the size, are kept between runs.
- **Search** goes through the notes of every section, titles and text.
- **Commands** for scripts and agents: `notebook sections`, `list`, `show`,
  `add`, `edit`, `delete`, `add-section`, `rename-section`,
  `delete-section`, `restore`, each with `--json`. `notebook --help` lists
  them.

A deleted note or section can be put back (Ctrl + Z in the window,
`notebook restore`); the last 20 deletes are kept. A section is deleted and
put back together with its notes.

The notes are in `~/.local/share/notebook/notes.json`. Installing, updating
and removing Notebook never touch that file.

The window follows the Omarchy theme, font, corner rounding and language
(English and Russian so far).

## Install

```sh
bin/install          # builds an Arch package and installs it (asks for the password)
bin/install --user   # or: into your home folder, no password
```

## Keys

| Key | Does |
|-----|------|
| N | New note |
| Enter (or E) | Write in the note |
| Esc | Leave the text; it is saved |
| Tab, Shift + Tab | Go to the next field or the one before: section name, search, title, text, and round again. Outside the fields, Tab starts at the title |
| Up, Down (or K, J) | Move through the notes |
| Left, Right (or H, L) | Move through the sections |
| Alt + Up, Alt + Down | Move the note up or down |
| / | Search in all notes |
| D or Delete | Delete the note |
| S | New section |
| R | Rename the section |
| Shift + D | Delete the section with its notes |
| Ctrl + Z | Put the last deleted note or section back |
| F (or Ctrl + Shift + F while writing) | Focus: hide or show both lists, so the note has the window |
| Ctrl + 1 | Hide or show the sections |
| Ctrl + 2 | Hide or show the notes |
| Ctrl + Plus, Ctrl + Minus | Make everything larger or smaller; the size is kept |
| Ctrl + 0 | Back to the normal size |
| ? | Show the keys |
| Q | Quit |

## Commands

```sh
notebook add-section Garden
notebook add "Spring beds" --section Garden --text "Peas first."
notebook add "Long note" --section Garden --file - < note.txt
notebook list --section Garden
notebook show <id>
```

## Develop

```sh
bin/build    # build/notebook
bin/test     # the C++ tests, with the window loaded offscreen
```

## Not built yet

- Moving a note to another section in the window (the command does it:
  `notebook edit <id> --section <section>`).
- Formatting, pictures and attachments: a note is plain text.
- A bar panel.
