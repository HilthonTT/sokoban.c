# sokobani.c

[![CI](https://github.com/HilthonTT/sokobani.c/actions/workflows/ci.yml/badge.svg)](https://github.com/HilthonTT/sokobani.c/actions/workflows/ci.yml)
[![License: MIT](https://img.shields.io/badge/License-MIT-blue.svg)](LICENSE)

A box-pushing puzzle game written in C11.

![Sokobani gameplay](docs/screenshot.png)

- Keyboard or full mouse control: click a cell to walk there, click a box to see where it can go, then click a highlighted cell to push it there.
- A built-in solver (`Tab`) that solves simple levels from the current position and plays the solution back.
- Undo and redo, instant-move mode, zoom and pan.
- Import levels in XSB format from the clipboard, a dropped file or the command line, and export the current position to the clipboard.

## Requirements

- A C11 compiler (GCC or Clang)
- GNU Make, `curl` and `tar`
- [raylib](https://www.raylib.com/) 5.5. If `pkg-config` finds an installed raylib it is used; otherwise `make` downloads and builds raylib into `build/deps/`. On Debian/Ubuntu that needs the X11 and OpenGL headers:

  ```sh
  sudo apt install libx11-dev libxrandr-dev libxinerama-dev libxcursor-dev libxi-dev libgl1-mesa-dev
  ```
- Optional: `clang-format` and `clang-tidy` for formatting and linting

## Building

```sh
make                  # debug build -> build/debug/sokobani
make BUILD=release    # optimized build -> build/release/sokobani
make BUILD=sanitize   # ASan + UBSan build
make run              # build and run
```

Use `CC=clang` or `CC=gcc` to pick a compiler and `WERROR=1` to treat warnings as errors. Run `make clean` after switching compilers.

## Playing

```sh
make run                          # start at level 1
./build/debug/sokobani 4          # start at level 4
./build/debug/sokobani pack.xsb   # import levels from an XSB file
```

Push every crate onto a goal marker. A crate turns green when it sits on a goal. The window is resizable (minimum 800x600) and the board scales to fit.

| Input                                  | Action                                         |
| -------------------------------------- | ---------------------------------------------- |
| arrows / `WASD` / `HJKL`               | move                                           |
| left click                             | walk to a cell, select a box, push it there    |
| `U` / `Z` / Backspace / `Ctrl+Z`       | undo                                           |
| `Ctrl+Shift+Z` / `Ctrl+R` / `Ctrl+Y`   | redo                                           |
| mouse button 4 / 5                     | undo / redo                                    |
| `R`                                    | restart level                                  |
| `N` / `P`, `]` / `[`                   | next / previous level                          |
| `Ctrl+]` / `Ctrl+[`                    | next / previous unsolved level                 |
| `Tab`                                  | solve and play the solution (again to stop)    |
| `I`                                    | toggle instant moves                           |
| mouse wheel, `=` / `-`                 | zoom in / out                                  |
| right drag                             | pan                                            |
| `0`                                    | reset zoom and pan                             |
| `Ctrl+V` / drop a file                 | import XSB levels                              |
| `Ctrl+C`                               | copy the current position as XSB               |
| Enter / Space                          | continue after a level                         |
| F11                                    | toggle fullscreen                              |
| `?` / F1                               | show or hide controls                          |
| Esc                                    | quit                                           |

| Mouse control                       | Solver                          |
| ----------------------------------- | ------------------------------- |
| ![Auto move](docs/auto_move.gif)    | ![Solver](docs/solver.gif)      |

The solver searches box pushes best-first with simple deadlock pruning. It handles small levels quickly and gives up on large ones after a fixed number of positions. Imported levels and solved marks last for the session only.

## Credits

Tiles, crates and the player character are from the [Sokoban pack](https://kenney.nl/assets/sokoban) by Kenney (CC0), in `assets/sprites/`.

The interface font is [DejaVu Sans](https://dejavu-fonts.github.io/) Bold (Bitstream Vera license, see `assets/fonts/DejaVu-LICENSE.txt`). Fonts and sprites are embedded in the executable at build time.

## Testing

```sh
make test
make BUILD=sanitize test
```

## Development

```sh
make format         # apply clang-format
make format-check   # verify formatting
make tidy           # run clang-tidy
make help           # list targets and variables
```

## Installing

```sh
make BUILD=release
sudo make BUILD=release install           # installs to /usr/local/bin
make BUILD=release PREFIX=$HOME/.local install
```

## Project layout

```
src/        game sources
assets/     font and spritesheet embedded into the executable
docs/       screenshots and recordings for this README
tests/      unit tests and the minimal test harness
build/      build output (ignored)
.github/    CI workflow and issue/PR templates
```

## Contributing

See [CONTRIBUTING.md](CONTRIBUTING.md).

## License

MIT, see [LICENSE](LICENSE).
