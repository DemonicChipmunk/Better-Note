# bnote

A command line text editor written in C++.

Running `bnote` opens an empty editor in the terminal with a cursor. Type to
write, and use the arrow keys to move the cursor.

## Controls

| Key            | Action                          |
|----------------|---------------------------------|
| Printable keys | Insert text at the cursor       |
| Enter          | Start a new line               |
| Backspace      | Delete the character before the cursor |
| Arrow keys     | Move the cursor (Up/Down move by screen row when wrapping) |
| Ctrl+W         | Turn line wrapping on or off    |
| Ctrl+Q         | Quit                            |

Long lines wrap at the window width by default. With wrapping off, each line
stays on one row, and the view scrolls sideways to follow the cursor.

Text is stored and saved as UTF-8, so accented letters, CJK characters, and
emoji can be typed. The cursor moves one character at a time, and wide
characters take two terminal columns. Glyph support depends on the console font.

## Project layout

```
bnote/
├── CMakeLists.txt
├── README.md
├── include/bnote/           # Public headers, included as "bnote/<area>/<name>.h"
│   ├── cli/                 # Command-line argument parsing
│   ├── editor/              # Text buffer and editor (no terminal code)
│   ├── input/               # Key events and escape sequence decoding
│   ├── render/              # Builds the screen output
│   ├── terminal/            # Console handling (Windows only for now)
│   └── version.h
├── src/                     # Implementation files, mirroring include/
│   └── main.cpp             # Entry point
└── tests/                   # GoogleTest unit tests, mirroring src/
```

## Requirements

- CMake 3.20 or newer
- Windows (the terminal layer is Windows-only for now)
- A C++17 compiler (MinGW g++, MSVC, or Clang)
- Internet access on the first configure, to download GoogleTest

## Build

```sh
cmake -S . -B build
cmake --build build --config Release
```

The executable is written to `build/bnote` (or `build/Release/bnote.exe` with
multi-config generators such as Visual Studio).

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
