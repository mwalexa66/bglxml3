# BGLXML & `libbglscan` 3.0.0 {#mainpage}

## Overview

**BGLXML** is a strict **ANSI C89/C90** Flight Simulator scenery BGL SAX scanner
library (`libbglscan`) and BGLComp-compatible XML decompiler CLI (`bglxml`),
powered by **statically linked** `libdglib` (Dogging God 89) and licensed under
the **MIT License**.

It decodes compiled facility, navaid, airport, airspace, scenery object,
exclusion, model data, and timezone BGL files across six generations of
Microsoft Flight Simulator and Lockheed Martin Prepar3D with automatic binary
format detection.

---

## Supported Simulators & Auto-Detected Formats

Binary record layouts are **auto-detected** per record during scanning; the
`-F` / `--format` CLI option optionally selects the emitted XML attribute
dialect (`auto`, `fs9`, `fsx`, `p3dv4`, `p3dv5`, `msfs2020`, `msfs2024`).

| Simulator | Dialect Flag | Key Decoded Binary Formats |
| :--- | :--- | :--- |
| **FS2004 (FS9)** | `fs9` | `0x0003` Airport, `0x0004` Runway, `0x001B` Parking, `0x0005` TaxiwaySign, 20-byte TimeZone, FS9 SceneryObjects (`0x0001`–`0x0007`) |
| **FSX & Prepar3D v1–v3** | `fsx` | `0x003C` Airport, `0x003D` Parking, `0x0038`/`0x0039` Fences, `0x003A` Jetway, `0x000E` TaxiwaySign, 24-byte TimeZone (`0x002F`), FSX SceneryObjects (`0x000A`–`0x0011`, `0x1002`/`0x1003` AttachedObject) |
| **Prepar3D v4** | `p3dv4` | `0x003E` Runway (`transparent` + `materialSet` GUID), `0x0040` TaxiwayPath, `0x0041` ApronDetail |
| **Prepar3D v5 / v6** | `p3dv5` | `0x00AA` AirportSummary, `0x00AB` Airport, `0x00AC`–`0x00B0` sloped Taxiway/Apron records, `0x0013` sloped TaxiwaySign, COM flags, `RUNWAY`-anchored SID/Approach fixes, clean terrain/CVX section skip |
| **MSFS 2020** | `msfs2020` | `0x0056` Airport, `0x00CE` Runway (`materialSet` + `0x00DF`/`0x00E0` ApproachLights), `0x00D3` Apron, `0x00D4` TaxiwayPath, `0x00E7` Parking, `0x00DB` inline DeleteNavigation, `0x00FA`/`0x00F3`/`0x00F4`–`0x00F6` 72-byte Approach Legs, `0x0030` glTF metadata & `RIFF....GLTF` ModelData |
| **MSFS 2024** | `msfs2024` | `0x0113` Airport (6-bit-shifted ICAO at `+0x4C`), `0x0035` NameList (28-byte ICAO table), `0x00D0` Apron, `0x00CF` PaintedLine, `0x00D9` embedded TaxiwaySign, `0x00DE` Jetway + `0x001D` SimObject, `0x00E8` embedded SceneryObject, 64-bit IEEE-754 double coordinates in SceneryObjects, `0x4000` MSFS ExclusionRectangles |

---

## Architecture

The codebase is split into two clean layers so GUI tools, navaid extractors,
flight planners, and batch utilities can embed `libbglscan` directly without any
XML DOM or CLI dependency:

### Layer 1 — Reusable SAX Scanner Library (`libbglscan`)

| Header | Purpose |
| :--- | :--- |
| bgl_types.h | Portable ANSI C89 BGL constants, simulator dialect enum, section bitset indices, error codes, and all decoded record structs |
| bgl_scan.h | Event-driven SAX scanner handle (`bgl_scanner`), callback table (`bgl_sax_callbacks` with `void *user_ctx`), narrow/wide `_w`/memory scan entry points, and `bgl_scan_stats` |
| bgl_tables.h | Bounds-checked enum-to-string tables, packed ICAO/ILS/region/coordinate decoders, 128-bit GUID helpers, fuel bitmask helpers, and narrow/wide section bitset parsers |
| bgl_coord.h | Narrow (`regexp.h`) and native `wchar_t` (`regexp_w.h`) regex latitude/longitude parsers and BGLComp unit/coordinate formatters |
| bgl_objlib.h | `htab`-backed `library_objects.txt` GUID-to-friendly-name dictionary loaded via `dg_mapfile` and slab-pooled `sbuf` |

### Layer 2 — XML DOM Builder & CLI

| Header / File | Purpose |
| :--- | :--- |
| bgl_xml_dom.h | SAX consumer populating a `libdglib` `dom_tree` (`<FSData>`) with BGLComp-formatted tab-indented serialization and optional `.mdl`/`.gltf.bin` binary extraction (narrow & `_w`) |
| `src/bglxml_cli.c` | ANSI & Unicode-aware CLI keeping standard `int main(int argc, char *argv[])` without `TCHAR` (uses Win32 `GetCommandLineW()` / `CommandLineToArgvW()` and native `_w` APIs on Windows; input BGL streams stay raw binary bytes) |
| @ref bglxml_gui.c | Windows modal-dialog front end: two-tab page control (Options / Log), validates options (libdglib regex), spawns `bglxml.exe` with piped output captured into a multiline edit, can open the result in Notepad, and remembers every option (fields, combos, checkboxes, last folders) in `%USERPROFILE%\.bglxml\bglxml.ini` |
| @ref sample_navaid_scan.c | Minimal standalone navaids & airport CSV extractor demonstrating `libbglscan` + `bitset` section filtering with zero XML DOM code |

