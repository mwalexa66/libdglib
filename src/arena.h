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
 * @file arena.h
 * @brief Region-based linear bump allocator (Arena) with checkpoints and bulk reset.
 *
 * Provides fast O(1) variable-size bump allocation across an intrusive chain of
 * contiguous memory regions (`arena_block`), custom power-of-two alignment,
 * in-place tip reallocation, LIFO checkpoint save/restore (`arena_save` /
 * `arena_restore`), and O(blocks) warm resets (`arena_clear`).
 * Strictly compliant with ANSI C (C89/C90).
 */

#ifndef ARENA_H
#define ARENA_H

#include "libdglib.h"

#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    define EXPORT __declspec(dllexport)
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif

/** @brief Default region block payload size in bytes (64 KiB) when 0 is passed. */
#define ARENA_DEFAULT_BLOCK_SIZE ((size_t)65536)

/**
 * @union arena_align_u
 * @brief Union used to determine strict C89 fundamental alignment on the target platform.
 */
typedef union arena_align_u {
    void *ptr_val;          /**< Data pointer alignment */
    long long_val;          /**< Long integer alignment */
    double double_val;      /**< Floating-point alignment */
    void (*fn_val)(void);   /**< Function pointer alignment */
} arena_align_u;

/** @brief Default alignment boundary in bytes used by arena_alloc() and arena_calloc(). */
#define ARENA_DEFAULT_ALIGN (sizeof(arena_align_u))

/**
 * @struct arena_block
 * @brief Intrusive memory region header preceding its contiguous bump-allocation buffer.
 */
typedef struct arena_block {
    struct arena_block *next;   /**< Next region block in the singly-linked chain */
    size_t capacity;            /**< Usable byte capacity of this block (excluding header) */
    size_t used;                /**< Number of bytes currently allocated from this block */
} arena_block;

/**
 * @brief Size of @c arena_block rounded up to @c ARENA_DEFAULT_ALIGN so user payload
 *        buffers start on a strict fundamental alignment boundary on all targets.
 */
#define ARENA_BLOCK_HDR_SIZE \
    ((sizeof(arena_block) + (ARENA_DEFAULT_ALIGN - 1)) & ~(ARENA_DEFAULT_ALIGN - 1))

/**
 * @brief Convert an @c arena_block header pointer to the start of its usable byte region.
 * @param b Pointer to an @c arena_block header.
 * @return @c unsigned @c char* pointing to the first usable payload byte.
 */
#define ARENA_BLOCK_DATA(b) ((unsigned char *)(b) + ARENA_BLOCK_HDR_SIZE)

/**
 * @struct arena_mark
 * @brief Lightweight LIFO checkpoint capturing the allocation cursor of an arena.
 *
 * Obtained via arena_save() and passed to arena_restore() to roll back all
 * allocations made after the checkpoint in O(1) without freeing region blocks.
 */
typedef struct arena_mark {
    arena_block *block; /**< Active region block when the checkpoint was captured */
    size_t used;        /**< Byte offset within @c block when the checkpoint was captured */
} arena_mark;

/**
 * @struct arena_stats
 * @brief Diagnostic memory utilization and allocation telemetry snapshot.
 */
typedef struct arena_stats {
    size_t block_count;         /**< Number of chained region blocks currently allocated */
    size_t default_block_size;  /**< Baseline payload capacity for new region blocks */
    size_t total_allocated;     /**< Active allocated payload bytes across all blocks */
    size_t total_capacity;      /**< Total usable payload capacity across all blocks */
    size_t peak_allocated;      /**< High-water mark of @c total_allocated bytes */
    size_t alloc_count;         /**< Cumulative allocation requests served */
} arena_stats;

/**
 * @struct arena
 * @brief Region-based bump allocator container descriptor.
 */
typedef struct arena {
    arena_block *head;          /**< First region block in the chain */
    arena_block *tail;          /**< Last region block in the chain */
    arena_block *curr;          /**< Current active region block serving bump allocations */
    size_t default_block_size;  /**< Minimum byte capacity for newly created region blocks */
    size_t total_allocated;     /**< Total active allocated bytes across all blocks */
    size_t total_capacity;      /**< Total usable byte capacity across all blocks */
    size_t peak_allocated;      /**< Peak active allocated bytes observed */
    size_t alloc_count;         /**< Number of allocation calls performed */
    int auto_grow;              /**< Non-zero to geometrically scale new block sizes */
    void *user_ctx;             /**< Opaque caller context pointer */
} arena;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize a new linear arena with fixed baseline block sizing.
 *
 * Pre-allocates the initial region block of @p block_size usable bytes
 * (or @c ARENA_DEFAULT_BLOCK_SIZE when @p block_size is 0).
 *
 * @param block_size Usable byte capacity of each region block (0 = default 64 KiB).
 * @return Pointer to the initialized @c arena, or NULL on allocation failure.
 */
