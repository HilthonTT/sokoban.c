# Contributing

## Workflow

1. Fork the repository and create a branch from `main`.
2. Make your changes, adding tests in `tests/` where relevant.
3. Run the checks below locally.
4. Open a pull request describing what changed and why.

## Local checks

```sh
make WERROR=1
make test
make BUILD=sanitize test
make format-check
make tidy
make fuzz FUZZ_TIME=30   # needs clang
make web                 # needs Emscripten; check this when you touch the frontend
```

`make format` rewrites sources using the project `.clang-format`.

## Code style

- C11, no compiler extensions.
- Formatting is enforced by `clang-format`; do not hand-format.
- Functions that are not part of a header's interface are `static`.
- Every `.c` module in `src/` except `main.c` and `src/frontend/` is linked into the test binaries, so keep game logic out of the frontend to make it testable. Only `main.c` and `src/frontend/` use raylib, which keeps the tests headless.
- Assets in `assets/` are embedded as `ASSET_<FILE_NAME>` byte arrays in the generated `assets_data.h`; adding a file there is enough to embed it.
- If a change alters what the game looks like, run `make media` to refresh the README screenshots and GIFs.

## Adding tests

Create `tests/test_<name>.c` with its own `main`, include `test.h`, and use `EXPECT`, `EXPECT_EQ`, `RUN_TEST` and `TEST_REPORT`. The Makefile picks it up automatically.

## Fuzz tests

`tests/fuzz/fuzz_<name>.c` holds a libFuzzer harness, `LLVMFuzzerTestOneInput`, for one kind of outside input, with starting inputs in `tests/fuzz/seeds/fuzz_<name>/`. `make fuzz` runs each one for `FUZZ_TIME` seconds (60 by default); a crashing input is saved in `build/fuzz/` and can be replayed with `build/fuzz/fuzz_<name> <file>`. Add a harness when you add a parser for files, the clipboard or anything else a player can feed in.

## The web build

The browser build (`make web`) has no threads and no file manager, and reaches the clipboard and files through the browser. Code for it is behind `WEB_BUILD` from `src/frontend/web.h`, and the browser side is in `web/library.js`; `web/shell.html` is the page around the game.

## Commit messages

Use short, imperative subject lines, e.g. `Add level loader` or `Fix box push collision`.
