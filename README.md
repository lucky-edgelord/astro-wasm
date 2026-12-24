# astro-wasm — Browser WebAssembly Terminal

A single-page browser variant of [`sweetpotatopress/astro`](https://github.com/sweetpotatopress/astro) (`0.78.8`) powered by **two real WebAssembly binaries**:

1. **`astro.wasm` (748 KB)** — Compiled from `sweetpotatopress/astro`'s Swiss Ephemeris 3 C sources (`swisseph/*.c` + `sefstars_dat.c` + `seorbel_dat.c`) with WASI SDK 25 (`clang --target=wasm32-unknown-wasi -O2 -DNO_SWE_GLP`), paired with `sepl_18.se3` (2.3 MB, covering 1800–2400 AD) mounted read-only at `/ephe/sepl_18.se3` via a minimal in-browser WASI preview1 shim.
2. **`busybox.wasm` (222 KB)** — Prebuilt [mayflower/busybox-wasm](https://github.com/mayflower/busybox-wasm) v1.37.1 Emscripten build providing **48 real POSIX applets**: `ascii`, `awk`, `base32`, `basename`, `cat`, `chmod`, `clear`, `cp`, `crc32`, `cut`, `date`, `diff3`, `dirname`, `echo`, `env`, `false`, `find`, `getfattr`, `grep`, `head`, `ln`, `ls`, `mkdir`, `mv`, `nanozip`, `printenv`, `pwd`, `readlink`, `rm`, `rmdir`, `sed`, `seq`, `sh`, `sleep`, `sort`, `stat`, `tail`, `tar`, `tee`, `test`, `touch`, `tr`, `tree`, `true`, `tsort`, `uniq`, `wc`, `xargs`.

## Files Included

- `astro_wasm_terminal.html` — **100% self-contained single HTML file** (xterm.js, BusyBox WASM, `astro.wasm`, and `sepl_18.se3` all inlined; zero external network requests).
- `index.html` + `assets/` — Multi-file static web version for local HTTP serving.
- `src/astro_wasm.c` & `src/sepl_stubs.c` — C wrapper compiled against `sweetpotatopress/astro/swisseph`.

## How to Run

### Option A: Single-file (no server needed)
Open `astro_wasm_terminal.html` directly in any modern browser (`file://` works; no COOP/COEP or `SharedArrayBuffer` required).

### Option B: Multi-file HTTP server
```bash
python3 -m http.server 8080
# Open http://localhost:8080/
```

## Notes & Known Limitations

- The original `sweetpotatopress/astro` uses `ncurses`, `form`, `menu`, `panel`, `city-db` (26 MB), and IANA zoneinfo. In the browser WASM variant, the calculation engine runs through `astro.wasm` + `sepl_18.se3` (1800–2400 AD) using CLI subcommands (`chart`, `stars`, `aspects`, `houses`, `lots`, `eclipse`, `zr`, `firdaria`) using upstream `draw.c`/`ui.c` wheel geometry, sigils, element colors, aspect chords, and side panels rendered to an ANSI framebuffer (defaulting to the live browser UTC clock).
- `sepl_12.se3` (1200–1800 AD) and the 26 MB `city-db` are omitted to keep the self-contained single HTML fast to load; pass explicit latitude/longitude coordinates for any city.
- Pipes (`|`) and redirection (`>`, `>>`) run in-process in the shell dispatcher; true POSIX `fork()`/`exec()`, network sockets, and `SharedArrayBuffer` blocking TTY reads are not used.