arena EXPORT *arena_init(size_t block_size);

/**
 * @brief Allocate and initialize a new linear arena with optional geometric block growth.
 *
 * When @p auto_grow is non-zero, each newly chained region doubles the previous
 * block's capacity (up to 16 MiB) to minimize OS allocations for large workloads.
 *
 * @param block_size Initial usable byte capacity per region block (0 = default 64 KiB).
 * @param auto_grow  Non-zero to double subsequent block capacities, 0 for constant sizing.
 * @return Pointer to the initialized @c arena, or NULL on allocation failure.
 */
arena EXPORT *arena_init_ex(size_t block_size, int auto_grow);

/**
 * @brief Reset all region blocks in O(blocks), keeping allocated memory warm for reuse.
 *
 * Sets @c used = 0 across every chained block and rewinds @c curr back to @c head
 * without calling @c free(), eliminating allocation overhead across repeated passes.
 *
 * @param a Target arena (NULL-safe).
 */
void EXPORT arena_clear(arena *a);

/**
 * @brief Release all secondary region blocks and reset the primary block to empty.
 *
 * Frees every block after @c head and rewinds @c head->used = 0, reclaiming excess
 * memory while keeping the arena ready for immediate reuse.
 *
 * @param a Target arena (NULL-safe).
 */
void EXPORT arena_trim(arena *a);

/**
 * @brief Free all chained region blocks and destroy the arena container completely.
 *
 * @param a Target arena (NULL-safe).
 */
void EXPORT arena_kill(arena *a);

/**
 * @brief Allocate @p size uninitialized bytes aligned to @c ARENA_DEFAULT_ALIGN.
 *
 * @param a    Target arena.
 * @param size Number of bytes to allocate (returns NULL if 0).
 * @return Aligned pointer into the arena, or NULL if @p a is NULL, @p size == 0, or OOM.
 */
void EXPORT *arena_alloc(arena *a, size_t size);

/**
 * @brief Allocate and zero-initialize an array of @p nmemb elements of @p size bytes each.
 *
 * Guards against @p nmemb * @p size multiplication overflow and aligns to
 * @c ARENA_DEFAULT_ALIGN.
 *
 * @param a     Target arena.
 * @param nmemb Number of elements.
 * @param size  Byte size of each element.
 * @return Zero-initialized aligned pointer, or NULL on invalid args, overflow, or OOM.
 */
void EXPORT *arena_calloc(arena *a, size_t nmemb, size_t size);

/**
 * @brief Allocate @p size uninitialized bytes aligned to an explicit power-of-two boundary.
 *
 * @param a         Target arena.
 * @param size      Number of bytes to allocate (returns NULL if 0).
 * @param alignment Required alignment in bytes (must be a non-zero power of two).
 * @return Aligned pointer into the arena, or NULL on invalid args or OOM.
 */
void EXPORT *arena_alloc_aligned(arena *a, size_t size, size_t alignment);

/**
 * @brief Resize an existing arena allocation from @p old_size to @p new_size bytes.
 *
 * - If @p ptr is NULL, behaves identically to arena_alloc(a, new_size).
 * - If @p new_size <= @p old_size, shrinks in place (if at the tip) and returns @p ptr.
 * - If @p ptr is the most recent allocation at the tip of @c a->curr and fits within
 *   the current block's remaining capacity, extends in place in O(1) with zero copying.
 * - Otherwise allocates a new aligned block and copies @p old_size bytes.
 *
 * @param a        Target arena.
 * @param ptr      Existing pointer allocated from @p a (or NULL).
 * @param old_size Previous byte size of @p ptr.
 * @param new_size Desired byte size.
 * @return Pointer to resized memory, or NULL on invalid args or OOM.
 */
void EXPORT *arena_realloc(arena *a, void *ptr, size_t old_size, size_t new_size);

