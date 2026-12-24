/******************************************************************************
 * MIT License
 * Copyright (c) 1989-2026 Dogging God in Thailand
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to deal
 * in the Software without restriction, including without limitation the rights
 * to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
 * copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in all
 * copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
 * OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
 * SOFTWARE.
 ******************************************************************************/

/**
 * @file sample_all.c
 * @brief Combined @c dggetopt-driven all-in-one test runner for all 57 modular
 *        @c libdglib samples (compiled with @c -DMODULE).
 *
 * Demonstrates @c dggetopt features end-to-end:
 *  - Explicit state initialization via dg_getopt_init(NULL).
 *  - Enriched ::dgoption table with @c desc fields and automatic help formatting
 *    via dg_getopt_print_help() (@c -h / @c --help).
 *  - Unified short + long flag setting (@c flag != NULL, @c val = short_char)
 *    for all 57 sample modules + @c -A / @c --all.
 *  - Long-only boolean flag (@c flag != NULL, @c val == 0) via @c --list.
 *  - Required-argument option (@c -f / @c --file @c <path>) + GCC-style
 *    option permutation + concatenated short options (e.g. @c -kqs).
 *  - Library metadata via libdglib_getname() / libdglib_getversion() and
 *    single-call pool teardown via dglib_shutdown().
 */

#include "libdglib.h"
#include "dggetopt.h"
#include "dgdatetime.h"
#include "version.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SAMPLE_COUNT 57

typedef int (*sample_entry_fn)(int argc, char *argv[]);

typedef struct sample_descriptor {
    const char     *name;
    char            short_opt;
    const char     *desc;
    sample_entry_fn fn;
    const char     *default_file; /* Passed as argv[1] when -f not supplied (or NULL) */
} sample_descriptor;

static int g_flag_help    = 0;
static int g_flag_version = 0;
static int g_flag_all     = 0;
static int g_flag_list    = 0;
static int g_run_flags[SAMPLE_COUNT];

