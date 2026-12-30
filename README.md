# BGLXML & `libbglscan` 3.0.0

Strict **ANSI C89/C90** reusable BGL scenery SAX scanner library (`libbglscan`) and BGLComp-compatible XML decompiler CLI (`bglxml`), backed by **statically linked** [`libdglib`](https://github.com/mwalexa66/cdata) (Dogging God 89) and released under the **MIT License**.

## Features

- **Multi-Simulator Auto-Detection**: Automatically identifies and decodes binary BGL formats across **FS2004 (FS9)**, **FSX**, **Prepar3D v1–v6** (v1–v3 = FSX, v4 `0x3E/0x40/0x41`, v5/v6 `0xAA/0xAB..0xB0` & sloped `0x13`), **MSFS 2020** (`0x56/0xCE/0xD3/0xD4/0xDB/0xE7/0xFA`, 72-byte approach legs, RIFF-glTF `ModelData`), and **MSFS 2024** (`0x113` Airport, `0x35` NameList, `0xD0` Apron, `0xCF` PaintedLine, `0xD9` TaxiwaySign, `0xDE` Jetway + `0x1D` SimObject, `0xE8` embedded SceneryObject, 64-bit IEEE-754 double SceneryObject coordinates, `0x4000` exclusions).
- **Reusable SAX Scanner Library (`libbglscan`)**: Event-driven callback table (`bgl_sax_callbacks`) with caller-owned `void *user_ctx` and zero XML DOM dependency — builds as both static (`libbglscan_static.a`/`.lib`) and self-contained shared (`libbglscan.dll`/`.so`) libraries with `libdglib` linked statically.
- **Section Bitset Filtering**: Exclude or include any combination of sections (`airport`, `vor`, `ndb`, `mkb`, `boundary`, `waypoint`, `geopol`, `scenery`, `namelist`, `modeldata`, `exclusion`, `timezone`, `navaids`, `all`) via `libdglib`'s `bitset`.
- **ANSI & Native Unicode (`_w`) Without `TCHAR`**: Uses plain `char` and plain `wchar_t` (`_w` routines), retaining standard `int main(int argc, char *argv[])` with Win32 `GetCommandLineW()` / `CommandLineToArgvW()` while keeping binary BGL streams raw bytes.
- **Regex Coordinate Filtering**: Geographic radius filtering (`-n`/`-e`/`-r`) powered by `dg_regcompile` / `dg_regcompile_w` supporting decimal, DM, and DMS formats.
- **Complete TimeZone Decoding (`0x002F`)**: Supports both 20-byte FS9 and 24-byte FSX/P3D TimeZone records including DST day-of-year/day-of-week rules.
- **Zero-Copy & Slab-Pooled Performance**: Uses `dg_filemap`, slab-pooled `sbuf`, `htab` (for `library_objects.txt` and ICAO/ILS/waypoint maps), `parray`, `dlist`, `dom_tree`, and `dg_log`.

## Graphical Shell (glxml_gui.exe)

A simple Windows modal dialog (strict ANSI C89, Windows NT Unicode APIs only, no TCHAR) that wraps the CLI:

- **Tab 1 - Options**: input / output / library-objects / log file edits with *Browse...* buttons (GetOpenFileNameW / GetSaveFileNameW), XML dialect combo, output switches, partial-decode circle (lat / lon / radius) and the section include/exclude checkboxes.
- **Tab 2 - Log**: read-only multiline edit that receives the piped stdout/stderr of the spawned glxml.exe.
- **Decompile** validates every option (files exist, lat/lon/radius via libdglib regex, section list) and then runs glxml.exe (expected next to the GUI) in a hidden process; **Cancel** terminates a running job and exits.
- **Show decoded XML in Notepad**: when checked and the run succeeds, the resulting XML is opened in `notepad.exe`.
- Every edit, combo box and checkbox (plus the last input/output folders) is remembered in `%USERPROFILE%\.bglxml\bglxml.ini` and restored at the next start.

## Building

Build `libdglib` statically in `../cdata` first (or pass `LIBDGLIB_DIR=/path/to/cdata`). All targets link `libdglib` **statically**.

### Windows — MinGW / TDM-GCC (`-ansi -pedantic -Wall -Wextra -Werror`)
```bat
mingw32-make rebuild
```

### Linux / POSIX
```sh
make rebuild
```

### Windows — Visual Studio 2022 (`msvc/bglxml.sln`)
```powershell
MSBuild.exe msvc\bglxml.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m
MSBuild.exe msvc\bglxml.sln /t:Rebuild /p:Configuration=Release /p:Platform=x86 /m
```

### Doxygen Documentation
```bat
cd help && doxygen Doxyfile
```
Opens generated HTML documentation at `help/html/index.html`.

## Usage Examples

```bat
:: Decompile any FS9 / FSX / P3D / MSFS 2020 / MSFS 2024 BGL (auto-detected)
bglxml airport.bgl                 (writes airport.xml next to the input)
:: ...or choose the output explicitly (the -o argument must be attached)
bglxml --output=C:\out\airport.xml airport.bgl

:: Force FSX-compatible XML output (strips P3D/MSFS materialSet/alt extensions)
bglxml -F fsx -M --output=zsyn_fsx.xml ZSYN.bgl

:: Extract only VORs, NDBs, and TimeZones within 250 km of Seattle
bglxml -i vor,ndb,timezone -n "N47 26.93" -e "W122 18.56" -r 250 -oout.xml input.bgl

:: Run standalone SAX navaids & airport CSV demo (zero XML DOM dependency)
sample_navaid_scan SCRM_Airport.bgl
```

## License

Copyright (c) 2004-2026 Alessandro G. Antonini (Dogging God in Thailand).
Released under the [MIT License](LICENSE).
