# bnote

A command line text editor written in C++.

Running `bnote` opens an empty editor in the terminal with a cursor. Type to
write, and use the arrow keys to move the cursor.

**Quick install (Windows):** run this in PowerShell, then see
[Install on Windows](#install-on-windows) for details.

```powershell
irm https://raw.githubusercontent.com/DemonicChipmunk/Better-Note/master/scripts/web-install.ps1 | iex
```

## Controls

| Key            | Action                          |
|----------------|---------------------------------|
| Printable keys | Insert text at the cursor       |
| Enter          | Start a new line               |
| Backspace      | Delete the character before the cursor |
| Arrow keys     | Move the cursor (Up/Down move by screen row when wrapping) |
| Shift+Arrows   | Select text from the cursor; typing or Backspace replaces the selection |
| Home / End     | Move to the start or end of the line (with Shift, extend the selection) |
| Ctrl+Left/Right | Move by word (with Shift, extend the selection by word) |
| Tab            | Indent: insert spaces to the next tab stop, or indent the selected lines |
| Shift+Tab      | Remove indentation from the current or selected lines |
| Ctrl+C         | Copy the selection to the clipboard; with nothing selected, exit (asks to save first if there are unsaved changes) |
| Ctrl+W         | Turn line wrapping on or off    |
| F2             | Save (a new document asks for a name first); Ctrl+S also works where the terminal passes it on |
| F12            | Save a plain-text copy to a path you choose (replaces Ctrl+Shift+S) |
| Ctrl+R         | Open version history: each version in the list shows why it was recorded (`save`, `close`, `chars`, `time` or `revert`; nothing for versions from older files), Tab moves between the version list and the text, Up/Down select a version or scroll the text, `r` reverts, `t` switches between the changes and the whole version, Esc closes |
| Ctrl+F         | Find text: type to search as you go, Enter goes to the next match (wraps to the top), Esc finishes |
| F4             | Highlight the selected text (yellow); hold F4 and press `r`, `g` and `b` to choose its color, or Backspace to remove the highlight |
| F3 / Shift+F3  | Jump to the next or previous highlight and select it (wraps around); hold F3 and press `r`, `g` and `b` to jump only between highlights of one color, `a` for all colors again |
| Esc            | Cancel a prompt, close version history, or clear the selection |
| Ctrl+Q         | Quit (with unsaved changes, press it twice) |

The bottom two rows of the window are the status bar and the shortcut bar. The
status bar shows the file name (with `*` when there are unsaved changes) and
any message or prompt. The shortcut bar lists the keys that work right now, so
it changes with the mode: editing, naming a file, version history, or the exit
prompt.

Long lines wrap at the window width by default. With wrapping off, each line
stays on one row, and the view scrolls sideways to follow the cursor.

Text is stored and saved as UTF-8, so accented letters, CJK characters, and
emoji can be typed. The cursor moves one character at a time, and wide
characters take two terminal columns. Glyph support depends on the console font.

## Highlights

Select text with Shift+Arrows and press F4 to highlight it. Highlights stay on their
text as you edit, and they are saved with the document, so they are there when you open
it again.

### Colors

A new highlight is yellow. While you hold F4, the keys `r`, `g` and `b` change the color of
the selected highlighted text: each one turns that channel (red, green or blue) on or off,
starting from black, so all eight mixes are possible:

| Keys with F4  | Color   |     | Keys with F4  | Color   |
|---------------|---------|-----|---------------|---------|
| `r`           | red     |     | `r` `b`       | magenta |
| `g`           | green   |     | `g` `b`       | cyan    |
| `b`           | blue    |     | `r` `g` `b`   | white   |
| `r` `g`       | yellow  |     | `r` `r`       | black   |

The color changes as you press each key. Backspace, pressed while F4 is held, removes the
highlights in the selection. F4 on a selection that is already highlighted changes nothing
until you press one of those keys. Recoloring part of a highlight splits it; text that was
not highlighted is highlighted in yellow first.

Holding a key is only possible where the terminal says when a key is let go, which is the
case in the Windows console and Windows Terminal. Other terminals cannot tell, so there F4 is
tapped and the keys follow it: the choice goes on for as long as you press `r`, `g`, `b` or
Backspace, and any other key ends it and does what it normally does.

A selection, a highlight, and a selection over a highlight each look different: the
selection is reverse video, a highlight is its color as the background, and selected
highlighted text is part of the selection, on the same background, with the highlight's
color as its text and an underline.

### Jumping between highlights

F3 jumps to the next highlight and Shift+F3 to the previous one. The whole highlight is
selected, so you can recolor it with F4 and `r`, `g`, `b` right away, and the jumps wrap
around the ends of the document. The status bar says which one you are on ("Highlight 2 of
5"). Jumping does not edit anything, so it also works in a document that is open read-only.
Highlights are visited in the order they start, and a run of text in one color is one stop.

To visit only one color, hold F3 or Shift+F3 and press `r`, `g` and `b`, the same way as
when choosing a color: each key turns that channel on or off, starting from nothing, and the
color has to match exactly (`r` finds red highlights but not yellow ones, `r` `g` finds
yellow ones). Each key looks again from where you pressed F3. `a` goes back to all colors.
The filter stays for later jumps (the status bar shows it, for example "Highlight 2 of 3
(red)") until you change it. Where the terminal cannot tell that F3 is held, press F3 and
then the keys: F3 and Shift+F3 keep jumping with the filter, and any other key ends the
choice and does what it normally does. F4 on the highlight you landed on starts choosing a
color for it. The filter is not saved with the document.

Highlights belong to bnote documents. A plain text file opened with `--open`, or a plain-text
copy saved with F12, has nowhere to keep them. Version history does not include highlights:
reverting keeps the current highlights, cut to fit the older text.

## File versions

Documents saved by earlier versions of bnote open as they were: ones with no highlights stay
that way, and highlights saved before colors existed open as yellow, which is how they
looked. Nothing is rewritten just by opening a file; the next time the document is saved it
is written in the current format.

Every document records the number of its file format on its first line (`BNOTE 2`). A bnote
reads its own format and every earlier one, and writes only its own. Documents saved by this
version are in format 2, so 0.1.2 and earlier report them as damaged. If you open a document
saved in a newer format than yours, bnote names the format, says it was saved by a newer
bnote, and leaves the file alone; install a newer bnote to open it.

Format 2 is laid out like this. The text and each version are stored with their length in
bytes, so nothing in them is ever mistaken for part of the layout:

    BNOTE 2
    CURRENT <bytes>
    <the current text>POLICY <characters> <percent> <seconds>
    VERSIONS <count>
    VERSION <index> <unix seconds> <bytes> <reason>
    <the text of that version>
    ...
    HIGHLIGHTS <count>
    <startRow> <startCol> <endRow> <endCol> <color>
    ...

`CURRENT` is the text you were editing when the file was last written, and it may be newer
than the newest version: autosave writes it without recording a version. `POLICY` holds the
document's rules for recording versions (see [When a version is recorded](#when-a-version-is-recorded));
each of the three is a number or `auto`.
`<reason>` says why a version was recorded: `manual`, `close`, `characters`, `time` or
`revert`. A document written by an earlier bnote has no `POLICY` line, and its versions
have no reason; they open with the default rules and are written without a reason until they
are recorded anew. The `HIGHLIGHTS` block is only there when the document has highlights.

### Damaged documents

A document that cannot be read in full is not refused if its text can be read. It opens with
that text and the versions that come before the damage; highlights are kept only if they are
all intact. Like an upgrade, it first copies the file to `<name>.bnote.bak` (the same backups
as below) and then writes the document back whole, and the status line says so. If the copy
cannot be made or the file cannot be rewritten, the document opens read-only and the file is
left as it was. A document that is open in another session is shown read-only and not repaired.
A damaged document in an older format asks about upgrading first, and is repaired as part of
the upgrade. A file whose text cannot be read is still reported as damaged.

### Upgrading older documents

Opening a document saved by an earlier bnote asks before it is touched:

    old.bnote  |  Older file format. Upgrading makes it unreadable by earlier versions of bnote.
    Y Upgrade   |   A Always upgrade   |   N or Esc Not now (read-only)

- **Y** rewrites the file in the current format right away, with the same text, versions and
  highlights, and you can edit as usual. Earlier versions of bnote can no longer open it.
- **A** does the same, and remembers the choice: from then on older documents are upgraded
  when opened, without asking. The choice is kept in `settings.txt` in bnote's storage folder
  (`%LOCALAPPDATA%\bnote`); delete that file to be asked again.
- **N** or **Esc** opens the document read-only and leaves the file exactly as it was, so
  earlier versions can still open it. You are asked again the next time you open it.

Before a document is rewritten, the old file is copied to `<name>.bnote.bak` in the same
folder, so an upgrade can be undone by renaming it back (with an earlier bnote installed).
Earlier backups are not overwritten: each new one moves the previous ones along, to
`<name>.bnote.bak.1`, `.bak.2` and so on, so `.bak` is always the newest. Up to five are kept;
when there are five and another upgrade needs a place, the oldest is deleted.
If the copy cannot be made, the document is not upgraded and opens read-only. The copies are
not listed as documents, and `--uninstall-clean` removes them with the rest of bnote's files.

A document that is open in another session is not asked about; it opens read-only as always.
If the file cannot be rewritten it stays as it was and opens read-only. New documents are
always saved in the current format, and plain text files are not affected.

## Saving

Ctrl+S saves the document in bnote's own storage folder,
`%LOCALAPPDATA%\bnote\documents\<name>.bnote`. A new document asks for a name
first. Each document is a single text file that holds the current text and
the versions recorded so far, which Ctrl+R lists so you can revert to one.

Documents saved this way autosave: 10 seconds after your last edit, or 180
seconds after the first unsaved edit if you keep typing without a pause.

### When a version is recorded

Autosave keeps your text safe, but it does not record a version every time, or the
history would fill with entries that differ by a letter. A version of the text is recorded
when:

- you save with F2 or Ctrl+S and the text has changed since the newest version,
- you close the document (Ctrl+Q, Ctrl+C to exit, or closing the console window), if the
  text has changed since the newest version, including text that was only autosaved,
- an autosave finds that enough characters differ from the newest version (see the rules
  below), or
- an autosave finds that enough time has passed since the first change after the newest
  version. The time is checked when autosave runs, and typing more does not restart it.

Reverting keeps your latest text as a version first, so a revert never loses anything.
Ctrl+R lists only recorded versions: text that was autosaved but has no version yet is in the
file and in the editor, and is not listed until one of the above happens.

The last two are the document's **rules**. Each document keeps three in its file, on the
`POLICY` line (see [File versions](#file-versions)), and each is a number or `auto`:

| Rule         | A number means                                       | `auto` means                                         |
|--------------|------------------------------------------------------|------------------------------------------------------|
| characters   | this many characters differ from the newest version  | not set                                              |
| percent      | this percent (0 to 100) of the text differs, at least one character | not set                       |
| seconds      | this many seconds since the first change             | worked out from the size of the text, below          |

- **Characters and percent** can both be set, and a version is recorded when either is reached:
  `POLICY 200 10 auto` means 200 characters or a tenth of the text, whichever comes first.
  When **neither** is set, bnote uses a tenth of the text, and never fewer than 20 characters,
  so a short note versions after 20 characters and a long one after a tenth of its length.
  Setting either one replaces that automatic rule. The size is that of the larger of the newest
  version and the text now, in characters. Changes are counted from the first one to the last,
  so two edits far apart count everything between them.
- **Seconds** set to `auto` is one second for every 5 characters of the text, but never less
  than 60 seconds or more than 3600 (an hour): each version holds the whole text, so the bigger
  the text the less often it is worth recording one.
- **0** switches a rule off. A character count or percent of 0 means that rule is off, and,
  unlike `auto`, the automatic characters rule does not take its place; `POLICY 0 0 0` never
  records a version on its own.

A new document, and a document with no `POLICY` line as in an earlier bnote, has every rule on
`auto`. There is no setting for these yet; they can be changed by editing that line in the file
while bnote is not running.

Closing the console window saves a named document's unsaved changes. Text in a
document that has no name yet is written to
`%LOCALAPPDATA%\bnote\recovery\unsaved-<time>.txt` instead, so it is not lost.

When bnote starts and finds unsaved text from an earlier session, it offers each
one in turn: `R` restores it into the editor, `L` leaves it for the next launch,
and `D` deletes it.

F12 saves a plain-text copy outside the storage folder. It prompts for a path,
which defaults to the terminal's working directory. The copy contains only the
text, with no version history.

## Opening files in more than one window

A file can be edited in one bnote session at a time. A second session that opens
the same file gets it read-only: it can be read, moved around and copied, but not
changed or saved, and the status row says so. Close the first session, then open
the file again to edit it.

## Command line

| Command                 | Action |
|-------------------------|--------|
| `bnote`                 | Open an empty editor |
| `bnote --list`          | List internal documents and recent external files, then exit |
| `bnote --controls`      | List every keyboard shortcut and what it does, then exit |
| `bnote --open`          | Pick a file from the recent files |
| `bnote --open <target>` | Open a file. `<target>` can be a file path, a folder (pick a file in it), or a name of an internal document or recent file (pick if several match) |
| `bnote --delete [target...]` | Permanently delete the named files, or pick one from a list when no target is given. Asks for confirmation first |
| `bnote --uninstall`     | Delete bnote itself (`bnote.exe`). Saved documents are kept. Asks you to type `UNINstall` first |
| `bnote --uninstall-clean` | Delete bnote and every file it saved. Asks you to type `UNINstall` first |

Opening a file skips the recovery prompt for that launch; unsaved text stays for the next launch.

`bnote --uninstall` deletes the `bnote.exe` you are running, and nothing else. Your saved
documents, their version history, and the recent files list stay where they are.

`bnote --uninstall-clean` deletes everything bnote saved in `%LOCALAPPDATA%\bnote`
(documents, version history, recovery files, and the recent files list), and then
`bnote.exe`. Files you saved elsewhere with F12 are not touched.

Both commands show a warning and delete nothing until you type `UNINstall` exactly
(the capitals are as written). Anything else cancels. `--uninstall-clean` also
refuses to run while a saved document is open in another session, and removes nothing
in that case. Windows cannot delete a running program, so bnote's own process cannot
delete `bnote.exe` directly: it starts a hidden helper that deletes the file after bnote
exits. The folder is not removed from your PATH; `scripts\install-bnote.ps1 -Uninstall`
does that if bnote was installed with the script.

`bnote --delete <target>...` permanently deletes the named files. A target can be a file path, or a name of an internal document or recent file, as with `--open`; if a name matches several files you pick one. `bnote --delete` with no targets lists the internal documents and recent external files and lets you pick one. Either way bnote shows the files and deletes only after you type `y`. A file another session has open is not deleted.

## Project layout

```
bnote/
├── CMakeLists.txt
├── README.md
├── include/bnote/           # Public headers, included as "bnote/<area>/<name>.h"
│   ├── app/                 # Document session: save and history keys
│   ├── cli/                 # Command-line argument parsing
│   ├── editor/              # Text buffer and editor (no terminal code)
│   ├── history/             # Saved versions and revert
│   ├── input/               # Key events and escape sequence decoding
│   ├── render/              # Builds the screen output
│   ├── storage/             # Document files and the storage folder
│   ├── terminal/            # Console handling: one interface, Windows and POSIX versions
│   └── version.h
├── src/                     # Implementation files, mirroring include/
│   └── main.cpp             # Entry point
└── tests/                   # GoogleTest unit tests, mirroring src/
```

## Install on Windows

Open PowerShell and run:

```powershell
irm https://raw.githubusercontent.com/DemonicChipmunk/Better-Note/master/scripts/web-install.ps1 | iex
```

The script downloads the latest release of `bnote.exe`, copies it to
`%LOCALAPPDATA%\Programs\bnote`, and adds that folder to your user PATH. No
administrator rights are needed. Open a new terminal afterwards and run `bnote --help`.

When updating an existing install, the script first asks you to close any running bnote
instances, then copies the old program to `bnote.exe.bak` in the same folder before
installing the new one. To roll back, copy `bnote.exe.bak` over `bnote.exe`.

To install without changing your PATH, save the script and run it with `-NoPath`:

```powershell
iwr https://raw.githubusercontent.com/DemonicChipmunk/Better-Note/master/scripts/web-install.ps1 -OutFile web-install.ps1
.\web-install.ps1 -NoPath
```

To remove bnote, run `bnote --uninstall` (program only) or `bnote --uninstall-clean`
(program and all saved documents).

## Requirements

- CMake 3.20 or newer
- Windows, or Linux with a terminal that supports ANSI escape sequences (the terminal layer and file storage have a Windows and a POSIX version)
- A C++17 compiler (MinGW g++, MSVC, Clang, or GCC on Linux)
- pthreads (part of any standard Linux system; CMake finds it automatically)
- Internet access on the first configure, to download GoogleTest

## Build

```sh
cmake -S . -B build
cmake --build build --config Release
```

The executable is written to `build/bnote` (or `build/Release/bnote.exe` with
multi-config generators such as Visual Studio).

On Linux, documents are stored in `$XDG_DATA_HOME/bnote` (`~/.local/share/bnote` when
`XDG_DATA_HOME` is not set). Copy to the clipboard uses the OSC 52 escape sequence, which
only some terminal emulators support (for example kitty, WezTerm, iTerm2, Alacritty and
recent xterm). In other terminals the copy silently does nothing.

## Run

```sh
./build/bnote            # open the editor
./build/bnote --help
./build/bnote --version
```

## Test

```sh
cmake --build build
ctest --test-dir build --output-on-failure
```

To build without the tests, configure with `-DBNOTE_BUILD_TESTS=OFF`.
