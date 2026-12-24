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
 * @file arena.c
 * @brief Implementation of the region-based linear bump allocator (Arena).
 */

#include "libdglib.h"
#include "arena.h"

#define ARENA_MAX_AUTO_BLOCK ((size_t)16 * 1024 * 1024)

/* return 1 if n is a non-zero power of two, 0 otherwise */
static int arena_is_pow2(size_t n)
{
    return (n != 0 && (n & (n - 1)) == 0) ? 1 : 0;
}

/* align byte offset inside `base` upward to `align` (power of two); returns (size_t)-1 on overflow */
static size_t arena_align_offset(const unsigned char *base, size_t offset, size_t align)
{
    size_t addr;
    size_t rem;
    size_t pad;

    addr = (size_t)(base + offset);
    rem = addr & (align - 1);
    if (rem != 0) {
        pad = align - rem;
        if (pad > ((size_t)-1) - offset) {
            return (size_t)-1;
        }
        offset += pad;
    }
    return offset;
}

/* allocate a single region block holding `capacity` usable payload bytes */
static arena_block *arena_new_block(size_t capacity)
{
    arena_block *b;

    if (capacity == 0 || capacity > ((size_t)-1 - ARENA_BLOCK_HDR_SIZE)) {
        return NULL;
    }

    b = (arena_block *)g_dg_alloc.malloc_fn(ARENA_BLOCK_HDR_SIZE + capacity);
    if (b != NULL) {
        b->next = NULL;
        b->capacity = capacity;
        b->used = 0;
    }
    return b;
}

/* compute capacity for the next newly allocated region block */
static size_t arena_next_block_cap(const arena *a, size_t min_needed)
{
    size_t cap;

    cap = a->default_block_size;
    if (a->auto_grow && a->tail != NULL) {
        if (a->tail->capacity < ARENA_MAX_AUTO_BLOCK) {
            if (a->tail->capacity > ARENA_MAX_AUTO_BLOCK / 2) {
                cap = ARENA_MAX_AUTO_BLOCK;
            } else {
                cap = a->tail->capacity * 2;
            }
        } else {
            cap = ARENA_MAX_AUTO_BLOCK;
        }
    }

    if (cap < a->default_block_size) {
        cap = a->default_block_size;
    }

    if (cap < min_needed) {
        cap = min_needed;
    }

    return cap;
}

/**
 * @brief Allocate and initialize a new linear arena with fixed baseline block sizing.
 *
 * @param block_size Usable byte capacity of each region block (0 = default 64 KiB).
 * @return Pointer to the initialized @c arena, or NULL on allocation failure.
 */
arena *arena_init(size_t block_size)
{
    return arena_init_ex(block_size, 0);
}

/**
 * @brief Allocate and initialize a new linear arena with optional geometric block growth.
 *
 * @param block_size Initial usable byte capacity per region block (0 = default 64 KiB).
 * @param auto_grow  Non-zero to double subsequent block capacities, 0 for constant sizing.
 * @return Pointer to the initialized @c arena, or NULL on allocation failure.
 */
arena *arena_init_ex(size_t block_size, int auto_grow)
{
    arena *a;
    arena_block *first;
    size_t cap;

    cap = (block_size == 0) ? ARENA_DEFAULT_BLOCK_SIZE : block_size;

    a = (arena *)g_dg_alloc.calloc_fn(1, sizeof(arena));
    if (a == NULL) {
        return NULL;
    }

    first = arena_new_block(cap);
    if (first == NULL) {
        g_dg_alloc.free_fn(a);
        return NULL;
    }

    a->head = first;
    a->tail = first;
    a->curr = first;
    a->default_block_size = cap;
    a->total_allocated = 0;
    a->total_capacity = cap;
    a->peak_allocated = 0;
    a->alloc_count = 0;
    a->auto_grow = (auto_grow != 0) ? 1 : 0;

    return a;
}

/**
 * @brief Reset all region blocks in O(blocks), keeping allocated memory warm for reuse.
 *
 * @param a Target arena (NULL-safe).
 */
void arena_clear(arena *a)
{
    arena_block *b;

    if (a == NULL) {
        return;
    }

    for (b = a->head; b != NULL; b = b->next) {
        b->used = 0;
    }

    a->curr = a->head;
    a->total_allocated = 0;
}

/**
 * @brief Release all secondary region blocks and reset the primary block to empty.
 *
 * @param a Target arena (NULL-safe).
 */