static const sample_descriptor g_samples[SAMPLE_COUNT] = {
    /* Linear & Queue/Stack Containers */
    { "queue",    'q', "FIFO queue (dg_getline & dg_mapline)",            queue_test,         "sample_input.txt" },
    { "stack",    'k', "LIFO stack (dg_getline & dg_mapline)",            stack_test,         "sample_input.txt" },
    { "slist",    'l', "Singly-linked list & mergesort",                  slist_test,         "sample_guids.txt" },
    { "dlist",    'd', "Doubly-linked list & bidirectional walk",         dlist_test,         "sample_guids.txt" },
    { "rbuf",     'R', "Circular ring buffer",                            rbuf_test,          "sample_input.txt" },
    { "parray",   'p', "Dynamic pointer array (unpooled vs pooled)",      parray_test,        NULL               },

    /* Trees, Sets, Heaps, Spatial & Graph Structures */
    { "avl",      'a', "Self-balancing AVL tree",                         avl_test,           "sample_guids.txt" },
    { "avlset",   'Y', "Ordered mathematical set on AVL tree",            avlset_test,        NULL               },
    { "rbtree",   'r', "Red-Black tree (dg_getline + sbuf)",              rbtree_test,        "sample_guids.txt" },
    { "heap",     'z', "Binary priority queue (min/max heap)",            heap_test,          "sample_guids.txt" },
    { "skiplist", 'L', "Doubly-linked level-0 Skip List",                 skiplist_test,      NULL               },
    { "btree",    'B', "High-fanout B-Tree & dgfilemap file indexer",     btree_test,         NULL               },
    { "kdtree",   'K', "K-D Tree 3D ECEF aviation spatial index",         kdtree_test,        NULL               },
    { "trie",     't', "Prefix trie & autocomplete",                      trie_test,          NULL               },
    { "dom",      'o', "Generic n-ary DOM tree",                          dom_test,           "sample_guids.txt" },
    { "digraph",  'g', "Directed weighted graph, Dijkstra & TSP",         digraph_test,       "sample_guids.txt" },
    { "dsu",      'U', "Disjoint-Set Union (Union-Find & Kruskal MST)",   dsu_test,           NULL               },

    /* Hash, Cache, Bit & Memory Allocators */
    { "htab",     'H', "Hash table (unpooled vs pooled + hysteresis)",    htab_test,          "sample_guids.txt" },
    { "mmap",     'm', "Multimap dictionary",                             mmap_test,          "sample_input.txt" },
    { "lru",      'u', "O(1) bounded LRU cache",                          lru_test,           NULL               },
    { "bitset",   'b', "Dynamic bitset & bitwise algebra",                bitset_sample_test, NULL               },
    { "bloom",    'O', "Probabilistic Bloom filter on bitset",            bloom_test,         NULL               },
    { "mpool",    'M', "Fixed-block slab memory pool",                    mpool_test,         NULL               },
    { "arena",    'E', "Linear bump arena allocator",                     arena_test,         NULL               },
    { "sbuf",     's', "Slab-pooled dynamic string buffer",               sbuf_test,          NULL               },

    /* Parsers (SAX & DOM) */
    { "json",     'j', "JSON SAX & DOM parser",                           json_test,          NULL               },
    { "xml",      'x', "XML SAX & DOM parser",                            xml_test,           NULL               },
    { "html",     'w', "HTML SAX & DOM crawler parser",                   html_test,          NULL               },
    { "css",      'y', "CSS DOM selector & cascade parser",               css_test,           NULL               },
    { "csv",      'v', "RFC-4180 CSV/TSV SAX & DOM parser",               csv_test,           NULL               },
    { "ini",      'i', "INI DOM parser & Base64/Hex codecs",              ini_test,           NULL               },
    { "netrc",    'n', "Secret-safe .netrc DOM parser",                   netrc_test,         NULL               },
    { "httpconf", 'C', "Apache httpd.conf SAX & DOM parser",              httpconf_test,      NULL               },
    { "smbconf",  'S', "Samba smb.conf comment-aware SAX/DOM parser",     smbconf_test,       NULL               },
    { "sqconf",   'Q', "Squid squid.conf SAX & DOM parser",               sqconf_test,        NULL               },

    /* Auxiliary Toolset & System Wrappers */
    { "regexp",   'e', "Regex engine (aviation Lat/Lon, email, URI)",     regexp_test,        NULL               },
    { "cconv",    'c', "Character-set & Unicode converter",               cconv_test,         NULL               },
    { "dgstr",    'X', "Extended ANSI C89 string/memory & BASIC helpers", dgstr_test,         NULL               },
    { "getline",  'G', "Portable getline, sbuf & Unicode line reader",    dggetline_test,     NULL               },
    { "mapline",  'W', "Memory-mapped high-speed line reader",            dgmapline_test,     NULL               },
    { "filemap",  'I', "Memory-mapped typed binary file reader",          dgfilemap_test,     NULL               },
    { "datetime", 'D', "Delphi TDateTime, calendars, Easter & moon",      dgdatetime_test,    NULL               },
    { "path",     'P', "Delphi TPath, UNC paths & recursive rmdir_r",     dgpath_test,        NULL               },
    { "fft",      'F', "O(N log N) Radix-2 & Bluestein FFT + convolve",   dgfft_test,         NULL               },
    { "dgmem",    'N', "Host RAM query, heap compaction & dg_defrag",     dgmem_test,         NULL               },
    { "dghash",   'Z', "CRC-32, MD5, SHA-1/256, HMAC & salted GUIDs",     dghash_test,        NULL               },
    { "thread",   'T', "Win32/POSIX threads, mutex, events & timer",      dgthread_test,      NULL               },
    { "log",      'J', "Thread-safe 32 KiB buffered logger (dglog)",      dglog_test,         NULL               },
    { "net",      '2', "Multithreaded TCP/IP & UDP servers & clients",    dgnet_test,         NULL               },
    { "scan",     '3', "Angry IP Scanner-style multithreaded IP scanner", dgscan_test,        NULL               },
    { "dgsort",   '4', "Introsort/qsort, Shellsort, Mergesort & bsearch", dgsort_test,        NULL               },
    { "dirlist",  '5', "Iterative ls/find directory lister & wildcards",  dgdirlist_test,     NULL               },
    { "passwd",   '6', "Strong Chrome-like & phonetic password generator",dgpasswd_test,      NULL               },
    { "regexpw",  '7', "Native wide-char (wchar_t) Unicode regex engine", regexp_w_test,      NULL               },
    { "sbufw",    '8', "Slab-pooled wide (wchar_t) dynamic string buffer",sbuf_w_test,        NULL               },
    { "alloc",    '9', "Pluggable global custom allocator (dgalloc)",     dgalloc_test,       NULL               },
    { "matrix",   '0', "Poolable 2D/3D dense & sparse matrices (dgmatrix)", dgmatrix_test,    NULL               }
};

