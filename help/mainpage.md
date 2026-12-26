# Dogging God 89 Library (`libdglib` / `Libcdata`) {#mainpage}

## About This Library

**Dogging God 89 (`libdglib` / `Libcdata`)** is a standalone, zero-dependency,
strict **ANSI C89/C90** utility, container, parser, and systems library designed
to be compiled anywhere — from desktop Windows/Linux/macOS applications and
Delphi/Free Pascal DLLs to resource-constrained embedded targets.

> *This is a library I started to write at college when I was learning algorythms
> and data structures. It has grown today into a generic single self-contained "batteries-included" C89
> library. Perfect usage is as a standalone independent library for embedded microdevices
> but that does not mean you can not use it in a heavy desktop or mobile application.
> It is fully interfaceable with callback routines and I have succesfully created QT and 
> Delphi applications using it (CPP and Delphi/Free Pascal wrappers are included).
> Though it is a large toolkit that exports over 1,890 routines it is intuitive even for beginners. Would say that
> complete use on the library has an easy to intermediate not too steep learning curve.
> Code has been beautified and optimised using agentic AI in Vs Code and a full
> Doxygen user guide is provided. It easy very clean and easy to read. 
> Well, that is all folks, I hope someone would find it useful. User contributions are
> welcome. Have a good time - Alessandro Antonini (Dogging God in Thailand)*

### Design Highlights

- **Strict ANSI C89/C90** (`-ansi -pedantic -Wall -Wextra -Werror`) across all 60 core modules (**1,897** exported DLL symbols).
- **Zero third-party dependencies** — builds as a Windows DLL (`libdglib.dll` + `libdglib_def.def` + `libdglib.dll.a`), Visual Studio 2022 DLL/static libraries (`msvc/libdglib.sln`), POSIX/Linux shared library (`libdglib.so`), or static archive (`libdglib_static.a`).
- **Zero-overhead pluggable global allocator & Valgrind-clean memory** — every module calls `g_dg_alloc.malloc_fn` / `calloc_fn` / `realloc_fn` / `free_fn` directly with zero wrapper call overhead (dg_alloc_init() runs automatically in `DllMain` / POSIX `.so` constructor; required at startup for static builds), alongside intrusive single-allocation containers, tiered slab pools (`sbuf`, `sbuf_w`, `dom`, `parray`, `htab`, `dgmatrix`), and one-call teardown via dglib_shutdown().
- **C++, Rust, Java & Delphi/Free Pascal friendly** — explicit per-call mutable `user_ctx` pointers accepted across all `*_clear`, `*_kill`, sort, dump, destructive removal, comparator, iterator/traversal, and SAX callbacks, plus ready-to-use `wrappers/libdgcpp.h` (C++11–C++20), `wrappers/rust/` (Rust FFI crate), `wrappers/java/` (Java 22+ FFM API), `wrappers/libdglib.pas` (Delphi/FPC with native `TStream` support and `dg_alloc_use_pascal_mm` for routing `libdglib` heap allocations through Pascal `GetMem`/`FreeMem`), standalone native Pascal E6B (`wrappers/dg.math.e6b.pas`), and native Pascal CLI `getopt` (`delphi_demo/demo.getopt.pas`).
- **Cross-platform OS wrappers** — transparent Win32/Win64 and POSIX (Linux/macOS/BSD) support for memory-mapped I/O, extended-length UNC paths, physical RAM queries, high-resolution 64-bit ticks, and multithreading.

---

## Module Directory by Category