void arena_trim(arena *a)
{
    arena_block *b;
    arena_block *next;

    if (a == NULL) {
        return;
    }

    if (a->head == NULL) {
        a->tail = NULL;
        a->curr = NULL;
        a->total_allocated = 0;
        a->total_capacity = 0;
        return;
    }

    b = a->head->next;
    while (b != NULL) {
        next = b->next;
        g_dg_alloc.free_fn(b);
        b = next;
    }

    a->head->next = NULL;
    a->head->used = 0;
    a->tail = a->head;
    a->curr = a->head;
    a->total_allocated = 0;
    a->total_capacity = a->head->capacity;
}

/**
 * @brief Free all chained region blocks and destroy the arena container completely.
 *
 * @param a Target arena (NULL-safe).
 */
void arena_kill(arena *a)
{
    arena_block *b;
    arena_block *next;

    if (a == NULL) {
        return;
    }

    b = a->head;
    while (b != NULL) {
        next = b->next;
        g_dg_alloc.free_fn(b);
        b = next;
    }

    g_dg_alloc.free_fn(a);
}

/**
 * @brief Allocate @p size uninitialized bytes aligned to @c ARENA_DEFAULT_ALIGN.
 *
 * @param a    Target arena.
 * @param size Number of bytes to allocate (returns NULL if 0).
 * @return Aligned pointer into the arena, or NULL if @p a is NULL, @p size == 0, or OOM.
 */
void *arena_alloc(arena *a, size_t size)
{
    return arena_alloc_aligned(a, size, ARENA_DEFAULT_ALIGN);
}

/**
 * @brief Allocate and zero-initialize an array of @p nmemb elements of @p size bytes each.
 *
 * @param a     Target arena.
 * @param nmemb Number of elements.
 * @param size  Byte size of each element.
 * @return Zero-initialized aligned pointer, or NULL on invalid args, overflow, or OOM.
 */
void *arena_calloc(arena *a, size_t nmemb, size_t size)
{
    size_t total;
    void *ptr;

    if (a == NULL || nmemb == 0 || size == 0) {
        return NULL;
    }

    if (size > ((size_t)-1) / nmemb) {
        return NULL;
    }

    total = nmemb * size;
    ptr = arena_alloc_aligned(a, total, ARENA_DEFAULT_ALIGN);
    if (ptr != NULL) {
        memset(ptr, 0, total);
    }

    return ptr;
}

/**
 * @brief Allocate @p size uninitialized bytes aligned to an explicit power-of-two boundary.
 *
 * @param a         Target arena.
 * @param size      Number of bytes to allocate (returns NULL if 0).
 * @param alignment Required alignment in bytes (must be a non-zero power of two).
 * @return Aligned pointer into the arena, or NULL on invalid args or OOM.
 */
void *arena_alloc_aligned(arena *a, size_t size, size_t alignment)
{
    arena_block *b;
    unsigned char *base;
    size_t aligned_off;
    size_t new_used;
    size_t min_cap;
    size_t cap;

    if (a == NULL || size == 0 || !arena_is_pow2(alignment)) {
        return NULL;
    }

    /* 1. Try current block and any subsequent warm blocks already in the chain */
    b = a->curr;
    while (b != NULL) {
        base = ARENA_BLOCK_DATA(b);
        aligned_off = arena_align_offset(base, b->used, alignment);
        if (aligned_off >= b->used && aligned_off <= b->capacity &&
            size <= b->capacity - aligned_off) {
            new_used = aligned_off + size;
            a->total_allocated += (new_used - b->used);
            if (a->total_allocated > a->peak_allocated) {
                a->peak_allocated = a->total_allocated;
            }
            b->used = new_used;
            a->curr = b;
            a->alloc_count++;
            return (void *)(base + aligned_off);
        }
        b = b->next;
    }

    /* 2. Allocate and chain a new region block guaranteed to satisfy alignment + size */
    if (size > ((size_t)-1) - (alignment - 1)) {
        return NULL;
    }
    min_cap = size + (alignment - 1);
    cap = arena_next_block_cap(a, min_cap);

    b = arena_new_block(cap);
    if (b == NULL) {
        return NULL;
    }

    base = ARENA_BLOCK_DATA(b);
    aligned_off = arena_align_offset(base, 0, alignment);
    if (aligned_off > b->capacity || size > b->capacity - aligned_off) {
        g_dg_alloc.free_fn(b);
        return NULL;
    }

    if (a->tail != NULL) {
        a->tail->next = b;
    } else {
        a->head = b;
    }
    a->tail = b;
    a->curr = b;
    if (cap <= ((size_t)-1) - a->total_capacity) {
        a->total_capacity += cap;
    } else {
        a->total_capacity = (size_t)-1;
    }

    new_used = aligned_off + size;
    b->used = new_used;
    a->total_allocated += new_used;
    if (a->total_allocated > a->peak_allocated) {
        a->peak_allocated = a->total_allocated;
    }
    a->alloc_count++;

    return (void *)(base + aligned_off);
}

