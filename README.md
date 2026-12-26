# Dogging God 89 Library (`libdglib`)

**`libdglib`** (**v1.3.1.2**) is a standalone, zero-dependency, strict **ANSI C89/C90** data-structures, parsers, sorting, linear algebra, networking, aeronautical engineering, and cross-platform systems library designed to build cleanly anywhere — from Windows DLLs and Linux/POSIX shared/static libraries to C++11–C++20, Delphi, Free Pascal, and embedded targets.

## Highlights

- **Strict ANSI C89/C90** (`-ansi -pedantic -Wall -Wextra -Werror`) across all **60 core modules** (**1,897** exported DLL symbols).
- **Zero third-party dependencies** — compiles into a single Windows DLL (`libdglib.dll` + `libdglib.dll.a` + `libdglib_def.def`), MSVC static/DLL libraries (`msvc/libdglib.sln`), POSIX/Linux versioned shared library (`libdglib.so.1.3.1.2`), or static archive (`libdglib_static.a`).
- **Zero-overhead pluggable global allocator & Valgrind-clean memory** — every module invokes `g_dg_alloc.malloc_fn` / `calloc_fn` / `realloc_fn` / `free_fn` directly with no extra wrapper call (`dg_alloc_init()` runs automatically via `DllMain` / POSIX `.so` constructor; required once at startup for static builds), alongside intrusive single-allocation containers, tiered slab pools (`sbuf`, `sbuf_w`, `dom`, `parray`, `htab`, `dgmatrix`), iterative traversals, and one-call global teardown via `dglib_shutdown()`.
- **Multi-language ready**:
  - **C++11–C++20**: header-only RAII wrapper [`wrappers/libdgcpp.h`](wrappers/libdgcpp.h) wrapping all 60 modules inline under `namespace dg` (including `dg::Alloc`, `dg::Complex`, `dg::Matrix2D`, `dg::Matrix3D`).
  - **Rust (Edition 2021)**: zero-dependency Cargo FFI crate [`wrappers/rust/`](wrappers/rust/) with safe RAII wrappers (`Alloc`, `Complex`, `Mat2D`, `Mat3D`, `Sbuf`, `SbufW`, `Str`, `RegexW`, `Regex`, `Password`, `Hash`, `E6b`, `LibraryGuard`).
  - **Java (JDK 22+ FFM)**: zero-dependency Foreign Function & Memory API binding [`wrappers/java/`](wrappers/java/) (no JNI glue or external JARs; zero-transcoding UTF-16 `SbufW` & `RegexW` on Windows NT, plus `Alloc`, `Complex`, `Mat2D`, `Mat3D`).
  - **Delphi & Free Pascal**: compiler-verified DLL import unit [`wrappers/libdglib.pas`](wrappers/libdglib.pas) (`$POINTERMATH OFF`, C ABI alignment verified across Win32 & Win64, native `TStream` counterparts for all C `FILE *` dump/stream routines, and one-call `dg_alloc_use_pascal_mm` routing all library allocations through Pascal `GetMem`/`AllocMem`/`ReallocMem`/`FreeMem` for Valgrind / `heaptrc` / FastMM).
  - **Standalone Native Pascal Units (Zero DLL)**: native Delphi / `{$MODE OBJFPC}` E6B flight computer [`wrappers/dg.math.e6b.pas`](wrappers/dg.math.e6b.pas) (`TE6B` class with 280+ inline conversion methods and embedded WMM2005/2020/2025 tables) and native `ParamCount`/`ParamStr` `getopt` unit [`delphi_demo/demo.getopt.pas`](delphi_demo/demo.getopt.pas).
- **Reentrant callbacks everywhere** — explicit per-call mutable `user_ctx` pointers accepted across all `*_clear`, `*_kill`, destructive removal, sort, dump, iterator/traversal, SAX parser, directory walker, and thread/network/scanner callbacks.

---

## Module Overview (60 Core Modules)

