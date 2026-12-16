/**
 * @file rbuf.h
 * @brief Bounded circular (ring) buffer with single flat allocation.
 *
 * Implements a cache-friendly circular FIFO / rolling-window buffer where the
 * element backing storage is allocated contiguously immediately after the
 * @c rbuf header in a single @c calloc block (`RBUF_BUFFER`). Tracks explicit
 * element count so 100% of @c capacity slots are usable without wasting a
 * sentinel slot. Strictly compliant with ANSI C (C89/C90).
 */
#ifndef RBUF_H
#define RBUF_H
#include "libdglib.h"

/**
 * @brief Circular (ring) buffer container descriptor.
 *
 * The contiguous backing array of `capacity * elem_size` bytes immediately
 * follows this header in memory and is accessed via @ref RBUF_BUFFER.
 */
typedef struct rbuf {
    size_t capacity;  /**< Maximum number of elements the buffer can hold */
    size_t elem_size; /**< Size of each stored element in bytes */
    size_t head;      /**< Write slot index (0 .. capacity - 1) */
    size_t tail;      /**< Read slot index of the oldest element (0 .. capacity - 1) */
    size_t count;     /**< Number of active elements currently stored */
    void *user_ctx;   /**< Opaque caller context pointer */
} rbuf;

/**
 * @brief Return a pointer to the contiguous backing byte buffer following @p r.
 *
 * @param r Pointer to an @c rbuf descriptor (NULL-safe).
 * @return @c unsigned @c char* pointing to slot 0, or NULL if @p r is NULL.
 */
#define RBUF_BUFFER(r) \
    ((r) != NULL ? (unsigned char *)(void *)((const char *)(r) + sizeof(rbuf)) : NULL)

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Allocate and initialize a circular buffer holding @p capacity elements
 *        of @p elem_size bytes each.
 *
 * Allocates the @c rbuf header and backing element array in a single
 * zero-initialized block.
 *
 * @param capacity  Maximum number of elements (must be >= 1).
 * @param elem_size Byte size of each element (must be >= 1).
 * @return Pointer to the initialized @c rbuf, or NULL on invalid args, overflow, or OOM.
 */
rbuf EXPORT *rbuf_init(size_t capacity, size_t elem_size);

/**
 * @brief Reset read/write indices and element count to zero in O(1) time.
 *
 * Keeps the allocated backing storage intact so the buffer can be reused
 * immediately without heap reallocation.
 *
 * @param r Target circular buffer (NULL-safe).
 */
void EXPORT rbuf_clear(rbuf *r);

/**
 * @brief Free the circular buffer and its contiguous backing storage.
 *
 * @param r Target circular buffer (NULL-safe).
 */
void EXPORT rbuf_kill(rbuf *r);

/**
 * @brief Push a copy of @p elem onto the back of the buffer in strict FIFO mode.
 *
 * Rejects the insertion without modifying the buffer if @p r is already full.
 *
 * @param r    Target circular buffer.
 * @param elem Pointer to the element bytes to copy into the buffer.
 * @return 0 on success, or -1 if @p r is NULL, @p elem is NULL, or @p r is full.
 * @sa rbuf_push_overwrite(), rbuf_pop()
 */
int EXPORT rbuf_push(rbuf *r, const void *elem);

/**
 * @brief Push a copy of @p elem onto the back of the buffer, overwriting the
 *        oldest element if full (rolling-window mode).
 *
 * @param r    Target circular buffer.
 * @param elem Pointer to the element bytes to copy into the buffer.
 * @return 0 if inserted into a free slot, 1 if the oldest element was
 *         overwritten, or -1 on invalid arguments.
 * @sa rbuf_push(), rbuf_pop()
 */
int EXPORT rbuf_push_overwrite(rbuf *r, const void *elem);

/**
 * @brief Remove the oldest element from the front of the buffer and optionally
 *        copy its bytes into @p out_elem.
 *
 * Pass @p out_elem as NULL to discard the oldest element without copying.
 *
 * @param r        Target circular buffer.
 * @param out_elem Destination buffer of at least @c r->elem_size bytes, or NULL.
 * @return 0 on success, or -1 if @p r is NULL or empty.
 * @sa rbuf_peek(), rbuf_push()
 */
int EXPORT rbuf_pop(rbuf *r, void *out_elem);

/**
 * @brief Return a direct pointer to the oldest element without removing it.
 *
 * @note The returned pointer remains valid only until the next mutating
 *       operation (rbuf_pop(), rbuf_push_overwrite(), rbuf_clear(), or rbuf_kill()).
 *
 * @param r Target circular buffer.
 * @return Pointer to the oldest element in backing storage, or NULL if empty.
 * @sa rbuf_at(), rbuf_pop()
 */
void EXPORT *rbuf_peek(const rbuf *r);

/**
 * @brief Return a direct pointer to the element at logical offset @p index.
 *
 * Index `0` addresses the oldest element (`rbuf_peek(r)`), and index
 * `rbuf_size(r) - 1` addresses the most recently pushed element.
 *
 * @note The returned pointer remains valid only until the next mutating
 *       operation on @p r.
 *
 * @param r     Target circular buffer.
 * @param index Zero-based logical offset from the oldest element (`0 <= index < count`).
 * @return Pointer to the requested element in backing storage, or NULL if out of range.
 * @sa rbuf_peek(), rbuf_size()
 */
void EXPORT *rbuf_at(const rbuf *r, size_t index);

/**
 * @brief Return the number of active elements currently stored in the buffer.
 *
 * @param r Target circular buffer.
 * @return Active element count (0 if @p r is NULL).
 */
size_t EXPORT rbuf_size(const rbuf *r);

/**
 * @brief Return the maximum element capacity of the buffer.
 *
 * @param r Target circular buffer.
 * @return Maximum element count (0 if @p r is NULL).
 */
size_t EXPORT rbuf_capacity(const rbuf *r);

/**
 * @brief Test whether the circular buffer contains zero elements.
 *
 * @param r Target circular buffer.
 * @return 1 if @p r is NULL or empty, 0 otherwise.
 */
int EXPORT rbuf_is_empty(const rbuf *r);

/**
 * @brief Test whether the circular buffer has reached its maximum capacity.
 *
 * @param r Target circular buffer.
 * @return 1 if @p r is non-NULL and full (`count == capacity`), 0 otherwise.
 */
int EXPORT rbuf_is_full(const rbuf *r);

#ifdef __cplusplus
}
#endif


/**
 * @example sample_rbuf.c
 * Beginner sample demonstrating the single-allocation bounded circular
 */
#endif /* RBUF_H */