/**
 * @brief Resize an existing arena allocation from @p old_size to @p new_size bytes.
 *
 * @param a        Target arena.
 * @param ptr      Existing pointer allocated from @p a (or NULL).
 * @param old_size Previous byte size of @p ptr.
 * @param new_size Desired byte size.
 * @return Pointer to resized memory, or NULL on invalid args or OOM.
 */
void *arena_realloc(arena *a, void *ptr, size_t old_size, size_t new_size)
{
    unsigned char *base;
    unsigned char *tip;
    unsigned char *uptr;
    size_t start_off;
    size_t delta;
    void *new_ptr;

    if (a == NULL || new_size == 0) {
        return NULL;
    }

    if (ptr == NULL) {
        return arena_alloc(a, new_size);
    }

    uptr = (unsigned char *)ptr;

    /* Check if ptr sits right at the active tip of a->curr for O(1) in-place resize */
    if (old_size > 0 && a->curr != NULL && a->curr->used >= old_size) {
        base = ARENA_BLOCK_DATA(a->curr);
        tip = base + a->curr->used;
        if (uptr >= base && uptr <= tip && (size_t)(tip - uptr) == old_size) {
            start_off = (size_t)(uptr - base);
            if (new_size <= a->curr->capacity - start_off) {
                if (new_size >= old_size) {
                    delta = new_size - old_size;
                    a->curr->used += delta;
                    a->total_allocated += delta;
                    if (a->total_allocated > a->peak_allocated) {
                        a->peak_allocated = a->total_allocated;
                    }
                } else {
                    delta = old_size - new_size;
                    a->curr->used -= delta;
                    if (a->total_allocated >= delta) {
                        a->total_allocated -= delta;
                    }
                }
                return ptr;
            }
        }
    }

    /* Shrinking an interior allocation requires no movement */
    if (new_size <= old_size) {
        return ptr;
    }

    /* Fallback: allocate a fresh block and copy existing bytes */
    new_ptr = arena_alloc(a, new_size);
    if (new_ptr == NULL) {
        return NULL;
    }

    if (old_size > 0) {
        memcpy(new_ptr, ptr, old_size);
    }

    return new_ptr;
}

/**
 * @brief Resize an existing arena allocation and zero-initialize any newly added bytes.
 *
 * @param a        Target arena.
 * @param ptr      Existing pointer allocated from @p a (or NULL).
 * @param old_size Previous byte size of @p ptr.
 * @param new_size Desired byte size.
 * @return Pointer to resized memory, or NULL on invalid args or OOM.
 */
void *arena_realloc_zero(arena *a, void *ptr, size_t old_size, size_t new_size)
{
    void *res;

    res = arena_realloc(a, ptr, old_size, new_size);
    if (res != NULL && new_size > old_size) {
        memset((unsigned char *)res + old_size, 0, new_size - old_size);
    }
    return res;
}

/**
 * @brief Duplicate a NUL-terminated C string into the arena.
 *
 * @param a   Target arena.
 * @param str Source NUL-terminated string.
 * @return Arena-allocated NUL-terminated copy, or NULL if @p a or @p str is NULL or OOM.
 */
char *arena_strdup(arena *a, const char *str)
{
    size_t len;
    char *copy;

    if (a == NULL || str == NULL) {
        return NULL;
    }

    len = strlen(str);
    copy = (char *)arena_alloc_aligned(a, len + 1, 1);
    if (copy != NULL) {
        memcpy(copy, str, len + 1);
    }

    return copy;
}

/**
 * @brief Duplicate at most @p max_len characters of @p str into the arena, NUL-terminated.
 *
 * @param a       Target arena.
 * @param str     Source string (may lack a NUL terminator within @p max_len bytes).
 * @param max_len Maximum number of characters to copy before appending `'\\0'`.
 * @return Arena-allocated NUL-terminated copy, or NULL if @p a or @p str is NULL or OOM.
 */
char *arena_strndup(arena *a, const char *str, size_t max_len)
{
    size_t len;
    char *copy;

    if (a == NULL || str == NULL) {
        return NULL;
    }

    len = 0;
    while (len < max_len && str[len] != '\0') {
        len++;
    }

    copy = (char *)arena_alloc_aligned(a, len + 1, 1);
    if (copy != NULL) {
        if (len > 0) {
            memcpy(copy, str, len);
        }
        copy[len] = '\0';
    }

    return copy;
}

/**
 * @brief Duplicate an arbitrary @p size-byte memory buffer into the arena.
 *
 * @param a    Target arena.
 * @param src  Source byte buffer.
 * @param size Number of bytes to copy (must be >= 1).
 * @return Aligned arena-allocated copy, or NULL on invalid args or OOM.
 */