### Lists, Stacks, Queues & Arrays
| Module | Header | Sample | Description |
| :--- | :--- | :--- | :--- |
| **Singly-Linked List** | slist.h | @ref sample_slist.c | Intrusive singly-linked list with O(n log n) natural merge sort |
| **Doubly-Linked List** | dlist.h | @ref sample_dlist.c | Intrusive bidirectional linked list with O(1) splice and removal |
| **Stack (LIFO)** | stack.h | @ref sample_stack.c | Intrusive LIFO stack with custom allocator hooks |
| **Queue (FIFO)** | queue.h | @ref sample_queue.c | Intrusive FIFO queue with O(1) push/pop |
| **Ring Buffer** | rbuf.h | @ref sample_rbuf.c | Fixed-capacity circular buffer for streaming byte/item pipelines |
| **Pointer Array** | parray.h | @ref sample_parray.c | Dynamic pointer array with tiered slab pooling, sorting & binary search |
| **2D & 3D Matrices** | dgmatrix.h | @ref sample_dgmatrix.c | Slab-poolable 2D & 3D dense/sparse matrices (null, diagonal, scalar, identity, upper/lower triangular, staircase, transpose, symmetric, antisymmetric, invertible), O(log nnz) binary search, LU det/inverse/solve & 3D tensor ops |
| **Sorting & Searching** | dgsort.h | @ref sample_dgsort.c | Reentrant (`user_ctx`) non-recursive Introsort (`dg_qsort`), Ciura-gap Shellsort, strictly stable iterative multi-key Mergesort, and iterative binary search & bounds |

### Trees, Ordered Sets, Heaps & Spatial Indexes
| Module | Header | Sample | Description |
| :--- | :--- | :--- | :--- |
| **AVL Tree** | avl.h | @ref sample_avl.c | Intrusive height-balanced binary search tree with O(1)-space teardown |
| **Red-Black Tree** | rbtree.h | @ref sample_rbtree.c | Intrusive Red-Black self-balancing BST with sorted walkers |
| **AVL Ordered Set** | avlset.h | @ref sample_avlset.c | Mathematical set on `avltree` (union, intersection, difference, subset, ranges) |
| **Binary Heap** | heap.h | @ref sample_heap.c | Intrusive priority queue (min-heap or max-heap via comparator) |
| **Skip List** | skiplist.h | @ref sample_skiplist.c | Doubly-linked level-0 probabilistic O(log n) map with O(1) `pop_min` & range scans |
| **B-Tree** | btree.h | @ref sample_btree.c | High-fanout Order-*t* B-Tree for cache-friendly indexes & file offset mapping |
| **K-D Tree** | kdtree.h | @ref sample_kdtree.c | Arbitrary-dimension spatial index (1-NN, K-NN, radius, box, 3D ECEF geodesic helpers) |
| **Prefix Trie** | trie.h | @ref sample_trie.c | Radix/character prefix tree for fast dictionary & autocomplete lookups |
| **DOM Tree** | dom.h | @ref sample_dom.c | Generic slab-pooled n-ary tree backing the library's DOM parsers |

### Graphs & Connectivity
| Module | Header | Sample | Description |
| :--- | :--- | :--- | :--- |
| **Directed Graph** | digraph.h | @ref sample_digraph.c | Weighted directed graph with BFS, DFS, Dijkstra shortest path & TSP solver |
| **Disjoint-Set Union** | dsu.h | @ref sample_dsu.c | Iterative path-halving Union-Find (O(α(n))) for connectivity & Kruskal MST |

### Hash Tables, Caches, Bitsets & Probabilistic Filters
| Module | Header | Sample | Description |
| :--- | :--- | :--- | :--- |
| **Hash Table** | htab.h | @ref sample_htab.c | Open-addressed hash table with tiered slab pooling & load-factor hysteresis |
| **Multimap** | mmap.h | @ref sample_mmap.c | Intrusive one-to-many associative multimap dictionary |
| **LRU Cache** | lru.h | @ref sample_lru.c | O(1) bounded Least-Recently-Used cache with eviction callbacks |
| **Bitset** | bitset.h | @ref sample_bitset.c | Dynamic arbitrary-width bitset with small-buffer optimization & bitwise ops |
| **Bloom Filter** | bloom.h | @ref sample_bloom.c | Space-efficient probabilistic membership filter built on `bitset` |

