/**
 * @file libdglib.h
 * @brief Master umbrella header for the Dogging God 89 (@c libdglib / @c Libcdata)
 *        strict ANSI C89 standalone utility and data-structures library.
 *
 * Pulls in standard C headers, defines the cross-platform ::EXPORT symbol
 * visibility macro, and includes all public module headers in @c src/.
 */

#ifndef LIBDGLIB_H
#define LIBDGLIB_H

/* std c include files */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include <signal.h>
#include <stddef.h>
#include <ctype.h>
#include <stdarg.h>
#include <wchar.h>
#include <float.h>
#include <errno.h>
#include <limits.h>
#include <time.h>
#include <stdint.h>

#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    define EXPORT __declspec(dllexport)
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif

/* define various wrappers to fallback nin ansi c funcs
 * to our routines
 */

/* header files for the cdata library */
#include "version.h"
#include "queue.h"
#include "stack.h"
#include "slist.h"
#include "skiplist.h"
#include "dlist.h"
#include "htab.h"
#include "rbuf.h"
#include "rbtree.h"
#include "heap.h"
#include "mpool.h"
#include "sbuf.h"
#include "sbuf_w.h"
#include "dom.h"
#include "json.h"
#include "xml.h"
#include "ini.h"
#include "mmap.h"
#include "avl.h"
#include "avlset.h"
#include "kdtree.h"
#include "digraph.h"
#include "css.h"
#include "csv.h"
#include "netrc.h"
#include "httpconf.h"
#include "smbconf.h"
#include "sqconf.h"
#include "cconv.h"
#include "bitset.h"
#include "bloom.h"
#include "btree.h"
#include "dsu.h"
#include "html.h"
#include "parray.h"
#include "lru.h"
#include "trie.h"
#include "arena.h"
#include "version.h"
#include "dgfilemap.h"
#include "regexp.h"
#include "regexp_w.h"
#include "dggetline.h"
#include "dggetopt.h"
#include "dgmapline.h"
#include "dgfilemap.h"
#include "dgfft.h"
#include "dgdatetime.h"
#include "dgdirlist.h"
#include "dgpath.h"
#include "dgmem.h"
#include "dghash.h"
#include "dgpasswd.h"
#include "dgstr.h"
#include "dgthread.h"
#include "dglog.h"
#include "dgnet.h"
#include "dgscan.h"
#include "dgsort.h"
#include "e6b.h"

#endif
