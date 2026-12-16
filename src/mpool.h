/**
 * @file mpool.h
 * @brief Fixed-block slab memory pool with intrusive O(1) free list.
 *
 * Allocates uniform-size memory blocks from chained contiguous slabs
 * (`mpool_chunk`) using a bump pointer for fresh slots and an intrusive
 * single-linked free list (`mpool_slot`) embedded inside recycled blocks for
 * zero per-block metadata overhead. Supports O(chunks) warm resets via
 * mpool_clear(). Strictly compliant with ANSI C (C89/C90).
 */
#ifndef MPOOL_H
#define MPOOL_H

#include "libdglib.h"
#include <stddef.h>

#ifndef EXPORT
#  if defined(_WIN32) || defined(__CYGWIN__)
#    define EXPORT __declspec(dllexport)
#  elif defined(__GNUC__) && __GNUC__ >= 4
#    define EXPORT __attribute__((visibility("default")))
#  else
#    define EXPORT
#  endif
#endif

/**
 * @brief Union used to determine strict C89 fundamental alignment on the target platform.
 */
typedef union mpool_align_u {
    void *ptr_val;          /**< Data pointer alignment */
    long long_val;          /**< Long integer alignment */
    double double_val;      /**< Floating-point alignment */
    void (*fn_val)(void);   /**< Function pointer alignment */
} mpool_align_u;

/** @brief Fundamental alignment boundary in bytes for slab headers and blocks. */
#define MPOOL_ALIGN_SIZE        (sizeof(mpool_align_u))

/** @brief Round @p n up to the next multiple of @ref MPOOL_ALIGN_SIZE. */
#define MPOOL_ALIGN_UP(n)       (((n) + (MPOOL_ALIGN_SIZE - 1)) & ~(MPOOL_ALIGN_SIZE - 1))

/**
 * @brief Intrusive free-list node stored inside the payload bytes of a freed block.
 */
typedef struct mpool_slot {
    struct mpool_slot *next;    /**< Next recycled block in the pool's free list */
} mpool_slot;

/**
 * @brief Contiguous slab chunk header preceding @c capacity fixed-size blocks.
 */
typedef struct mpool_chunk {
    struct mpool_chunk *next;   /**< Next slab chunk in the pool's singly-linked list */
    size_t capacity;            /**< Total number of blocks in this slab */
    size_t used;                /**< Number of blocks bump-allocated so far in this slab */
} mpool_chunk;

/** @brief Aligned byte offset from an @c mpool_chunk header to block 0. */
#define MPOOL_CHUNK_HEADER_SIZE (MPOOL_ALIGN_UP(sizeof(mpool_chunk)))

/**
 * @brief Return a pointer to the first usable block byte region inside slab @p c.
 * @param c Pointer to an @c mpool_chunk header (NULL-safe).
 * @return @c unsigned @c char* pointing to block 0, or NULL if @p c is NULL.
 */
#define MPOOL_CHUNK_DATA(c)     ((c) != NULL ? ((unsigned char *)(c) + MPOOL_CHUNK_HEADER_SIZE) : NULL)

/**
 * @brief Fixed-block slab memory pool container descriptor.
 */
typedef struct mpool {
    mpool_chunk *chunks;        /**< Head of the singly-linked list of allocated slabs */
    mpool_chunk *tail_chunk;    /**< Tail slab where newly grown slabs are appended */
    mpool_chunk *alloc_chunk;   /**< Current slab serving sequential bump allocations */
    mpool_slot *free_list;      /**< LIFO intrusive free list of recycled blocks */
    size_t block_size;          /**< Maximum usable payload size requested per block */
    size_t stride;              /**< Aligned byte distance between consecutive block starts */
    size_t blocks_per_chunk;    /**< Number of blocks allocated in each new slab */
    size_t active_count;        /**< Number of blocks currently checked out by callers */
    size_t total_capacity;      /**< Total block capacity across all allocated slabs */
    void *user_ctx;             /**< Opaque caller context pointer */
} mpool;

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize a fixed-block memory pool.
 *
 * Pre-allocates the initial slab of @p blocks_per_chunk blocks (or 64 blocks
 * when @p blocks_per_chunk is 0). Each block guarantees at least @p block_size
 * usable bytes aligned to @ref MPOOL_ALIGN_SIZE.
 *
 * @param block_size       Maximum usable payload size per allocation (must be >= 1).
 * @param blocks_per_chunk Number of blocks per slab chunk (0 = default 64).
 * @return Pointer to the initialized @c mpool, or NULL on invalid args, overflow, or OOM.
 */