typedef struct run_record {
    const char *name;
    int         rc;
    double      ms;
} run_record;

int main(int argc, char *argv[])
{
    dgoption opts[SAMPLE_COUNT + 6];
    char optstring[128];
    size_t ostr_pos;
    size_t i;
    int c;
    int opt_idx;
    const char *override_file;
    int any_selected;
    run_record results[SAMPLE_COUNT];
    size_t ran_count;
    size_t failed_count;
    dg_dt_u64 suite_t0_us;
    dg_dt_u64 suite_t0_ms;

    dg_alloc_init();
    memset(g_run_flags, 0, sizeof(g_run_flags));
    override_file = NULL;

    /* Build dgoption table dynamically from g_samples + control flags */
    opts[0].name    = "help";
    opts[0].has_arg = DG_NO_ARGUMENT;
    opts[0].flag    = &g_flag_help;
    opts[0].val     = 'h';
    opts[0].desc    = "Display this help message and exit";

    opts[1].name    = "version";
    opts[1].has_arg = DG_NO_ARGUMENT;
    opts[1].flag    = &g_flag_version;
    opts[1].val     = 'V';
    opts[1].desc    = "Display libdglib name and version";

    opts[2].name    = "all";
    opts[2].has_arg = DG_NO_ARGUMENT;
    opts[2].flag    = &g_flag_all;
    opts[2].val     = 'A';
    opts[2].desc    = "Run all 57 modular sample test suites";

    opts[3].name    = "file";
    opts[3].has_arg = DG_REQUIRED_ARGUMENT;
    opts[3].flag    = NULL;
    opts[3].val     = 'f';
    opts[3].desc    = "Override input file path passed to selected test(s)";

    opts[4].name    = "list";
    opts[4].has_arg = DG_NO_ARGUMENT;
    opts[4].flag    = &g_flag_list;
    opts[4].val     = 0; /* Long-only boolean flag (flag != NULL, val == 0) */
    opts[4].desc    = "List all 57 sample modules with short/long switches";

    ostr_pos = 0;
    optstring[ostr_pos++] = 'h';
    optstring[ostr_pos++] = 'V';
    optstring[ostr_pos++] = 'A';
    optstring[ostr_pos++] = 'f';
    optstring[ostr_pos++] = ':';

    for (i = 0; i < (size_t)SAMPLE_COUNT; i++) {
        opts[5 + i].name    = g_samples[i].name;
        opts[5 + i].has_arg = DG_NO_ARGUMENT;
        opts[5 + i].flag    = &g_run_flags[i];
        opts[5 + i].val     = (int)(unsigned char)g_samples[i].short_opt;
        opts[5 + i].desc    = g_samples[i].desc;
        optstring[ostr_pos++] = g_samples[i].short_opt;
    }

    opts[5 + SAMPLE_COUNT].name    = NULL;
    opts[5 + SAMPLE_COUNT].has_arg = 0;
    opts[5 + SAMPLE_COUNT].flag    = NULL;
    opts[5 + SAMPLE_COUNT].val     = 0;
    opts[5 + SAMPLE_COUNT].desc    = NULL;
    optstring[ostr_pos] = '\0';

    /* Explicit startup initialization of global dg_getopt state */
    dg_getopt_init(NULL);

    opt_idx = 0;
    while ((c = dg_getopt_long(argc, argv, optstring, opts, &opt_idx)) != -1) {
        if (c == 'f') {
            override_file = optarg;
        } else if (c == '?') {
            fprintf(stderr, "Try '%s --help' for the full list of options.\n",
                    (argc > 0 && argv[0] != NULL) ? argv[0] : "sample_all");
            dglib_shutdown();
            return 1;
        }
        /* c == 1 (short/long flag set) and c == 0 (long-only flag set) already updated flags */
    }

    /* Optional positional file operand (if -f was not explicitly given) */
    if (override_file == NULL && optind < argc) {
        override_file = argv[optind];
    }

    if (g_flag_version) {
        printf("%s version %s (60 core modules, %d modular sample suites)\n",
               libdglib_getname(NULL), libdglib_getversion(NULL), SAMPLE_COUNT);
        if (!g_flag_help && !g_flag_list && !g_flag_all) {
            any_selected = 0;
            for (i = 0; i < (size_t)SAMPLE_COUNT; i++) {
                if (g_run_flags[i]) {
                    any_selected = 1;
                    break;
                }
            }
            if (!any_selected) {
                dglib_shutdown();
                return 0;
            }
        }
    }

    if (g_flag_list) {
        printf("Available %s sample suites (%d total):\n",
               libdglib_getname(NULL), SAMPLE_COUNT);
        for (i = 0; i < (size_t)SAMPLE_COUNT; i++) {
            printf("  %2lu. -%c, --%-10s : %s\n",
                   (unsigned long)(i + 1),
                   g_samples[i].short_opt,
                   g_samples[i].name,
                   g_samples[i].desc);
        }
        dglib_shutdown();
        return 0;
    }

    any_selected = g_flag_all;
    for (i = 0; i < (size_t)SAMPLE_COUNT; i++) {
        if (g_run_flags[i]) {
            any_selected = 1;
            break;
        }
    }

    if (g_flag_help || !any_selected) {
        dg_getopt_print_help(stdout,
                             (argc > 0 && argv[0] != NULL) ? argv[0] : "sample_all",
                             "[OPTIONS] [INPUT_FILE]",
                             opts);
        dglib_shutdown();
        return g_flag_help ? 0 : 1;
    }

    suite_t0_us  = dg_dt_tick_us64();
    suite_t0_ms  = dg_dt_tick_count64();
    ran_count    = 0;
    failed_count = 0;

    for (i = 0; i < (size_t)SAMPLE_COUNT; i++) {
        if (g_flag_all || g_run_flags[i]) {
            char *sub_argv[3];
            int sub_argc;
            const char *use_file;
            dg_dt_u64 t0;
            int rc;

            printf("\n====================================================================\n");
            printf("[%2lu] Running %-10s (-%c / --%s)\n",
                   (unsigned long)(ran_count + 1),
                   g_samples[i].name,
                   g_samples[i].short_opt,
                   g_samples[i].name);
            printf("====================================================================\n");

            sub_argv[0] = (char *)g_samples[i].name;
            use_file = (override_file != NULL) ? override_file : g_samples[i].default_file;
            if (use_file != NULL) {
                sub_argv[1] = (char *)use_file;
                sub_argv[2] = NULL;
                sub_argc    = 2;
            } else {
                sub_argv[1] = NULL;
                sub_argc    = 1;
            }

            t0 = dg_dt_tick_us64();
            rc = g_samples[i].fn(sub_argc, sub_argv);
            results[ran_count].name = g_samples[i].name;
            results[ran_count].rc   = rc;
            results[ran_count].ms   = (double)(dg_dt_tick_us64() - t0) / 1000.0;
            if (rc != 0) {
                failed_count++;
            }
            ran_count++;
        }
    }

    /* Shut down all global library memory pools cleanly in one call */
    dglib_shutdown();

    printf("\n====================================================================\n");
    printf("%s %s — Test Suite Summary (%lu ran, %lu passed, %lu failed)\n",
           libdglib_getname(NULL), libdglib_getversion(NULL),
           (unsigned long)ran_count,
           (unsigned long)(ran_count - failed_count),
           (unsigned long)failed_count);
    printf("====================================================================\n");
    for (i = 0; i < ran_count; i++) {
        printf("  %2lu. %-12s : %-4s  (%8.3f ms)\n",
               (unsigned long)(i + 1),
               results[i].name,
               (results[i].rc == 0) ? "PASS" : "FAIL",
               results[i].ms);
    }
    printf("--------------------------------------------------------------------\n");
    printf("Total suite elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - suite_t0_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - suite_t0_ms));

    return (failed_count == 0) ? 0 : 1;
}