### Memory Management & String Buffers
| Module | Header | Sample | Description |
| :--- | :--- | :--- | :--- |
| **Pluggable Allocator** | dgalloc.h | @ref sample_dgalloc.c | Zero-overhead direct `g_dg_alloc` table (`DllMain`/`.so` RTL auto-init, static `dg_alloc_init()`, and Delphi/FPC `dg_alloc_use_pascal_mm`) |
| **Slab Memory Pool** | mpool.h | @ref sample_mpool.c | Fixed-block O(1) slab allocator for zero-fragmentation small objects |
| **Linear Arena** | arena.h | @ref sample_arena.c | Chained bump-pointer arena for bulk O(1) lifetime allocation & reset |
| **String Buffer** | sbuf.h | @ref sample_sbuf.c | Dynamic NUL-terminated string/byte buffer with embedded 256-byte slab pool, BASIC slicing (`left`/`right`/`mid`), trims & text justification |
| **Wide String Buffer (`_w`)** | sbuf_w.h | @ref sample_sbuf_w.c | Native `wchar_t` (NT UTF-16 / POSIX UTF-32) 256-unit slab-pooled string buffer with UTF-8 bridge, slicing, trims, justification & Unicode case folding |
| **Memory Utilities** | dgmem.h | @ref sample_dgmem.c | Cross-platform physical RAM queries, heap compaction & OOM-safe `dg_defrag()` |

### Streaming (SAX) & DOM Parsers
| Module | Header | Sample | Description |
| :--- | :--- | :--- | :--- |
| **JSON** | json.h | @ref sample_json.c | Zero-backtracking SAX & DOM JSON parser + compact/pretty serializer |
| **XML** | xml.h | @ref sample_xml.c | Streaming SAX & DOM XML parser with attribute/XPath-friendly inspection |
| **HTML** | html.h | @ref sample_html.c | Lenient SAX & DOM HTML parser with O(1) ID lookup & crawler link extraction |
| **CSS** | css.h | @ref sample_css.c | CSS DOM parser, selector matching, cascade inspection & minifier |
| **CSV / TSV** | csv.h | @ref sample_csv.c | RFC-4180 SAX & tabular DOM CSV/TSV/DSV parser with named columns & writer |
| **INI** | ini.h | @ref sample_ini.c | Comment-aware DOM INI parser with Hex & Base64 binary value codecs |
| **Netrc** | netrc.h | @ref sample_netrc.c | Secret-masking `.netrc` credential parser (`machine`, `default`, `macdef`) |
| **Apache httpd.conf** | httpconf.h | @ref sample_httpconf.c | Recursive include-aware SAX & DOM Apache configuration parser |
| **Samba smb.conf** | smbconf.h | @ref sample_smbconf.c | Comment-aware recursive `include =` & `copy =` SAX/DOM Samba config parser |
| **Squid squid.conf** | sqconf.h | @ref sample_sqconf.c | Conditional `if/else` SAX & DOM Squid proxy configuration parser |

### Text, Regex, Encoding & High-Speed File I/O
| Module | Header | Sample | Description |
| :--- | :--- | :--- | :--- |
| **Regular Expressions** | regexp.h | @ref sample_regexp.c | PCRE2-compatible NFA/backtracking + RE2-style Lazy DFA & Thompson PikeVM ReDoS-safe engine with captures & Unicode |
| **Native Wide Regex (`_w`)** | regexp_w.h | @ref sample_regexp_w.c | Standalone native `wchar_t` Unicode regex engine (zero UTF-8 conversion on Windows NT UTF-16 & POSIX UTF-32; O(n) PikeVM + NFA backrefs/lookaround, named wide captures, replace & split) |
| **Charset Conversion** | cconv.h | @ref sample_cconv.c | Multi-codepage (UTF-8/16/32, CP125x, ISO-8859, KOI8-R, CP874) converter |
| **Extended Strings** | dgstr.h | @ref sample_dgstr.c | Portable `strlcpy`, `strtok_r`, BMH `strcasestr`/`memmem`, allocating & zero-alloc in-place (`_ip`) BASIC slicing & text justification (narrow & `_w`) |
| **Getline** | dggetline.h | @ref sample_dggetline.c | Portable `getline`/`getdelim`, pooled `sbuf` reader, Unicode `_w` & Win32 size probe |
| **Mapped Line Reader** | dgmapline.h | @ref sample_dgmapline.c | Multi-GB/s Win32/POSIX memory-mapped line reader (`dg_mapline`, `_w`, `_to_sbuf`) |
| **Mapped Binary File** | dgfilemap.h | @ref sample_dgfilemap.c | Endian-aware, bounds-checked memory-mapped binary reader (`dg_mget1..8`, `double`, `mview`) |

