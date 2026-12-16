# Dogging God 89 Library (`libdglib`)

**`libdglib`** (v1.1.0.1) is a standalone, zero-dependency, strict **ANSI C89/C90** utility, data-structures, parser, networking, and systems library designed to build cleanly anywhere — from Windows DLLs and Linux/POSIX static archives to Delphi / Free Pascal applications and embedded targets.

## Highlights

- **Strict ANSI C89/C90** (`-ansi -pedantic -Wall -Wextra -Werror`) across all **51 core modules** (`1,563` exported DLL symbols).
- **Zero third-party dependencies** — compiles into a single Windows DLL (`libdglib.dll`), import library (`libdglib.dll.a` + `libdglib_def.def`), or static archive (`libdglib_static.a`).
- **Memory-safe & Valgrind-clean** — intrusive single-allocation containers, tiered slab pools (`sbuf`, `dom`, `parray`, `htab`), and one-call global teardown via `dglib_shutdown()`.
- **C++ & Delphi / Free Pascal ready** — mutable `user_ctx` pointers on comparators, destructors, SAX/traversal callbacks, and a compiler-verified [`wrappers/libdglib.pas`](wrappers/libdglib.pas) import unit (`$POINTERMATH OFF`, C ABI alignment verified across Win32 & Win64).
- **Cross-platform OS wrappers** — Win32/Win64 and POSIX (Linux/macOS/BSD) support for memory-mapped I/O, extended-length 32K UNC paths, physical RAM queries, high-resolution 64-bit ticks, multithreading, 32 KiB buffered logging, TCP/UDP servers & clients, and an Angry IP Scanner-style multithreaded network scanner.

---

## Module Overview (51 Core Modules)

| Category | Modules |
| :--- | :--- |
| **Lists, Stacks, Queues & Arrays** | `slist`, `dlist`, `stack`, `queue`, `rbuf`, `parray` |
| **Trees, Sets, Heaps & Spatial** | `avl`, `rbtree`, `avlset`, `heap`, `skiplist`, `btree`, `kdtree`, `trie`, `dom` |
| **Graphs & Connectivity** | `digraph` (BFS/DFS/Dijkstra/TSP), `dsu` (Union-Find) |
| **Hash, Cache, Bitset & Filters** | `htab` (slab-pooled + hysteresis), `mmap`, `lru`, `bitset`, `bloom` |
| **Memory & String Buffers** | `mpool`, `arena`, `sbuf`, `dgmem` |
| **SAX & DOM Parsers** | `json`, `xml`, `html`, `css`, `csv`, `ini`, `netrc`, `httpconf`, `smbconf`, `sqconf` |
| **Text, Regex, Encoding & File I/O** | `regexp`, `cconv`, `dgstr` (narrow & `_w`, allocating & `_ip` in-place), `dggetline`, `dgmapline`, `dgfilemap` |
| **System, Math, Crypto & CLI** | `dggetopt`, `dgdatetime` (Delphi `TDateTime` + offsets + Easter/Moon + 64-bit ticks), `dgpath` (allocating & `_buf` zero-alloc + 32K UNC), `dgfft`, `dghash` (CRC32/MD5/SHA-1/SHA-256/HMAC/GUID) |
| **Threading, Logging & Networking** | `dgthread`, `dglog` (32 KiB buffered singleton/instance logger), `dgnet` (multithreaded TCP & UDP servers/clients), `dgscan` (multithreaded IPv4/CIDR & port scanner), `version` |

---

## Building

### Windows (MinGW / TDM-GCC)
```bat
:: Build both release DLL (lib/libdglib.dll) and static library (lib/libdglib_static.a)
mingw32-make all

:: Or build individually (BUILD=release or BUILD=debug)
mingw32-make -f Makefile.dll BUILD=release
mingw32-make -f Makefile.static BUILD=release

:: Clean and full rebuild
mingw32-make rebuild
```

### Linux / macOS / POSIX
```sh
# Static archive (lib/libdglib_static.a)
make -f Makefile.static BUILD=release

# All-in-one modular sample runner + Valgrind leak check
cd samples
sh ./makeall.sh
```

### Running the Samples
All 50 modular samples can be compiled individually (`samples/make*.bat` / `samples/make*.sh`) or together via the `dggetopt`-driven combined runner:
```bat
cd samples
makeall.bat
sample_all.exe --help
sample_all.exe --all
```

Standalone Angry IP Scanner-style CLI utility (`sample_dgscan`):
```bat
cd samples
makedgscan.bat
sample_dgscan.exe -r 192.168.1.0/24 -p 22,80,443,445,3389 -t 64 -w 250
```

### Delphi / Free Pascal
Add `wrappers/libdglib.pas` to your `uses` clause and place `lib/libdglib.dll` alongside your executable (or `libdglib.so` / `libdglib.dylib` on Linux/macOS).

### Documentation (Doxygen)
```sh
cd help
doxygen Doxyfile
```
Opens generated HTML API documentation (with all 51 cross-linked examples) at `help/html/index.html`.

---

## License

Released under the [MIT License](LICENSE).