mpool EXPORT *mpool_init(size_t block_size, size_t blocks_per_chunk);

/**
 * @brief Reset all slabs in O(chunks), keeping allocated memory warm for reuse.
 *
 * Rewinds every slab's bump cursor to zero and clears the free list without
 * calling @c free(), invalidating all previously checked-out blocks in bulk.
 *
 * @param p Target memory pool (NULL-safe).
 */
void EXPORT mpool_clear(mpool *p);

/**
 * @brief Free all allocated slabs and destroy the memory pool container.
 *
 * @param p Target memory pool (NULL-safe).
 */
void EXPORT mpool_kill(mpool *p);

/**
 * @brief Allocate one fixed-size block from the pool in amortized O(1) time.
 *
 * Reuses a block from @c free_list if available; otherwise bump-allocates from
 * @c alloc_chunk, automatically chaining a new slab if all existing slabs are full.
 * Passing @p size == 0 is permitted and returns a valid @c block_size block.
 *
 * @param p    Target memory pool.
 * @param size Requested byte size (must satisfy `size <= p->block_size`).
 * @return Aligned pointer to a block of @c p->block_size bytes, or NULL on error/OOM.
 */
void EXPORT *mpool_malloc(mpool *p, size_t size);

/**
 * @brief Allocate and zero-initialize one block from the pool in amortized O(1) time.
 *
 * Guards against @p nmemb * @p size multiplication overflow and zeroes all
 * @c p->block_size bytes of the returned block.
 *
 * @param p     Target memory pool.
 * @param nmemb Number of elements.
 * @param size  Byte size of each element (`nmemb * size <= p->block_size`).
 * @return Zero-initialized aligned block pointer, or NULL on invalid args, overflow, or OOM.
 */
void EXPORT *mpool_calloc(mpool *p, size_t nmemb, size_t size);

/**
 * @brief Return a previously allocated block back to the pool's free list in O(1).
 *
 * Validates that @p ptr is a valid aligned block owned by @p p before pushing it
 * onto @c free_list. Safe no-op if @p p or @p ptr is NULL.
 *
 * @param p   Target memory pool.
 * @param ptr Block pointer previously returned by mpool_malloc() or mpool_calloc().
 */
void EXPORT mpool_free(mpool *p, void *ptr);

/**
 * @brief Return the maximum usable payload size per block in @p p.
 *
 * @param p Source memory pool.
 * @return Usable block size in bytes (0 if @p p is NULL).
 */
size_t EXPORT mpool_block_size(const mpool *p);

/**
 * @brief Return the number of blocks currently checked out from @p p.
 *
 * @param p Source memory pool.
 * @return Active allocated block count (0 if @p p is NULL).
 */
size_t EXPORT mpool_active_count(const mpool *p);

/**
 * @brief Return the total block capacity across all slabs currently allocated in @p p.
 *
 * @param p Source memory pool.
 * @return Total block capacity (0 if @p p is NULL).
 */
size_t EXPORT mpool_capacity(const mpool *p);

/**
 * @brief Test whether @p ptr is a valid aligned block address within an active slab of @p p.
 *
 * @param p   Source memory pool.
 * @param ptr Pointer to test.
 * @return 1 if @p ptr is an exact block start within a bump-allocated slab region of @p p,
 *         0 otherwise.
 */
int EXPORT mpool_owns(const mpool *p, const void *ptr);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_mpool.c
 * Beginner walkthrough demonstrating how the fixed-block slab memory
 */
#endif /* MPOOL_H */