void *arena_memdup(arena *a, const void *src, size_t size)
{
    void *copy;

    if (a == NULL || src == NULL || size == 0) {
        return NULL;
    }

    copy = arena_alloc(a, size);
    if (copy != NULL) {
        memcpy(copy, src, size);
    }

    return copy;
}

/**
 * @brief Capture a lightweight checkpoint of the arena's current allocation state.
 *
 * @param a Source arena.
 * @return Snapshot @c arena_mark value (zeroed if @p a is NULL).
 */
arena_mark arena_save(const arena *a)
{
    arena_mark mark;

    if (a == NULL || a->curr == NULL) {
        mark.block = NULL;
        mark.used = 0;
        return mark;
    }

    mark.block = a->curr;
    mark.used = a->curr->used;
    return mark;
}

/**
 * @brief Roll back the arena's allocation cursor to a previously captured @p mark.
 *
 * @param a    Target arena.
 * @param mark Checkpoint previously returned by arena_save().
 */
void arena_restore(arena *a, arena_mark mark)
{
    arena_block *b;
    size_t active_bytes;
    int found;

    if (a == NULL) {
        return;
    }

    if (mark.block == NULL) {
        if (mark.used == 0) {
            arena_clear(a);
        }
        return;
    }

    /* Verify mark.block belongs to this arena and sum used bytes up to mark */
    active_bytes = 0;
    found = 0;
    for (b = a->head; b != NULL; b = b->next) {
        if (b == mark.block) {
            if (mark.used > b->capacity) {
                return;
            }
            found = 1;
            active_bytes += mark.used;
            break;
        }
        active_bytes += b->used;
    }

    if (!found) {
        return;
    }

    mark.block->used = mark.used;
    for (b = mark.block->next; b != NULL; b = b->next) {
        b->used = 0;
    }

    a->curr = mark.block;
    a->total_allocated = active_bytes;
}

/**
 * @brief Check whether @p ptr lies within the currently active region of any block in @p a.
 *
 * @param a   Target arena.
 * @param ptr Pointer to test.
 * @return 1 if @p ptr falls inside an active allocation region of @p a, 0 otherwise.
 */
int arena_owns(const arena *a, const void *ptr)
{
    const arena_block *b;
    const unsigned char *uptr;
    const unsigned char *base;

    if (a == NULL || ptr == NULL) {
        return 0;
    }

    uptr = (const unsigned char *)ptr;
    for (b = a->head; b != NULL; b = b->next) {
        base = ARENA_BLOCK_DATA(b);
        if (uptr >= base && uptr < base + b->used) {
            return 1;
        }
    }

    return 0;
}

/**
 * @brief Return the total number of active payload bytes currently allocated in @p a.
 *
 * @param a Source arena.
 * @return Active allocated bytes (0 if @p a is NULL).
 */
size_t arena_allocated(const arena *a)
{
    return (a != NULL) ? a->total_allocated : 0;
}

/**
 * @brief Return the total usable payload capacity across all chained blocks in @p a.
 *
 * @param a Source arena.
 * @return Total capacity in bytes (0 if @p a is NULL).
 */
size_t arena_capacity(const arena *a)
{
    return (a != NULL) ? a->total_capacity : 0;
}

/**
 * @brief Return the remaining free bytes available in the arena's active tip block.
 *
 * @param a Source arena.
 * @return Remaining bytes in @c a->curr before a new block is needed (0 if @p a is NULL).
 */
size_t arena_remaining(const arena *a)
{
    if (a == NULL || a->curr == NULL) {
        return 0;
    }
    return a->curr->capacity - a->curr->used;
}

/**
 * @brief Return the number of region blocks currently chained in @p a.
 *
 * @param a Source arena.
 * @return Number of chained @c arena_block regions (0 if @p a is NULL).
 */
size_t arena_block_count(const arena *a)
{
    const arena_block *b;
    size_t count;

    if (a == NULL) {
        return 0;
    }

    count = 0;
    for (b = a->head; b != NULL; b = b->next) {
        count++;
    }
    return count;
}

/**
 * @brief Populate @p out_stats with current memory usage and telemetry counters.
 *
 * @param a         Source arena.
 * @param out_stats Destination @c arena_stats structure.
 */
void arena_get_stats(const arena *a, arena_stats *out_stats)
{
    if (out_stats == NULL) {
        return;
    }

    memset(out_stats, 0, sizeof(arena_stats));
    if (a == NULL) {
        return;
    }

    out_stats->block_count = arena_block_count(a);
    out_stats->default_block_size = a->default_block_size;
    out_stats->total_allocated = a->total_allocated;
    out_stats->total_capacity = a->total_capacity;
    out_stats->peak_allocated = a->peak_allocated;
    out_stats->alloc_count = a->alloc_count;
}