### Aeronautical Engineering
| Module | Header | Sample | Description |
| :--- | :--- | :--- | :--- |
| **E6B Flight Computer** | e6b.h | @ref teste6b.c | Complete reentrant aeronautical engineering engine (ICAO Doc 7488 ISA atmosphere, compressible TAS/IAS/Mach, wind triangle, geodesy/3D/SLERP/XTE/ETP/PNR, solar/twilight, VNAV/turns/W&B, METAR/SPECI/TAF decoder, 3-table step-climb flight performance with Cost Index, WMM2005/2020/2025 geomagnetic variation, 282 unit macros; also compiles standalone & mirrored 1:1 in zero-DLL native Delphi/FPC `wrappers/dg.math.e6b.pas`) |

### System, Math, Hashing, Threading, Logging & CLI
| Module | Header | Sample | Description |
| :--- | :--- | :--- | :--- |
| **Command-Line Parser** | dggetopt.h | @ref sample_all.c | Enriched GNU-compatible `getopt_long` (narrow & `_w`) with auto-formatted `--help` |
| **Date & Time** | dgdatetime.h | @ref sample_dgdatetime.c | Delphi `TDateTime` toolkit, C `<time.h>` interop, Julian/Easter/Moon & 64-bit ticks |
| **Path & Filesystem** | dgpath.h | @ref sample_dgpath.c | Delphi `TPath`-style user dirs, Win32 32K UNC paths, `mkdir_p` & recursive `rmdir_r` |
| **Directory Listing** | dgdirlist.h | @ref sample_dgdirlist.c | Iterative `ls`/`find` directory walker (narrow & `_w` `FindFirstFileW`/POSIX), wildcards, `ls -l` sorting, subtree pruning & callbacks |
| **Fast Fourier Transform & Complex** | dgfft.h | @ref sample_dgfft.c | O(N log N) Radix-2 & arbitrary prime Bluestein FFT, windows, fast convolution & full `dg_complex` arithmetic (add/sub/mul/Smith overflow-safe div/sqrt/exp/polar) |
| **Hashes, CRC & GUIDs** | dghash.h | @ref sample_dghash.c | CRC-32, Adler-32, FNV-1a, MD5, SHA-1, SHA-256, HMAC-SHA256 & salted RFC-4122 GUIDs |
| **Password Generator** | dgpasswd.h | @ref sample_dgpasswd.c | CSPRNG strong Chrome-like & built-in phonetic easy-to-remember password generator (narrow & `_w`, optional upper/symbol/digit salting & entropy estimator) |
| **Multithreading** | dgthread.h | @ref sample_dgthread.c | Win32/POSIX threads, mutex, events, drift-free periodic/event timer & perf counters |
| **TCP/IP & UDP Networking** | dgnet.h | @ref sample_dgnet.c | Multithreaded TCP & UDP servers (worker pools on `dgthread`) and TCP/UDP clients |
| **TCP/IP Network Scanner** | dgscan.h | @ref sample_dgscan.c | Angry IP Scanner-style multithreaded IPv4/CIDR & port scanner core (sync & async GUI callbacks) |
| **Buffered Logger** | dglog.h | @ref sample_dglog.c | Thread-safe 32 KiB buffered file/console/callback logger (singleton & multi-instance) |
| **Version & Shutdown** | version.h | @ref sample_all.c | Library version/name queries and single-call global pool cleanup (`dglib_shutdown()`) |