| Category | Modules & Key Capabilities |
| :--- | :--- |
| **Lists, Stacks, Queues & Arrays** | `slist` (natural mergesort), `dlist`, `stack`, `queue`, `rbuf`, `parray` (slab-pooled), `dgmatrix` (slab-poolable 2D & 3D dense/sparse matrices: all 13 kinds — null, diagonal, scalar, identity, upper/lower triangular, staircase/echelon, transposed, symmetric, antisymmetric, invertible, sparse & dense — O(log nnz) binary search, LU det/inverse/solve, rank & 3D tensor ops) |
| **Sorting & Searching** | `dgsort` — non-recursive Introsort (`dg_qsort`: Tukey Ninther + Hoare + 3-way DNF + Heapsort fallback), Ciura-gap `dg_shellsort`, strictly stable iterative multi-key `dg_mergesort` / `dg_mergesort_buf`, iterative `dg_bsearch` / `dg_bsearch_index` / `dg_lower_bound` / `dg_upper_bound` / `dg_is_sorted` (all with `user_ctx`) |
| **Trees, Sets, Heaps & Spatial** | `avl`, `rbtree`, `avlset` (union/intersection/diff/subset), `heap`, `skiplist`, `btree` (file offset indexer), `kdtree` (1-NN/K-NN/radius/box/3D ECEF), `trie`, `dom` |
| **Graphs & Connectivity** | `digraph` (BFS, DFS, Dijkstra shortest path & TSP), `dsu` (iterative path-halving Union-Find & Kruskal MST) |
| **Hash, Cache, Bitset & Filters** | `htab` (slab-pooled + load hysteresis), `mmap` (multimap), `lru` (O(1) bounded cache), `bitset` (SBO), `bloom` |
| **Memory & String Buffers** | `dgalloc` (zero-overhead direct `g_dg_alloc` function-pointer table with `DllMain`/`.so` RTL auto-init, static `dg_alloc_init()`, & Pascal `GetMem`/`FreeMem` bridge), `mpool` (fixed-block slab pool), `arena` (chained bump allocator), `sbuf` (256-byte slab-pooled string builder with `left`/`right`/`mid`, `left_trim`/`right_trim` & `left_justify`/`center`/`right_justify`), `sbuf_w` (native `wchar_t` 256-unit slab-pooled wide string builder for NT UTF-16 & POSIX UTF-32 with UTF-8 bridge, slicing & justification), `dgmem` (host RAM query, heap compaction & `dg_defrag`) |
| **SAX & DOM Parsers** | `json`, `xml`, `html` (O(1) ID lookup & crawler), `css` (selector matching & minifier), `csv` (RFC-4180 CSV/TSV/DSV), `ini` (Hex/Base64), `netrc`, `httpconf`, `smbconf`, `sqconf` |
| **Text, Regex, Encoding & Fast I/O** | `regexp` (PCRE2-style NFA + **RE2-style Lazy DFA** & Thompson PikeVM ReDoS-safe engine), `regexp_w` (**native `wchar_t` Unicode regex** with zero UTF-8 conversion overhead on Windows NT UTF-16 & POSIX UTF-32, O(n) PikeVM + NFA backrefs/lookaround, named wide groups & replace/split), `cconv` (UTF-8/16/32, CP125x, ISO-8859, KOI8, CP874), `dgstr` (narrow & `_w`, allocating & zero-alloc `_ip` BASIC slicing & `left_justify`/`center`/`right_justify`, BMH search), `dggetline`, `dgmapline` (multi-GB/s memory-mapped line reader), `dgfilemap` (endian-aware bounds-checked binary mmap reader) |
| **Aeronautical Engineering (`e6b`)** | `e6b` — full E6B flight computer & aviation physics engine (see dedicated section below; also compiles standalone without the rest of the library, plus native zero-DLL Pascal [`wrappers/dg.math.e6b.pas`](wrappers/dg.math.e6b.pas)) |
| **Filesystem, System, Math & Crypto** | `dgpath` (Delphi `TPath`-style allocating & `_buf` zero-alloc, Win32 32K UNC, `mkdir_p` & `rmdir_r`), `dgdirlist` (iterative `ls`/`find` directory walker with narrow & `_w` `FindFirstFileW`/POSIX backends, glob wildcards, sorting & callbacks), `dggetopt` (GNU `getopt_long` narrow & `_w` + auto `--help`), `dgdatetime` (Delphi `TDateTime`, calendar offsets, Easter/Moon & 64-bit QPC/monotonic ticks), `dgfft` (Radix-2 & prime Bluestein FFT + convolution + full `dg_complex` arithmetic with Smith's overflow-safe division), `dghash` (CRC-32, Adler-32, FNV-1a, MD5, SHA-1, SHA-256, HMAC-SHA256 & salted RFC-4122 GUIDs), `dgpasswd` (strong Chrome-like & built-in phonetic easy-to-remember password generator with optional upper/symbol/digit salting & entropy estimator, narrow & `_w`) |
| **Threading, Logging & Networking** | `dgthread` (Win32/POSIX threads, mutex, events, drift-free periodic timer & perf counters), `dglog` (thread-safe 32 KiB buffered file/console/callback logger with append/overwrite modes), `dgnet` (multithreaded TCP & UDP servers/clients), `dgscan` (Angry IP Scanner-style multithreaded IPv4/CIDR & port scanner), `version` (`dglib_shutdown()`) |

---

## Aeronautical Engineering Module (`e6b.h` / `e6b.c` & `dg.math.e6b.pas`)

A complete, reentrant, strict ANSI C89 flight computer & navigation engine (also mirrored 1:1 as a standalone native Delphi / Free Pascal class `TE6B` in [`wrappers/dg.math.e6b.pas`](wrappers/dg.math.e6b.pas)):

- **Atmosphere & Airspeed**: 3-layer ICAO Doc 7488 ISA atmosphere (`-5 km` to `32 km`), ISA deviation, pressure altitude, dry & humid density altitude, true altitude, freezing level, cloud base, compressible Saint-Venant TAS/IAS/Mach conversions, TAT/SAT recovery, and QFE/QNH altimetry.
- **Navigation, Geodesy & Solar**: Great-circle distance/bearing/offset, 3D Cartesian/spherical/polar transforms (`CtoS`/`StoC`/`StoCe`/`C2P`/`P2C`), exact SLERP great-circle interpolation & midpoint, RNAV cross-track & along-track error (XTE/ATD), 2-radial GC intersection, ETP & PNR, wind triangle & runway wind components, VHF radio horizon, DME slant-to-ground distance, solar azimuth/elevation, and NOAA sunrise/sunset/civil twilight.
- **VNAV, Turns & Weight/Balance**: Top-of-descent (TOD), climb gradient to ROC, coordinated turn radius/rate/load factor, standard-rate bank angle, and multi-station weight & balance CG solver.
- **Weather Decoding**: Zero-dependency **METAR / SPECI / TAF** parser supporting winds/gusts/variable sectors, metric & fractional SM visibility, ceilings/clouds/CB/TCU, `RMK Tsnnnsnnn` precise temperatures, `Q`/`A` altimeters, and `BECMG`/`TEMPO`/`FM`/`PROB` forecast groups.
- **3-Table Step-Climb Flight Performance Engine**: Multi-phase climb, step-climb cruise, and descent range/fuel/time integrator using climb/cruise/descent performance multimaps, ICAO reserve & contingency fuel budgeting, and Cost Index (`CI`) speed/fuel-flow optimization.
- **World Magnetic Model (`WMM2005` / `WMM2020` / `WMM2025`)**: Fully reentrant degree-12 spherical harmonic geomagnetic model verified against all 12 official NOAA/BGS WMM2025 test vectors (`< 0.02°` and `< 1.5 nT`), with aviation sign convention (`West = +`, `East = -`, radians) and automatic epoch selection (`E6B_WMM_AUTO`).
- **282 Exact Unit Conversion Macros** (and inline `TE6B` methods in Pascal): Temperature, distance & flight levels, area, mass/fuel density, pressure, volume, speed, reciprocal heading, and safe inverse trig.

---

## Building

### Windows (MinGW / TDM-GCC)
```bat
:: Build both release DLL (lib/libdglib.dll) and static archive (lib/libdglib_static.a)
mingw32-make all

:: Or build individually (BUILD=release or BUILD=debug)
mingw32-make -f Makefile.dll BUILD=release
mingw32-make -f Makefile.static BUILD=release

:: Clean and full rebuild
mingw32-make rebuild
```

### Windows (Microsoft Visual Studio Community 2022)
Open [`msvc/libdglib.sln`](msvc/libdglib.sln) in **Visual Studio Community 2022** (supports `Win32` and `x64`, `Debug` and `Release`), or build from a Developer Command Prompt:
```bat
msbuild msvc\libdglib.sln /p:Configuration=Release /p:Platform=x64
msbuild msvc\libdglib.sln /p:Configuration=Release /p:Platform=Win32
```
- **DLL project (`libdglib_dll`)**: outputs `msvc\bin\<Platform>\<Configuration>\libdglib.dll` and import library `libdglib.lib`.
- **Static library project (`libdglib_static`)**: outputs `msvc\bin\<Platform>\<Configuration>\libdglib_static.lib` (link `ws2_32.lib` in consuming apps).

### Linux / macOS / POSIX
```sh
# Build versioned shared library (lib/libdglib.so.1.3.1.2) and static archive (lib/libdglib_static.a)
make all

# Or individually
make -f Makefile.so BUILD=release
make -f Makefile.static BUILD=release
```

> **Static Archive Linking & Startup Note (`libdglib_static.a` / `libdglib_static.lib`):**
> 1. **Required Startup Call (`dg_alloc_init()`):** Shared builds (`libdglib.dll` via `DllMain` and `libdglib.so` via its `__attribute__((constructor))` entrypoint) initialize `g_dg_alloc` to the C RTL automatically at load time. When linking statically against `libdglib_static.a` / `libdglib_static.lib` (or compiling `src/*.c` directly), **you must call `dg_alloc_init()` (or `dg_alloc_set()` / `dg_alloc_set_hooks()`) once at program startup** before calling any allocating library routine — symmetrically to calling `dglib_shutdown()` before exit.
> 2. **Transitive System Libraries:** Static `.a` archives do not embed transitive OS dependencies. Include the platform system libraries on your linker command line:
>    - **Windows (MinGW / TDM-GCC)**: `lib/libdglib_static.a -lm -lws2_32` (MSVC: `ws2_32.lib`)
>    - **Linux / POSIX**: `lib/libdglib_static.a -lm -lpthread`
>
> Linking against the shared `libdglib.dll` or `libdglib.so` handles both automatically.

---

## Samples & Valgrind Testing

All **57** modular sample suites can be compiled standalone (`samples/make*.bat` / `samples/make*.sh`) or together via the `dggetopt`-driven all-in-one runner:

```bat
cd samples
makeall.bat
sample_all.exe --help
sample_all.exe --all
```

Linux + Valgrind leak verification:
```sh
cd samples
sh ./makeall.sh
sh ./makedgalloc.sh        # Valgrind check for pluggable custom global allocator (dgalloc)
sh ./makedgmatrix.sh       # Valgrind check for poolable 2D/3D dense & sparse matrices (dgmatrix)
sh ./makedgdirlist.sh      # Valgrind check for iterative directory lister (narrow & _w)
sh ./makedgpasswd.sh       # Valgrind check for strong & phonetic password generator (narrow & _w)
sh ./makeregexp_w.sh       # Valgrind check & benchmark for native wchar_t Unicode regex engine
sh ./makesbuf_w.sh         # Valgrind check for native wchar_t sbuf_w & dgstr justification
sh ./makee6b.sh            # Standalone E6B flight computer + Valgrind check
```

Standalone CLI tools included in `samples/`:
- **Network Scanner** (`sample_dgscan`): `sample_dgscan.exe -r 192.168.1.0/24 -p 22,80,443,445,3389 -t 64 -w 250`
- **E6B Flight Computer** (`teste6b`): `teste6b.exe --all` (runs all E6B + B77W performance + 12 NOAA WMM2025 vectors + 282 unit macro tests)

---

## Wrappers & Documentation

- **C++11–C++20**: `#include "wrappers/libdgcpp.h"` (header-only inline classes in `namespace dg` with `dg::LibraryGuard` RAII teardown).
- **Rust**: `cd wrappers/rust && cargo run --example demo` (zero-dependency FFI crate in [`wrappers/rust/`](wrappers/rust/)).
- **Java (JDK 22+ FFM)**: `cd wrappers/java && build_and_run.bat` (or `sh ./build_and_run.sh`) — zero-dependency FFM binding in [`wrappers/java/`](wrappers/java/).
- **Delphi / Free Pascal (DLL)**: add `wrappers/libdglib.pas` to your `uses` clause and deploy `libdglib.dll` (or `libdglib.so` / `libdglib.dylib`).
- **Delphi / Free Pascal (Standalone Native Units, Zero DLL)**: add [`wrappers/dg.math.e6b.pas`](wrappers/dg.math.e6b.pas) (`TE6B.*` flight computer) or [`delphi_demo/demo.getopt.pas`](delphi_demo/demo.getopt.pas) (`TDgGetOpt` CLI parser) directly to your `uses` clause.
- **Doxygen HTML API Reference**:
  ```sh
  cd help
  doxygen Doxyfile
  ```
  Generates cross-linked documentation for all 60 modules and all examples at `help/html/index.html` with 0 warnings.

---

## License

Released under the [MIT License](LICENSE).
