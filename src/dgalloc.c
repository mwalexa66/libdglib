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
 *
 * Zero-overhead pluggable global allocator implementation
 ******************************************************************************/

/**
 * @file dgalloc.c
 * @brief Implementation of the zero-overhead global allocator table (::g_dg_alloc).
 */

#include "libdglib.h"
#include "dgalloc.h"
#include <stdlib.h>

/* Active global allocator table called directly by all library modules */
dg_allocator g_dg_alloc = { NULL, NULL, NULL, NULL };
static int g_dg_alloc_custom = 0;

void EXPORT dg_alloc_init(void)
{
    g_dg_alloc.malloc_fn  = malloc;
    g_dg_alloc.calloc_fn  = calloc;
    g_dg_alloc.realloc_fn = realloc;
    g_dg_alloc.free_fn    = free;
    g_dg_alloc_custom     = 0;
}

#if defined(BUILDING_SO) && (defined(__GNUC__) || defined(__clang__))
/* Shared-object load-time initializer for POSIX/Linux libdglib.so */
static void dg_so_alloc_init(void) __attribute__((constructor));
static void dg_so_alloc_init(void)
{
    dg_alloc_init();
}
#endif

void EXPORT dg_alloc_set(const dg_allocator *alloc)
{
    if (alloc == NULL) {
        dg_alloc_init();
        return;
    }
    g_dg_alloc.malloc_fn  = alloc->malloc_fn;
    g_dg_alloc.calloc_fn  = alloc->calloc_fn;
    g_dg_alloc.realloc_fn = alloc->realloc_fn;
    g_dg_alloc.free_fn    = alloc->free_fn;
    g_dg_alloc_custom     = 1;
}

void EXPORT dg_alloc_set_hooks(dg_malloc_fn malloc_fn,
                               dg_calloc_fn calloc_fn,
                               dg_realloc_fn realloc_fn,
                               dg_free_fn free_fn)
{
    g_dg_alloc.malloc_fn  = malloc_fn;
    g_dg_alloc.calloc_fn  = calloc_fn;
    g_dg_alloc.realloc_fn = realloc_fn;
    g_dg_alloc.free_fn    = free_fn;
    g_dg_alloc_custom     = 1;
}

void EXPORT dg_alloc_get(dg_allocator *out_alloc)
{
    if (out_alloc == NULL) {
        return;
    }
    *out_alloc = g_dg_alloc;
}

void EXPORT dg_alloc_reset(void)
{
    dg_alloc_init();
}

int EXPORT dg_alloc_is_custom(void)
{
    return g_dg_alloc_custom;
}