---

## Aeronautical Engineering Module (e6b.h / `e6b.c` & `dg.math.e6b.pas`)

A complete, reentrant, strict ANSI C89 flight computer & navigation engine built
into `libdglib` (and also compilable completely standalone via
`samples/makee6b.bat` / `samples/makee6b.sh`, or used with zero DLL dependencies
in Delphi / Free Pascal via `wrappers/dg.math.e6b.pas` class `TE6B`):

- **Atmosphere & Airspeed**: 3-layer ICAO Doc 7488 ISA atmosphere (`-5 km` to `32 km`), ISA deviation, pressure altitude, dry & humid density altitude, true altitude, freezing level, cloud base, compressible Saint-Venant TAS/IAS/Mach conversions, TAT/SAT recovery, and QFE/QNH altimetry.
- **Navigation, Geodesy & Solar**: Great-circle distance/bearing/offset, 3D Cartesian/spherical/polar transforms (e6b_ctos(), e6b_stoc(), e6b_stoce(), e6b_c2p(), e6b_p2c()), exact SLERP great-circle interpolation & midpoint, RNAV cross-track & along-track error (XTE/ATD), 2-radial GC intersection, ETP & PNR, wind triangle & runway wind components, VHF radio horizon, DME slant-to-ground distance, solar azimuth/elevation, and NOAA sunrise/sunset/civil twilight.
- **VNAV, Turns & Weight/Balance**: Top-of-descent (TOD), climb gradient to ROC, coordinated turn radius/rate/load factor, standard-rate bank angle, and multi-station weight & balance CG solver.
- **Weather Decoding**: Zero-dependency **METAR / SPECI / TAF** parser (e6b_decode_metar()) supporting winds/gusts/variable sectors, metric & fractional SM visibility, ceilings/clouds/CB/TCU, `RMK Tsnnnsnnn` precise temperatures, `Q`/`A` altimeters, and `BECMG`/`TEMPO`/`FM`/`PROB` forecast groups.
- **3-Table Step-Climb Flight Performance Engine**: Multi-phase climb, step-climb cruise, and descent range/fuel/time integrator (e6b_calc_flight_range()) using climb/cruise/descent performance multimaps (`mmap.h`), ICAO reserve & contingency fuel budgeting, and Cost Index (`CI`) speed/fuel-flow optimization.
- **World Magnetic Model (`WMM2005` / `WMM2020` / `WMM2025`)**: Fully reentrant degree-12 spherical harmonic geomagnetic model (e6b_calc_magvar(), e6b_get_magvar_now()) verified against all 12 official NOAA/BGS WMM2025 test vectors (`< 0.02°` and `< 1.5 nT`), with aviation sign convention (`West = +`, `East = -`, radians) and automatic epoch selection (@ref E6B_WMM_AUTO).
- **282 Exact Unit Conversion Macros** (and inline `TE6B` methods in Pascal): Temperature, distance & flight levels, area, mass/fuel density, pressure, volume, speed/vertical speed, reciprocal heading, and safe inverse trigonometry.

---

## Quick Start

### C / C++
```c
#include "libdglib.h"

int main(void)
{
    /* Required once at startup when linking statically (automatic in DLL / .so) */
    dg_alloc_init();

    printf("%s %s\n", libdglib_getname(NULL), libdglib_getversion(NULL));
    /* ... use any container, parser, or utility ... */

    dglib_shutdown(); /* cleanly releases all internal slab pools */
    return 0;
}
```