/**
 * @brief Resize an existing arena allocation and zero-initialize any newly added bytes.
 *
 * Identical to arena_realloc(), except newly appended bytes beyond @p old_size
 * are cleared to zero when @p new_size > @p old_size.
 *
 * @param a        Target arena.
 * @param ptr      Existing pointer allocated from @p a (or NULL).
 * @param old_size Previous byte size of @p ptr.
 * @param new_size Desired byte size.
 * @return Pointer to resized memory, or NULL on invalid args or OOM.
 */
void EXPORT *arena_realloc_zero(arena *a, void *ptr, size_t old_size, size_t new_size);

/**
 * @brief Duplicate a NUL-terminated C string into the arena.
 *
 * @param a   Target arena.
 * @param str Source NUL-terminated string.
 * @return Arena-allocated NUL-terminated copy, or NULL if @p a or @p str is NULL or OOM.
 */
char EXPORT *arena_strdup(arena *a, const char *str);

/**
 * @brief Duplicate at most @p max_len characters of @p str into the arena, NUL-terminated.
 *
 * @param a       Target arena.
 * @param str     Source string (may lack a NUL terminator within @p max_len bytes).
 * @param max_len Maximum number of characters to copy before appending `'\\0'`.
 * @return Arena-allocated NUL-terminated copy, or NULL if @p a or @p str is NULL or OOM.
 */
char EXPORT *arena_strndup(arena *a, const char *str, size_t max_len);

/**
 * @brief Duplicate an arbitrary @p size-byte memory buffer into the arena.
 *
 * @param a    Target arena.
 * @param src  Source byte buffer.
 * @param size Number of bytes to copy (must be >= 1).
 * @return Aligned arena-allocated copy, or NULL on invalid args or OOM.
 */
void EXPORT *arena_memdup(arena *a, const void *src, size_t size);

/**
 * @brief Capture a lightweight checkpoint of the arena's current allocation state.
 *
 * Pair with arena_restore() to discard temporary scratch allocations made after
 * the checkpoint while keeping memory blocks warm in the arena.
 *
 * @param a Source arena.
 * @return Snapshot @c arena_mark value (zeroed if @p a is NULL).
 */
arena_mark EXPORT arena_save(const arena *a);

/**
 * @brief Roll back the arena's allocation cursor to a previously captured @p mark.
 *
 * Rewinds @c mark.block->used to @c mark.used, resets @c used = 0 on all subsequent
 * blocks in the chain so they remain warm for reuse, and updates @c total_allocated.
 * Does nothing if @p mark does not belong to @p a.
 *
 * @param a    Target arena.
 * @param mark Checkpoint previously returned by arena_save().
 */
void EXPORT arena_restore(arena *a, arena_mark mark);

/**
 * @brief Check whether @p ptr lies within the currently active region of any block in @p a.
 *
 * @param a   Target arena.
 * @param ptr Pointer to test.
 * @return 1 if @p ptr falls inside an active allocation region of @p a, 0 otherwise.
 */
int EXPORT arena_owns(const arena *a, const void *ptr);

/**
 * @brief Return the total number of active payload bytes currently allocated in @p a.
 *
 * @param a Source arena.
 * @return Active allocated bytes (0 if @p a is NULL).
 */
size_t EXPORT arena_allocated(const arena *a);

/**
 * @brief Return the total usable payload capacity across all chained blocks in @p a.
 *
 * @param a Source arena.
 * @return Total capacity in bytes (0 if @p a is NULL).
 */
size_t EXPORT arena_capacity(const arena *a);

/**
 * @brief Return the remaining free bytes available in the arena's active tip block.
 *
 * @param a Source arena.
 * @return Remaining bytes in @c a->curr before a new block is needed (0 if @p a is NULL).
 */
size_t EXPORT arena_remaining(const arena *a);

/**
 * @brief Return the number of region blocks currently chained in @p a.
 *
 * @param a Source arena.
 * @return Number of chained @c arena_block regions (0 if @p a is NULL).
 */
size_t EXPORT arena_block_count(const arena *a);

/**
 * @brief Populate @p out_stats with current memory usage and telemetry counters.
 *
 * @param a         Source arena.
 * @param out_stats Destination @c arena_stats structure.
 */
void EXPORT arena_get_stats(const arena *a, arena_stats *out_stats);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_arena.c
 * Beginner guide to the region-based linear bump allocator (@c arena.c)
 */
#endif /* ARENA_H */