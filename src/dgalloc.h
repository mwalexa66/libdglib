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
 * Zero-overhead pluggable global allocator (direct function-pointer table)
 ******************************************************************************/

/**
 * @file dgalloc.h
 * @brief Zero-overhead pluggable global memory allocator for @c libdglib.
 *
 * Every internal allocation across all @c libdglib modules invokes the fields
 * of ::g_dg_alloc directly (@c g_dg_alloc.malloc_fn, @c g_dg_alloc.calloc_fn,
 * @c g_dg_alloc.realloc_fn, @c g_dg_alloc.free_fn) with no intermediate
 * wrapper subroutine call and no runtime @c NULL checks on the hot path.
 *
 * ### Initialization Rules
 * - **Windows DLL (@c libdglib.dll)**: dg_alloc_init() is called automatically
 *   from @c DllMain (@c DLL_PROCESS_ATTACH) when the DLL is loaded, binding
 *   ::g_dg_alloc to the C RTL's @c malloc, @c calloc, @c realloc, and @c free.
 * - **Linux / POSIX Shared Library (@c libdglib.so)**: dg_alloc_init() is
 *   called automatically from the shared-object constructor entrypoint
 *   (@c __attribute__((constructor))) when the @c .so is loaded.
 * - **Static Library (@c libdglib_static.a / @c libdglib_static.lib or direct
 *   source compilation)**: **You MUST call dg_alloc_init() (or dg_alloc_set() /
 *   dg_alloc_set_hooks()) once at program startup before calling any allocating
 *   library routine**, symmetrically to calling dglib_shutdown() before exit.
 *
 * ### Custom Allocators
 * Host applications in C, C++, Delphi, Free Pascal (@c GetMem / @c AllocMem /
 * @c ReallocMem / @c FreeMem), Rust, or Java can replace ::g_dg_alloc via
 * dg_alloc_set() or dg_alloc_set_hooks() so every intrusive node, slab pool,
 * arena, and buffer shares the host heap, leak detector, or Valgrind tracker.
 *
 * @warning All four function pointers installed via dg_alloc_set() or
 *          dg_alloc_set_hooks() MUST be non-@c NULL and conform to standard
 *          ANSI C semantics (@c free_fn(NULL) is a no-op;
 *          @c realloc_fn(NULL, n) allocates; @c realloc_fn(p, 0) frees and
 *          returns @c NULL). Passing @c NULL function pointers causes
 *          undefined behavior when the library allocates memory.
 * @warning Always destroy all live library objects and call dglib_shutdown()
 *          before switching or resetting the active allocator.
 */

#ifndef DGALLOC_H
#define DGALLOC_H

#include <stddef.h>

#ifndef EXPORT
#  define EXPORT
#endif

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Custom @c malloc callback signature.
 * @param size Number of bytes to allocate.
 * @return Pointer to allocated block, or @c NULL on failure.
 */
typedef void *(*dg_malloc_fn)(size_t size);

/**
 * @brief Custom @c calloc callback signature.
 * @param nmemb Number of elements.
 * @param size  Size of each element in bytes.
 * @return Pointer to zero-initialized block, or @c NULL on overflow/failure.
 */
typedef void *(*dg_calloc_fn)(size_t nmemb, size_t size);

/**
 * @brief Custom @c realloc callback signature.
 * @param ptr  Existing block allocated by this allocator (may be @c NULL).
 * @param size New requested size in bytes (@c 0 frees @p ptr and returns @c NULL).
 * @return Pointer to resized block, or @c NULL on failure (leaving @p ptr intact).
 */
typedef void *(*dg_realloc_fn)(void *ptr, size_t size);

/**
 * @brief Custom @c free callback signature.
 * @param ptr Pointer to release (must safely ignore @c NULL).
 */
typedef void (*dg_free_fn)(void *ptr);

/**
 * @struct dg_allocator
 * @brief Function-pointer table holding the active global allocator hooks.
 *
 * All four fields are called directly by library modules through ::g_dg_alloc
 * and must always be valid non-@c NULL function pointers.
 */
typedef struct dg_allocator {
    dg_malloc_fn  malloc_fn;  /**< Direct @c malloc hook (must be non-NULL). */
    dg_calloc_fn  calloc_fn;  /**< Direct @c calloc hook (must be non-NULL). */
    dg_realloc_fn realloc_fn; /**< Direct @c realloc hook (must be non-NULL). */
    dg_free_fn    free_fn;    /**< Direct @c free hook (must be non-NULL). */
} dg_allocator;

/**
 * @brief Active global allocator table invoked directly by all @c libdglib modules.
 *
 * Automatically initialized to standard C RTL @c malloc / @c calloc /
 * @c realloc / @c free by @c DllMain (@c libdglib.dll) and the shared-object
 * constructor (@c libdglib.so). For static builds, call dg_alloc_init() at
 * program startup.
 */
extern dg_allocator g_dg_alloc;

/**
 * @brief Initialize ::g_dg_alloc to the default C RTL @c malloc, @c calloc,
 *        @c realloc, and @c free routines.
 *
 * Called automatically at load time for Windows DLLs (@c DllMain) and
 * Linux/POSIX shared objects (@c __attribute__((constructor))).
 *
 * **Required at startup for static library builds** (@c libdglib_static.a /
 * @c libdglib_static.lib) unless you immediately install a custom allocator
 * via dg_alloc_set() or dg_alloc_set_hooks().
 */
void EXPORT dg_alloc_init(void);

/**
 * @brief Install a global custom allocator table into ::g_dg_alloc.
 *
 * Passing @c NULL restores the default C RTL allocator via dg_alloc_init().
 * Otherwise all four fields of @p alloc are copied directly into ::g_dg_alloc
 * with zero runtime wrapper overhead.
 *
 * @param alloc Pointer to a fully populated ::dg_allocator, or @c NULL to reset.
 */
void EXPORT dg_alloc_set(const dg_allocator *alloc);

/**
 * @brief Convenience setter installing all four allocator hooks directly.
 *
 * All four callbacks must be valid non-@c NULL function pointers.
 *
 * @param malloc_fn  Direct @c malloc callback.
 * @param calloc_fn  Direct @c calloc callback.
 * @param realloc_fn Direct @c realloc callback.
 * @param free_fn    Direct @c free callback.
 */
void EXPORT dg_alloc_set_hooks(dg_malloc_fn malloc_fn,
                               dg_calloc_fn calloc_fn,
                               dg_realloc_fn realloc_fn,
                               dg_free_fn free_fn);

/**
 * @brief Copy the currently active ::g_dg_alloc table into @p out_alloc.
 *
 * @param out_alloc Destination structure (no-op if @c NULL).
 */
void EXPORT dg_alloc_get(dg_allocator *out_alloc);

/**
 * @brief Restore ::g_dg_alloc back to the default C RTL routines.
 *
 * Equivalent to calling dg_alloc_init().
 */
void EXPORT dg_alloc_reset(void);

/**
 * @brief Query whether a custom allocator is currently installed.
 *
 * @return @c 1 if custom hooks are active, @c 0 if using the default C RTL.
 */
int EXPORT dg_alloc_is_custom(void);

#ifdef __cplusplus
}
#endif

/**
 * @example sample_dgalloc.c
 * Zero-overhead custom memory allocator instrumentation, leak tracking across
 * library containers, and RTL default reset (Valgrind-clean).
 */
#endif /* DGALLOC_H */
