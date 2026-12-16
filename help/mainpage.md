# Dogging God 89 Library (`libdglib` / `Libcdata`) {#mainpage}

<!--
  ===========================================================================
  CUSTOMIZING THIS HOME PAGE:
  Edit this Markdown file (help/mainpage.md) and re-run `doxygen Doxyfile`
  from the `help/` directory. Doxygen automatically links any header name
  (e.g. `avl.h`), struct name (e.g. `::avltree`), or function name
  (e.g. `dglib_shutdown()`) to its generated API reference page.
  ===========================================================================
-->

## About This Library

**Dogging God 89 (`libdglib` / `Libcdata`)** is a standalone, zero-dependency,
strict **ANSI C89/C90** utility, container, parser, and systems library designed
to be compiled anywhere — from desktop Windows/Linux/macOS applications and
Delphi/Free Pascal DLLs to resource-constrained embedded targets.

> *Customize this introduction with your own story, design philosophy, and
> motivation for building a single self-contained "batteries-included" C89
> library.*

### Design Highlights

- **Strict ANSI C89/C90** (`-ansi -pedantic -Wall -Wextra -Werror`) across all 51 core modules.
- **Zero third-party dependencies** — builds as a single Windows DLL (`libdglib.dll` + `libdglib_def.def` + `libdglib.dll.a`) or static archive (`libdglib_static.a`).
- **Memory-safe & Valgrind-clean** — intrusive single-allocation containers, tiered slab pools (`sbuf`, `dom`, `parray`, `htab`), and one-call teardown via dglib_shutdown().
- **C++ & Delphi/Free Pascal friendly** — mutable `user_ctx` pointers forwarded to comparators, destructors, and SAX/traversal callbacks, plus a ready-to-use `wrappers/libdglib.pas` import unit.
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
| **Slab Memory Pool** | mpool.h | @ref sample_mpool.c | Fixed-block O(1) slab allocator for zero-fragmentation small objects |
| **Linear Arena** | arena.h | @ref sample_arena.c | Chained bump-pointer arena for bulk O(1) lifetime allocation & reset |
| **String Buffer** | sbuf.h | @ref sample_sbuf.c | Dynamic NUL-terminated string/byte buffer with embedded 256-byte slab pool |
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
| **Regular Expressions** | regexp.h | @ref sample_regexp.c | Fast NFA/backtracking regex engine with capture groups & Unicode support |
| **Charset Conversion** | cconv.h | @ref sample_cconv.c | Multi-codepage (UTF-8/16/32, CP125x, ISO-8859, KOI8-R, CP874) converter |
| **Extended Strings** | dgstr.h | @ref sample_dgstr.c | Portable `strlcpy`, `strtok_r`, BMH `strcasestr`/`memmem`, allocating & zero-alloc in-place (`_ip`) BASIC helpers (narrow & `_w`) |
| **Getline** | dggetline.h | @ref sample_dggetline.c | Portable `getline`/`getdelim`, pooled `sbuf` reader, Unicode `_w` & Win32 size probe |
| **Mapped Line Reader** | dgmapline.h | @ref sample_dgmapline.c | Multi-GB/s Win32/POSIX memory-mapped line reader (`dg_mapline`, `_w`, `_to_sbuf`) |
| **Mapped Binary File** | dgfilemap.h | @ref sample_dgfilemap.c | Endian-aware, bounds-checked memory-mapped binary reader (`dg_mget1..8`, `double`, `mview`) |

### System, Math, Hashing, Threading, Logging & CLI
| Module | Header | Sample | Description |
| :--- | :--- | :--- | :--- |
| **Command-Line Parser** | dggetopt.h | @ref sample_all.c | Enriched GNU-compatible `getopt_long` (narrow & `_w`) with auto-formatted `--help` |
| **Date & Time** | dgdatetime.h | @ref sample_dgdatetime.c | Delphi `TDateTime` toolkit, C `<time.h>` interop, Julian/Easter/Moon & 64-bit ticks |
| **Path & Filesystem** | dgpath.h | @ref sample_dgpath.c | Delphi `TPath`-style user dirs, Win32 32K UNC paths, `mkdir_p` & recursive `rmdir_r` |
| **Fast Fourier Transform** | dgfft.h | @ref sample_dgfft.c | O(N log N) Radix-2 & arbitrary prime Bluestein FFT, windows & fast convolution |
| **Hashes, CRC & GUIDs** | dghash.h | @ref sample_dghash.c | CRC-32, Adler-32, FNV-1a, MD5, SHA-1, SHA-256, HMAC-SHA256 & salted RFC-4122 GUIDs |
| **Multithreading** | dgthread.h | @ref sample_dgthread.c | Win32/POSIX threads, mutex, events, drift-free periodic/event timer & perf counters |
| **TCP/IP & UDP Networking** | dgnet.h | @ref sample_dgnet.c | Multithreaded TCP & UDP servers (worker pools on `dgthread`) and TCP/UDP clients |
| **TCP/IP Network Scanner** | dgscan.h | @ref sample_dgscan.c | Angry IP Scanner-style multithreaded IPv4/CIDR & port scanner core (sync & async GUI callbacks) |
| **Buffered Logger** | dglog.h | @ref sample_dglog.c | Thread-safe 32 KiB buffered file/console/callback logger (singleton & multi-instance) |
| **Version & Shutdown** | version.h | @ref sample_all.c | Library version/name queries and single-call global pool cleanup (`dglib_shutdown()`) |

---

## Quick Start

### C / C++
```c
#include "libdglib.h"

int main(void)
{
    printf("%s %s\n", libdglib_getname(NULL), libdglib_getversion(NULL));
    /* ... use any container, parser, or utility ... */
    dglib_shutdown(); /* cleanly releases all internal slab pools */
    return 0;
}
```

### Building
- **Windows DLL**: `mingw32-make -f Makefile.dll BUILD=release` → `lib/libdglib.dll`, `lib/libdglib_def.def`, `lib/libdglib.dll.a`
- **Static Archive**: `mingw32-make -f Makefile.static BUILD=release` → `lib/libdglib_static.a`
- **All-in-One Sample Runner**: `samples/makeall.bat` (Windows) or `samples/makeall.sh` (Linux + Valgrind), then `sample_all --help` or `sample_all --all`
- **Delphi / Free Pascal**: add `wrappers/libdglib.pas` to your project `uses` clause and deploy `libdglib.dll` alongside your executable.