---

## Static `libdglib` Linking & Runtime Design

- **Static `libdglib` everywhere**: Every target — `libbglscan_static.a`/`.lib`, `libbglscan.dll`/`.so`, `bglxml.exe`, and `sample_navaid_scan.exe` — links `libdglib_static` statically (`EXPORT=` empty), eliminating any runtime dependency on `libdglib.dll` or `libdglib.so`.
- **Automatic DLL initialization**: Shared builds (`libbglscan.dll` via `DllMain`, `libbglscan.so` via `__attribute__((constructor))`) call `dg_alloc_init()` automatically on load. Static consumers call `dg_alloc_init()` once at startup and `dglib_shutdown()` before exit.
- **Zero `TCHAR`**: All Unicode-aware paths and arguments use explicit `wchar_t` with `_w` suffixes (`bgl_scanner_scan_file_w()`, `bgl_objlib_load_w()`, `bgl_xml_doc_save_w()`, `bgl_parse_lat_w()`, `bgl_section_parse_list_w()`).
- **Zero-copy binary I/O**: BGL streams are read via `dg_filemap` (`dg_mopen`, `dg_mopen_w`, `dg_mopen_mem`) with bounds-checked little-endian scalar readers.

---

## Quick Start — Using `libbglscan` as a SAX Library

See the full runnable example in @ref sample_navaid_scan.c.

```c
#include "bgl_scan.h"
#include "bgl_tables.h"

static int on_vor(const bgl_vor *vor, void *user_ctx)
{
    size_t *count = (size_t *)user_ctx;
    ++(*count);
    printf("VOR %-5s %.5f %.5f %.3f MHz (%s)\n",
           vor->ident, vor->lat, vor->lon, vor->freq_mhz,
           (vor->name != NULL) ? sbuf_cstr(vor->name) : "");
    return 0; /* return non-zero to abort scan cleanly */
}

int main(void)
{
    bitset           *exclude_bs;
    bgl_scan_config   cfg;
    bgl_sax_callbacks cb;
    bgl_scanner      *sc;
    bgl_scan_stats    stats;
    size_t            vor_count = 0;

    dg_alloc_init();

    /* Scan ONLY VOR sections by excluding all other bits */
    exclude_bs = bitset_init(BGL_BIT_COUNT);
    bitset_set_all(exclude_bs);
    bitset_clear_bit(exclude_bs, BGL_BIT_VOR);

    memset(&cfg, 0, sizeof(cfg));
    cfg.exclude_sections = exclude_bs;

    memset(&cb, 0, sizeof(cb));
    cb.on_vor = on_vor;

    sc = bgl_scanner_init(&cfg, &cb, &vor_count);
    bgl_scanner_scan_file(sc, "NVX06020.bgl", &stats);

    bgl_scanner_kill(sc);
    bitset_kill(exclude_bs);
    dglib_shutdown();
    return 0;
}
```

---

## CLI Usage (`bglxml`)

```text
bglxml [OPTIONS] <input.bgl>
```

Key options:
- `-F, --format <auto|fs9|fsx|p3dv4|p3dv5|msfs2020|msfs2024>` — XML dialect override (binary records are always auto-detected)
- `-o, --output[=FILE]` - Output XML file (optional argument, must be attached: `--output=FILE` or `-oFILE`). Omitted or without a value, it defaults to the input file with its extension changed to `.xml`
- `-x, --exclude <list>` / `-i, --include <list>` — Section bitset filter (`airport`, `vor`, `ndb`, `mkb`, `boundary`, `waypoint`, `geopol`, `scenery`, `namelist`, `modeldata`, `exclusion`, `timezone`, `navaids`, `all`)
- `-n, --lat <lat> -e, --lon <lon> -r, --radius <km>` — Geographic circle filter (regex-parsed decimal, DM, or DMS)
- `-t, --terse` — Omit offset and section XML comments
- `-d, --dms` / `-f, --feet` / `-m, --miles` — Format coordinates in DMS, altitudes/dimensions in feet, ranges in nautical miles
- `-M, --no-models` — Do not write extracted `.mdl` / `.gltf.bin` files to disk
- `-b, --objects <file>` — Custom `library_objects.txt` GUID catalog
- `-l, --log <file>` / `-v` / `-g` / `-q` — Diagnostic logging controls (`dg_log`)

---

## Building

Requires `libdglib` built statically in `../cdata` (override with `LIBDGLIB_DIR=...`):

- **Windows MinGW / TDM-GCC**:
  ```bat
  mingw32-make rebuild
  ```
- **Linux / POSIX**:
  ```sh
  make rebuild
  ```
- **Visual Studio 2022 (`msvc/bglxml.sln`)**:
  ```powershell
  MSBuild.exe msvc\bglxml.sln /t:Rebuild /p:Configuration=Release /p:Platform=x64 /m
  MSBuild.exe msvc\bglxml.sln /t:Rebuild /p:Configuration=Release /p:Platform=x86 /m
  ```
- **Doxygen HTML Documentation**:
  ```bat
  cd help && doxygen Doxyfile
  ```