### Building & Linking
- **Windows DLL (MinGW)**: `mingw32-make -f Makefile.dll BUILD=release` → `lib/libdglib.dll`, `lib/libdglib_def.def`, `lib/libdglib.dll.a`
- **Windows Visual Studio Community 2022**: open `msvc/libdglib.sln` (builds `libdglib.dll` + `libdglib.lib` and `libdglib_static.lib` for `Win32` and `x64`, `Debug` and `Release`)
- **Linux / POSIX Shared Library (`.so`)**: `make -f Makefile.so BUILD=release` → `lib/libdglib.so.1.3.1.2` (`lib/libdglib.so.1`, `lib/libdglib.so`)
- **Static Archive**: `mingw32-make -f Makefile.static BUILD=release` (or `make -f Makefile.static`) → `lib/libdglib_static.a`
- **Top-Level Convenience**: `mingw32-make` (Windows: DLL + static) or `make` (Linux/POSIX: `.so` + static)
- **Standalone E6B Test App**: `samples/makee6b.bat` (Windows) or `samples/makee6b.sh` (Linux + Valgrind) compiles `e6b.c` standalone without requiring the full library (`teste6b --help`, `teste6b -t`, `teste6b --all`)
- **All-in-One Sample Runner**: `samples/makeall.bat` (Windows) or `samples/makeall.sh` (Linux + Valgrind), then `sample_all --help` or `sample_all --all`
- **C++ Header-Only Wrapper**: `#include "wrappers/libdgcpp.h"` for `namespace dg` RAII classes wrapping all exported routines inline.
- **Rust Wrapper**: `wrappers/rust/` — zero-dependency Cargo crate with safe RAII wrappers (`Alloc`, `Complex`, `Mat2D`, `Mat3D`, `Sbuf`, `SbufW`, `Str`, `RegexW`, `Regex`, `Password`, `Hash`, `E6b`, `LibraryGuard`).
- **Java Wrapper (JDK 22+ FFM)**: `wrappers/java/` — zero-dependency `java.lang.foreign` FFM binding (no JNI glue or third-party JARs; zero-transcoding UTF-16 `SbufW` & `RegexW` on NT, plus `Alloc`, `Complex`, `Mat2D`, `Mat3D`).
- **Delphi / Free Pascal (DLL)**: add `wrappers/libdglib.pas` to your project `uses` clause and deploy `libdglib.dll` (or `libdglib.so`) alongside your executable (includes native `TStream` counterparts for all dump/stream routines and `dg_alloc_use_pascal_mm` to route allocations through `GetMem`/`FreeMem`).
- **Delphi / Free Pascal (Standalone Native Units, Zero DLL)**: `wrappers/dg.math.e6b.pas` (complete native `TE6B` flight computer) and `delphi_demo/demo.getopt.pas` (native `ParamCount`/`ParamStr` `TDgGetOpt` equivalent of dggetopt.h).

> **Important Note on Static Library Usage (`libdglib_static.a` / `libdglib_static.lib`):**
> 1. **Mandatory Startup Initialization (`dg_alloc_init()`):** Shared library builds initialize ::g_dg_alloc to the standard C RTL automatically at load time (Windows `libdglib.dll` via `DllMain` `DLL_PROCESS_ATTACH`, Linux/POSIX `libdglib.so` via its `__attribute__((constructor))` entrypoint). When linking against the static library (`libdglib_static.a` / `libdglib_static.lib`) or compiling `src/*.c` directly into your executable, **you must call dg_alloc_init() (or install your own hooks via dg_alloc_set() / dg_alloc_set_hooks()) once at program startup before calling any allocating library routine**, just as you call dglib_shutdown() before program exit.
> 2. **Transitive System Libraries:** Static archives (`.a`) do not carry linked system library dependencies. When linking your application against `libdglib_static.a`, **you must also explicitly link the required standard C, math, threading, and networking/internet system libraries** on your linker command line:
>    - **Windows (MinGW / TDM-GCC)**: `lib/libdglib_static.a -lm -lws2_32` (MSVC: `ws2_32.lib`)
>    - **Linux / POSIX**: `lib/libdglib_static.a -lm -lpthread`
>
> If you prefer automatic load-time initialization and zero manual transitive system library flags, link against the shared **`libdglib.dll`** (Windows) or **`libdglib.so`** (Linux/POSIX) instead.
