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
 * dynamic string buffer implementation with embedded fixed-block mpool
 ******************************************************************************/

#include "libdglib.h"
#include "sbuf.h"

/****************************************************************************
 * embedded fixed-block memory pool engine (self-contained, static linkage)
 ****************************************************************************/
#define SBUF_POOL_SLAB_BLOCKS 128
#define SBUF_POOL_ALIGN_SIZE  sizeof(void *)
#define SBUF_POOL_ALIGN(n)    (((n) + (SBUF_POOL_ALIGN_SIZE - 1)) & ~(SBUF_POOL_ALIGN_SIZE - 1))

typedef struct sbuf_pool_slot {
    struct sbuf_pool_slot *next;
} sbuf_pool_slot;

typedef struct sbuf_pool_chunk {
    struct sbuf_pool_chunk *next;
    size_t capacity;
    size_t used;
} sbuf_pool_chunk;

typedef struct sbuf_pool {
    sbuf_pool_chunk *chunks;
    sbuf_pool_chunk *tail_chunk;
    sbuf_pool_chunk *alloc_chunk;
    sbuf_pool_slot *free_list;
    size_t stride;
    size_t blocks_per_chunk;
    int initialized;
} sbuf_pool;

#define SBUF_CHUNK_DATA(c) ((unsigned char *)((sbuf_pool_chunk *)(c) + 1))

static sbuf_pool g_hdr_pool;
static sbuf_pool g_buf_pool;

static sbuf_pool_chunk *sbuf_pool_new_chunk(size_t stride, size_t blocks)
{
    sbuf_pool_chunk *chunk;

    if (stride == 0 || blocks == 0) {
        return NULL;
    }

    if (blocks > ((size_t)-1 - sizeof(sbuf_pool_chunk)) / stride) {
        return NULL;
    }

    chunk = (sbuf_pool_chunk *)g_dg_alloc.malloc_fn(sizeof(sbuf_pool_chunk) + (blocks * stride));
    if (chunk != NULL) {
        chunk->next = NULL;
        chunk->capacity = blocks;
        chunk->used = 0;
    }

    return chunk;
}

static int sbuf_pool_ensure(sbuf_pool *p, size_t block_size, size_t blocks)
{
    size_t stride;
    sbuf_pool_chunk *first;

    if (p->initialized) {
        return 0;
    }

    stride = SBUF_POOL_ALIGN(block_size);
    if (stride < sizeof(sbuf_pool_slot)) {
        stride = sizeof(sbuf_pool_slot);
    }

    first = sbuf_pool_new_chunk(stride, blocks);
    if (first == NULL) {
        return -1;
    }

    p->chunks = first;
    p->tail_chunk = first;
    p->alloc_chunk = first;
    p->free_list = NULL;
    p->stride = stride;
    p->blocks_per_chunk = blocks;
    p->initialized = 1;

    return 0;
}

static void *sbuf_pool_alloc(sbuf_pool *p)
{
    sbuf_pool_slot *slot;
    sbuf_pool_chunk *chunk;
    void *ptr;

    if (!p->initialized) {
        return NULL;
    }

    if (p->free_list != NULL) {
        slot = p->free_list;
        p->free_list = slot->next;
        slot->next = NULL;
        return (void *)slot;
    }

    chunk = p->alloc_chunk;
    while (chunk != NULL && chunk->used == chunk->capacity) {
        chunk = chunk->next;
    }

    if (chunk == NULL) {
        chunk = sbuf_pool_new_chunk(p->stride, p->blocks_per_chunk);
        if (chunk == NULL) {
            return NULL;
        }
        p->tail_chunk->next = chunk;
        p->tail_chunk = chunk;
    }

    p->alloc_chunk = chunk;
    ptr = SBUF_CHUNK_DATA(chunk) + (chunk->used * p->stride);
    chunk->used++;

    return ptr;
}

static void sbuf_pool_free(sbuf_pool *p, void *ptr)
{
    sbuf_pool_slot *slot;

    if (ptr == NULL || !p->initialized) {
        return;
    }

    slot = (sbuf_pool_slot *)ptr;
    slot->next = p->free_list;
    p->free_list = slot;
}

static void sbuf_pool_destroy(sbuf_pool *p)
{
    sbuf_pool_chunk *curr;
    sbuf_pool_chunk *next;

    curr = p->chunks;
    while (curr != NULL) {
        next = curr->next;
        g_dg_alloc.free_fn(curr);
        curr = next;
    }

    p->chunks = NULL;
    p->tail_chunk = NULL;
    p->alloc_chunk = NULL;
    p->free_list = NULL;
    p->stride = 0;
    p->blocks_per_chunk = 0;
    p->initialized = 0;
}

/****************************************************************************
 * creation, clearance, destruction, and pool cleanup
 ****************************************************************************/
sbuf *sbuf_init(size_t initial_capacity)
{
    sbuf *sb;
    size_t req;

    if (initial_capacity == ((size_t)-1)) {
        return NULL;
    }

    if (sbuf_pool_ensure(&g_hdr_pool, sizeof(sbuf), SBUF_POOL_SLAB_BLOCKS) != 0) {
        return NULL;
    }
    if (sbuf_pool_ensure(&g_buf_pool, SBUF_POOL_BUF_SIZE, SBUF_POOL_SLAB_BLOCKS) != 0) {
        return NULL;
    }

    sb = (sbuf *)sbuf_pool_alloc(&g_hdr_pool);
    if (sb == NULL) {
        return NULL;
    }

    req = initial_capacity + 1;
    if (req <= SBUF_POOL_BUF_SIZE) {
        sb->data = (char *)sbuf_pool_alloc(&g_buf_pool);
        if (sb->data == NULL) {
            sbuf_pool_free(&g_hdr_pool, sb);
            return NULL;
        }
        sb->capacity = SBUF_POOL_BUF_SIZE;
        sb->is_pooled = 1;
    } else {
        sb->data = (char *)g_dg_alloc.malloc_fn(req);
        if (sb->data == NULL) {
            sbuf_pool_free(&g_hdr_pool, sb);
            return NULL;
        }
        sb->capacity = req;
        sb->is_pooled = 0;
    }

    sb->len = 0;
    sb->data[0] = '\0';

    return sb;
}

sbuf *sbuf_from_mem(const void *data, size_t len)
{
    sbuf *sb;

    if (data == NULL && len > 0) {
        return NULL;
    }

    sb = sbuf_init(len);
    if (sb == NULL) {
        return NULL;
    }

    if (len > 0) {
        memcpy(sb->data, data, len);
        sb->len = len;
        sb->data[len] = '\0';
    }

    return sb;
}

sbuf *sbuf_from_cstr(const char *str)
{
    if (str == NULL) {
        return sbuf_init(0);
    }
    return sbuf_from_mem(str, strlen(str));
}

sbuf *sbuf_clone(const sbuf *sb)
{
    if (sb == NULL) {
        return NULL;
    }
    return sbuf_from_mem(sb->data, sb->len);
}

sbuf *sbuf_substr(const sbuf *sb, size_t pos, size_t len)
{
    size_t avail;

    if (sb == NULL || pos > sb->len) {
        return NULL;
    }

    if (sb->data == NULL) {
        return (pos == 0 && sb->len == 0) ? sbuf_init(0) : NULL;
    }

    avail = sb->len - pos;
    if (len > avail) {
        len = avail;
    }

    return sbuf_from_mem(sb->data + pos, len);
}

void sbuf_clear(sbuf *sb)
{
    if (sb == NULL) {
        return;
    }

    sb->len = 0;
    if (sb->data != NULL) {
        sb->data[0] = '\0';
    }
}

void sbuf_kill(sbuf *sb)
{
    if (sb == NULL) {
        return;
    }

    if (sb->data != NULL) {
        if (sb->is_pooled) {
            sbuf_pool_free(&g_buf_pool, sb->data);
        } else {
            g_dg_alloc.free_fn(sb->data);
        }
        sb->data = NULL;
    }

    sb->len = 0;
    sb->capacity = 0;
    sb->is_pooled = 0;
    sbuf_pool_free(&g_hdr_pool, sb);
}

void sbuf_pool_shutdown(void)
{
    sbuf_pool_destroy(&g_buf_pool);
    sbuf_pool_destroy(&g_hdr_pool);
}

/****************************************************************************
 * capacity management (pool -> heap promotion and heap -> pool demotion)
 ****************************************************************************/
int sbuf_reserve(sbuf *sb, size_t additional)
{
    size_t needed;
    size_t new_cap;
    char *new_buf;

    if (sb == NULL) {
        return -1;
    }

    if (sb->len >= ((size_t)-1) - 1 || additional > ((size_t)-1) - 1 - sb->len) {
        return -1;
    }

    needed = sb->len + additional + 1;
    if (needed <= sb->capacity) {
        return 0;
    }

    if (sb->capacity > ((size_t)-1) >> 1) {
        new_cap = needed;
    } else {
        new_cap = sb->capacity << 1;
        if (new_cap < needed) {
            new_cap = needed;
        }
    }

    if (sb->is_pooled) {
        new_buf = (char *)g_dg_alloc.malloc_fn(new_cap);
        if (new_buf == NULL) {
            return -1;
        }
        if (sb->data != NULL) {
            memcpy(new_buf, sb->data, sb->len + 1);
            sbuf_pool_free(&g_buf_pool, sb->data);
        } else {
            new_buf[0] = '\0';
        }
        sb->data = new_buf;
        sb->capacity = new_cap;
        sb->is_pooled = 0;
    } else {
        new_buf = (char *)g_dg_alloc.realloc_fn(sb->data, new_cap);
        if (new_buf == NULL) {
            return -1;
        }
        if (sb->data == NULL && sb->len == 0) {
            new_buf[0] = '\0';
        }
        sb->data = new_buf;
        sb->capacity = new_cap;
    }

    return 0;
}

int sbuf_shrink_to_fit(sbuf *sb)
{
    size_t needed;
    char *buf;

    if (sb == NULL || sb->data == NULL || sb->len == ((size_t)-1)) {
        return -1;
    }

    if (sb->is_pooled) {
        return 0;
    }

    needed = sb->len + 1;
    if (needed <= SBUF_POOL_BUF_SIZE && g_buf_pool.initialized) {
        buf = (char *)sbuf_pool_alloc(&g_buf_pool);
        if (buf != NULL) {
            memcpy(buf, sb->data, needed);
            g_dg_alloc.free_fn(sb->data);
            sb->data = buf;
            sb->capacity = SBUF_POOL_BUF_SIZE;
            sb->is_pooled = 1;
            return 0;
        }
    }

    if (needed < sb->capacity) {
        buf = (char *)g_dg_alloc.realloc_fn(sb->data, needed);
        if (buf == NULL) {
            return -1;
        }
        sb->data = buf;
        sb->capacity = needed;
    }

    return 0;
}

/****************************************************************************
 * appending and C89-safe formatted building
 ****************************************************************************/
int sbuf_append_char(sbuf *sb, char c)
{
    if (sb == NULL) {
        return -1;
    }

    if (sb->len + 2 > sb->capacity) {
        if (sbuf_reserve(sb, 1) != 0) {
            return -1;
        }
    }

    sb->data[sb->len++] = c;
    sb->data[sb->len] = '\0';

    return 0;
}

int sbuf_append_mem(sbuf *sb, const void *data, size_t len)
{
    const char *src;
    size_t alias_offset;
    int is_aliased;

    if (sb == NULL || (data == NULL && len > 0)) {
        return -1;
    }

    if (len == 0) {
        return 0;
    }

    src = (const char *)data;
    is_aliased = 0;
    alias_offset = 0;

    if (sb->data != NULL && src >= sb->data && src <= sb->data + sb->len) {
        is_aliased = 1;
        alias_offset = (size_t)(src - sb->data);
    }

    if (sbuf_reserve(sb, len) != 0) {
        return -1;
    }

    if (is_aliased) {
        src = sb->data + alias_offset;
    }

    memmove(sb->data + sb->len, src, len);
    sb->len += len;
    sb->data[sb->len] = '\0';

    return 0;
}

int sbuf_append_cstr(sbuf *sb, const char *str)
{
    if (sb == NULL) {
        return -1;
    }
    if (str == NULL) {
        return 0;
    }
    return sbuf_append_mem(sb, str, strlen(str));
}

int sbuf_append_sbuf(sbuf *sb, const sbuf *other)
{
    size_t other_len;

    if (sb == NULL || other == NULL) {
        return -1;
    }

    other_len = other->len;
    if (other_len == 0) {
        return 0;
    }

    if (other->data == NULL) {
        return -1;
    }

    if (sbuf_reserve(sb, other_len) != 0) {
        return -1;
    }

    memmove(sb->data + sb->len, other->data, other_len);
    sb->len += other_len;
    sb->data[sb->len] = '\0';

    return 0;
}

static int sbuf_append_base(sbuf *sb, unsigned long val, unsigned int base, int upper)
{
    char tmp[68];
    const char *digits;
    size_t pos;

    digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    pos = sizeof(tmp);

    if (val == 0) {
        tmp[--pos] = '0';
    } else {
        while (val > 0) {
            tmp[--pos] = digits[val % base];
            val /= base;
        }
    }

    return sbuf_append_mem(sb, tmp + pos, sizeof(tmp) - pos);
}

static int sbuf_append_ptr(sbuf *sb, const void *ptr)
{
    size_t val;
    char tmp[2 + sizeof(void *) * 2];
    const char *digits;
    size_t pos;

    digits = "0123456789abcdef";
    val = (size_t)ptr;
    pos = sizeof(tmp);

    if (val == 0) {
        tmp[--pos] = '0';
    } else {
        while (val > 0) {
            tmp[--pos] = digits[val & 0x0fU];
            val >>= 4;
        }
    }

    tmp[--pos] = 'x';
    tmp[--pos] = '0';

    return sbuf_append_mem(sb, tmp + pos, sizeof(tmp) - pos);
}

int sbuf_append_uint(sbuf *sb, unsigned long val)
{
    if (sb == NULL) {
        return -1;
    }
    return sbuf_append_base(sb, val, 10, 0);
}

int sbuf_append_int(sbuf *sb, long val)
{
    unsigned long mag;

    if (sb == NULL) {
        return -1;
    }

    if (val < 0) {
        if (sbuf_append_char(sb, '-') != 0) {
            return -1;
        }
        mag = (unsigned long)(-(val + 1)) + 1UL;
    } else {
        mag = (unsigned long)val;
    }

    return sbuf_append_base(sb, mag, 10, 0);
}

int sbuf_append_fmt(sbuf *sb, const char *fmt, ...)
{
    va_list ap;
    const char *p;
    const char *seg;
    const char *s_arg;
    int is_long;
    int rc;

    if (sb == NULL || fmt == NULL) {
        return -1;
    }

    rc = 0;
    va_start(ap, fmt);

    p = fmt;
    seg = fmt;

    while (*p != '\0') {
        if (*p != '%') {
            p++;
            continue;
        }

        if (p > seg) {
            if (sbuf_append_mem(sb, seg, (size_t)(p - seg)) != 0) {
                rc = -1;
                break;
            }
        }

        p++;
        is_long = 0;
        if (*p == 'l') {
            is_long = 1;
            p++;
        }

        switch (*p) {
            case '\0':
                rc = -1;
                break;
            case '%':
                rc = sbuf_append_char(sb, '%');
                break;
            case 'c':
                rc = sbuf_append_char(sb, (char)va_arg(ap, int));
                break;
            case 's':
                s_arg = va_arg(ap, const char *);
                rc = sbuf_append_cstr(sb, (s_arg != NULL) ? s_arg : "(null)");
                break;
            case 'd':
            case 'i':
                if (is_long) {
                    rc = sbuf_append_int(sb, va_arg(ap, long));
                } else {
                    rc = sbuf_append_int(sb, (long)va_arg(ap, int));
                }
                break;
            case 'u':
                if (is_long) {
                    rc = sbuf_append_uint(sb, va_arg(ap, unsigned long));
                } else {
                    rc = sbuf_append_uint(sb, (unsigned long)va_arg(ap, unsigned int));
                }
                break;
            case 'x':
                if (is_long) {
                    rc = sbuf_append_base(sb, va_arg(ap, unsigned long), 16, 0);
                } else {
                    rc = sbuf_append_base(sb, (unsigned long)va_arg(ap, unsigned int), 16, 0);
                }
                break;
            case 'X':
                if (is_long) {
                    rc = sbuf_append_base(sb, va_arg(ap, unsigned long), 16, 1);
                } else {
                    rc = sbuf_append_base(sb, (unsigned long)va_arg(ap, unsigned int), 16, 1);
                }
                break;
            case 'p':
                rc = sbuf_append_ptr(sb, va_arg(ap, void *));
                break;
            default:
                rc = -1;
                break;
        }

        if (rc != 0) {
            break;
        }

        p++;
        seg = p;
    }

    if (rc == 0 && p > seg) {
        if (sbuf_append_mem(sb, seg, (size_t)(p - seg)) != 0) {
            rc = -1;
        }
    }

    va_end(ap);
    return rc;
}

/****************************************************************************
 * in-place mutation and slicing
 ****************************************************************************/
int sbuf_insert(sbuf *sb, size_t pos, const char *str)
{
    size_t slen;
    size_t tail_len;
    size_t alias_offset;
    int is_aliased;

    if (sb == NULL || str == NULL || pos > sb->len) {
        return -1;
    }

    slen = strlen(str);
    if (slen == 0) {
        return 0;
    }

    is_aliased = 0;
    alias_offset = 0;
    if (sb->data != NULL && str >= sb->data && str <= sb->data + sb->len) {
        is_aliased = 1;
        alias_offset = (size_t)(str - sb->data);
    }

    if (sbuf_reserve(sb, slen) != 0) {
        return -1;
    }

    tail_len = sb->len - pos;
    memmove(sb->data + pos + slen, sb->data + pos, tail_len + 1);

    if (!is_aliased) {
        memcpy(sb->data + pos, str, slen);
    } else if (alias_offset >= pos) {
        memmove(sb->data + pos, sb->data + alias_offset + slen, slen);
    } else if (alias_offset + slen <= pos) {
        memmove(sb->data + pos, sb->data + alias_offset, slen);
    } else {
        size_t left_part;
        left_part = pos - alias_offset;
        memmove(sb->data + pos, sb->data + alias_offset, left_part);
        memmove(sb->data + pos + left_part, sb->data + pos + slen, slen - left_part);
    }

    sb->len += slen;

    return 0;
}

int sbuf_erase(sbuf *sb, size_t pos, size_t count)
{
    size_t tail_len;

    if (sb == NULL || sb->data == NULL || pos > sb->len) {
        return -1;
    }

    if (count == 0 || pos == sb->len) {
        return 0;
    }

    if (count >= sb->len - pos) {
        sb->len = pos;
        sb->data[pos] = '\0';
        return 0;
    }

    tail_len = sb->len - (pos + count);
    memmove(sb->data + pos, sb->data + pos + count, tail_len + 1);
    sb->len -= count;

    return 0;
}

void sbuf_truncate(sbuf *sb, size_t new_len)
{
    if (sb == NULL || sb->data == NULL || new_len >= sb->len) {
        return;
    }

    sb->len = new_len;
    sb->data[new_len] = '\0';
}

void sbuf_trim(sbuf *sb)
{
    size_t start;
    size_t end;
    size_t new_len;

    if (sb == NULL || sb->data == NULL || sb->len == 0) {
        return;
    }

    start = 0;
    while (start < sb->len && isspace((unsigned char)sb->data[start])) {
        start++;
    }

    if (start == sb->len) {
        sb->len = 0;
        sb->data[0] = '\0';
        return;
    }

    end = sb->len;
    while (end > start && isspace((unsigned char)sb->data[end - 1])) {
        end--;
    }

    new_len = end - start;
    if (start > 0) {
        memmove(sb->data, sb->data + start, new_len);
    }
    sb->len = new_len;
    sb->data[new_len] = '\0';
}

void sbuf_left_trim(sbuf *sb)
{
    size_t start;
    size_t new_len;

    if (sb == NULL || sb->data == NULL || sb->len == 0) {
        return;
    }

    start = 0;
    while (start < sb->len && isspace((unsigned char)sb->data[start])) {
        start++;
    }

    if (start == 0) {
        return;
    }

    new_len = sb->len - start;
    if (new_len > 0) {
        memmove(sb->data, sb->data + start, new_len);
    }
    sb->len = new_len;
    sb->data[new_len] = '\0';
}

void sbuf_right_trim(sbuf *sb)
{
    size_t end;

    if (sb == NULL || sb->data == NULL || sb->len == 0) {
        return;
    }

    end = sb->len;
    while (end > 0 && isspace((unsigned char)sb->data[end - 1])) {
        end--;
    }

    sb->len = end;
    sb->data[end] = '\0';
}

void sbuf_left(sbuf *sb, size_t count)
{
    if (sb == NULL || sb->data == NULL || count >= sb->len) {
        return;
    }

    sb->len = count;
    sb->data[count] = '\0';
}

void sbuf_right(sbuf *sb, size_t count)
{
    size_t start;

    if (sb == NULL || sb->data == NULL || count >= sb->len) {
        return;
    }

    start = sb->len - count;
    if (count > 0) {
        memmove(sb->data, sb->data + start, count);
    }
    sb->len = count;
    sb->data[count] = '\0';
}

void sbuf_mid(sbuf *sb, size_t start, size_t count)
{
    size_t avail;
    size_t take;

    if (sb == NULL || sb->data == NULL) {
        return;
    }

    if (start >= sb->len || count == 0) {
        sb->len = 0;
        sb->data[0] = '\0';
        return;
    }

    avail = sb->len - start;
    take = (count < avail) ? count : avail;
    if (start > 0) {
        memmove(sb->data, sb->data + start, take);
    }
    sb->len = take;
    sb->data[take] = '\0';
}

int sbuf_left_justify(sbuf *sb, const size_t spaces)
{
    size_t pad;

    if (sb == NULL || sb->data == NULL) {
        return -1;
    }
    if (sb->len >= spaces) {
        return 0;
    }

    pad = spaces - sb->len;
    if (sbuf_reserve(sb, pad) != 0) {
        return -1;
    }

    memset(sb->data + sb->len, ' ', pad);
    sb->len = spaces;
    sb->data[spaces] = '\0';
    return 0;
}

int sbuf_center(sbuf *sb, const size_t spaces)
{
    size_t pad;
    size_t left_pad;
    size_t right_pad;
    size_t orig_len;

    if (sb == NULL || sb->data == NULL) {
        return -1;
    }
    if (sb->len >= spaces) {
        return 0;
    }

    orig_len = sb->len;
    pad = spaces - orig_len;
    if (sbuf_reserve(sb, pad) != 0) {
        return -1;
    }

    left_pad = pad / 2;
    right_pad = pad - left_pad;

    if (left_pad > 0 && orig_len > 0) {
        memmove(sb->data + left_pad, sb->data, orig_len);
    }
    if (left_pad > 0) {
        memset(sb->data, ' ', left_pad);
    }
    if (right_pad > 0) {
        memset(sb->data + left_pad + orig_len, ' ', right_pad);
    }
    sb->len = spaces;
    sb->data[spaces] = '\0';
    return 0;
}

int sbuf_right_justify(sbuf *sb, const size_t spaces)
{
    size_t pad;
    size_t orig_len;

    if (sb == NULL || sb->data == NULL) {
        return -1;
    }
    if (sb->len >= spaces) {
        return 0;
    }

    orig_len = sb->len;
    pad = spaces - orig_len;
    if (sbuf_reserve(sb, pad) != 0) {
        return -1;
    }

    if (orig_len > 0) {
        memmove(sb->data + pad, sb->data, orig_len);
    }
    memset(sb->data, ' ', pad);
    sb->len = spaces;
    sb->data[spaces] = '\0';
    return 0;
}

void sbuf_to_lower(sbuf *sb)
{
    size_t i;

    if (sb == NULL || sb->data == NULL) {
        return;
    }

    for (i = 0; i < sb->len; i++) {
        sb->data[i] = (char)tolower((unsigned char)sb->data[i]);
    }
}

void sbuf_to_upper(sbuf *sb)
{
    size_t i;

    if (sb == NULL || sb->data == NULL) {
        return;
    }

    for (i = 0; i < sb->len; i++) {
        sb->data[i] = (char)toupper((unsigned char)sb->data[i]);
    }
}

int sbuf_replace(sbuf *sb, const char *old_sub, const char *new_sub)
{
    size_t old_len;
    size_t new_len;
    size_t count;
    size_t final_len;
    const char *scan;
    const char *hit;
    char *dst;
    char *out;
    unsigned char out_pooled;
    size_t out_cap;
    size_t seg_len;

    if (sb == NULL || sb->data == NULL || old_sub == NULL || new_sub == NULL) {
        return -1;
    }

    old_len = strlen(old_sub);
    if (old_len == 0) {
        return -1;
    }

    new_len = strlen(new_sub);
    count = 0;
    scan = sb->data;

    while ((hit = strstr(scan, old_sub)) != NULL) {
        count++;
        scan = hit + old_len;
    }

    if (count == 0) {
        return 0;
    }

    if (new_len >= old_len) {
        if (sb->len >= ((size_t)-1) - 1 ||
            (new_len - old_len) > (((size_t)-1) - 1 - sb->len) / count) {
            return -1;
        }
        final_len = sb->len + count * (new_len - old_len);
    } else {
        final_len = sb->len - count * (old_len - new_len);
    }

    if (final_len + 1 <= SBUF_POOL_BUF_SIZE) {
        if (sbuf_pool_ensure(&g_buf_pool, SBUF_POOL_BUF_SIZE, SBUF_POOL_SLAB_BLOCKS) != 0) {
            return -1;
        }
        out = (char *)sbuf_pool_alloc(&g_buf_pool);
        if (out == NULL) {
            return -1;
        }
        out_pooled = 1;
        out_cap = SBUF_POOL_BUF_SIZE;
    } else {
        out_cap = final_len + 1;
        out = (char *)g_dg_alloc.malloc_fn(out_cap);
        if (out == NULL) {
            return -1;
        }
        out_pooled = 0;
    }

    dst = out;
    scan = sb->data;
    while ((hit = strstr(scan, old_sub)) != NULL) {
        seg_len = (size_t)(hit - scan);
        if (seg_len > 0) {
            memcpy(dst, scan, seg_len);
            dst += seg_len;
        }
        if (new_len > 0) {
            memcpy(dst, new_sub, new_len);
            dst += new_len;
        }
        scan = hit + old_len;
    }

    seg_len = (size_t)((sb->data + sb->len) - scan);
    if (seg_len > 0) {
        memcpy(dst, scan, seg_len);
        dst += seg_len;
    }
    *dst = '\0';

    if (sb->is_pooled) {
        sbuf_pool_free(&g_buf_pool, sb->data);
    } else {
        g_dg_alloc.free_fn(sb->data);
    }

    sb->data = out;
    sb->len = final_len;
    sb->capacity = out_cap;
    sb->is_pooled = out_pooled;

    return (count > (size_t)INT_MAX) ? INT_MAX : (int)count;
}

/****************************************************************************
 * inspection, comparison, and prefix/suffix checks
 ****************************************************************************/
const char *sbuf_cstr(const sbuf *sb)
{
    if (sb == NULL || sb->data == NULL) {
        return "";
    }
    return sb->data;
}

char *sbuf_data(sbuf *sb)
{
    return (sb != NULL) ? sb->data : NULL;
}

size_t sbuf_len(const sbuf *sb)
{
    return (sb != NULL) ? sb->len : 0;
}

size_t sbuf_capacity(const sbuf *sb)
{
    return (sb != NULL) ? sb->capacity : 0;
}

int sbuf_is_empty(const sbuf *sb)
{
    return (sb == NULL || sb->len == 0) ? 1 : 0;
}

int sbuf_is_pooled(const sbuf *sb)
{
    return (sb != NULL && sb->is_pooled) ? 1 : 0;
}

int sbuf_cmp(const sbuf *a, const sbuf *b)
{
    if (a == b) {
        return 0;
    }
    return strcmp(sbuf_cstr(a), sbuf_cstr(b));
}

int sbuf_cmp_cstr(const sbuf *sb, const char *str)
{
    return strcmp(sbuf_cstr(sb), (str != NULL) ? str : "");
}

int sbuf_starts_with(const sbuf *sb, const char *prefix)
{
    size_t plen;

    if (sb == NULL || sb->data == NULL || prefix == NULL) {
        return 0;
    }

    plen = strlen(prefix);
    if (plen > sb->len) {
        return 0;
    }

    return (memcmp(sb->data, prefix, plen) == 0) ? 1 : 0;
}

int sbuf_ends_with(const sbuf *sb, const char *suffix)
{
    size_t slen;

    if (sb == NULL || sb->data == NULL || suffix == NULL) {
        return 0;
    }

    slen = strlen(suffix);
    if (slen > sb->len) {
        return 0;
    }

    return (memcmp(sb->data + (sb->len - slen), suffix, slen) == 0) ? 1 : 0;
}

/****************************************************************************
 * standard C string search equivalents (pointer and index variants)
 ****************************************************************************/
char *sbuf_strstr(const sbuf *sb, const char *needle)
{
    if (sb == NULL || sb->data == NULL || needle == NULL) {
        return NULL;
    }
    if (*needle == '\0') {
        return sb->data;
    }
    return strstr(sb->data, needle);
}

char *sbuf_strchr(const sbuf *sb, int ch)
{
    unsigned char target;
    size_t i;

    if (sb == NULL || sb->data == NULL) {
        return NULL;
    }

    target = (unsigned char)ch;
    if (target == '\0') {
        return sb->data + sb->len;
    }

    for (i = 0; i < sb->len; i++) {
        if ((unsigned char)sb->data[i] == target) {
            return sb->data + i;
        }
    }

    return NULL;
}

char *sbuf_strrchr(const sbuf *sb, int ch)
{
    unsigned char target;
    size_t i;

    if (sb == NULL || sb->data == NULL) {
        return NULL;
    }

    target = (unsigned char)ch;
    if (target == '\0') {
        return sb->data + sb->len;
    }

    i = sb->len;
    while (i > 0) {
        i--;
        if ((unsigned char)sb->data[i] == target) {
            return sb->data + i;
        }
    }

    return NULL;
}

char *sbuf_strpbrk(const sbuf *sb, const char *accept)
{
    size_t i;

    if (sb == NULL || sb->data == NULL || accept == NULL) {
        return NULL;
    }

    for (i = 0; i < sb->len; i++) {
        if (sb->data[i] != '\0' && strchr(accept, (unsigned char)sb->data[i]) != NULL) {
            return sb->data + i;
        }
    }

    return NULL;
}

size_t sbuf_strspn(const sbuf *sb, const char *accept)
{
    size_t i;

    if (sb == NULL || sb->data == NULL || accept == NULL) {
        return 0;
    }

    for (i = 0; i < sb->len; i++) {
        if (sb->data[i] == '\0' || strchr(accept, (unsigned char)sb->data[i]) == NULL) {
            break;
        }
    }

    return i;
}

size_t sbuf_strcspn(const sbuf *sb, const char *reject)
{
    size_t i;

    if (sb == NULL || sb->data == NULL || reject == NULL) {
        return 0;
    }

    for (i = 0; i < sb->len; i++) {
        if (sb->data[i] == '\0' || strchr(reject, (unsigned char)sb->data[i]) != NULL) {
            break;
        }
    }

    return i;
}

ssize_t sbuf_find(const sbuf *sb, const char *needle, size_t start_pos)
{
    const char *hit;

    if (sb == NULL || sb->data == NULL || needle == NULL || start_pos > sb->len) {
        return -1;
    }

    if (*needle == '\0') {
        return (ssize_t)start_pos;
    }

    hit = strstr(sb->data + start_pos, needle);
    if (hit == NULL) {
        return -1;
    }

    return (ssize_t)(hit - sb->data);
}

ssize_t sbuf_rfind(const sbuf *sb, const char *needle)
{
    size_t nlen;
    size_t i;

    if (sb == NULL || sb->data == NULL || needle == NULL) {
        return -1;
    }

    nlen = strlen(needle);
    if (nlen == 0) {
        return (ssize_t)sb->len;
    }
    if (nlen > sb->len) {
        return -1;
    }

    i = sb->len - nlen + 1;
    while (i > 0) {
        i--;
        if (memcmp(sb->data + i, needle, nlen) == 0) {
            return (ssize_t)i;
        }
    }

    return -1;
}

ssize_t sbuf_find_char(const sbuf *sb, char ch, size_t start_pos)
{
    size_t i;

    if (sb == NULL || sb->data == NULL || start_pos > sb->len) {
        return -1;
    }

    for (i = start_pos; i < sb->len; i++) {
        if (sb->data[i] == ch) {
            return (ssize_t)i;
        }
    }

    return -1;
}

ssize_t sbuf_rfind_char(const sbuf *sb, char ch)
{
    char *hit;

    hit = sbuf_strrchr(sb, (unsigned char)ch);
    if (hit == NULL) {
        return -1;
    }

    return (ssize_t)(hit - sb->data);
}

/****************************************************************************
 * tokenization and config/CSV parsing helpers
 ****************************************************************************/

/*
 * reentrant strtok equivalent: mutates sb->data in-place by writing '\0'
 * at delimiter boundaries and advances *cursor (caller sets *cursor = 0).
 * collapses consecutive delimiters. returns pointer to next token or NULL.
 */
char *sbuf_strtok(sbuf *sb, const char *delims, size_t *cursor)
{
    size_t pos;
    size_t start;

    if (sb == NULL || sb->data == NULL || delims == NULL || cursor == NULL) {
        return NULL;
    }

    pos = *cursor;
    while (pos < sb->len && strchr(delims, (unsigned char)sb->data[pos]) != NULL) {
        pos++;
    }

    if (pos >= sb->len) {
        *cursor = pos;
        return NULL;
    }

    start = pos;
    while (pos < sb->len && strchr(delims, (unsigned char)sb->data[pos]) == NULL) {
        pos++;
    }

    if (pos < sb->len) {
        sb->data[pos] = '\0';
        pos++;
    }

    *cursor = pos;
    return sb->data + start;
}

/*
 * non-destructive multi-delimiter tokenizer: copies next token into out_tok
 * (reusing out_tok's pooled buffer) without modifying sb.
 * returns 1 if a token was read, 0 at end of string, or -1 on error.
 */
int sbuf_next_token(const sbuf *sb, const char *delims, size_t *cursor, sbuf *out_tok)
{
    size_t pos;
    size_t start;

    if (sb == NULL || sb->data == NULL || delims == NULL || cursor == NULL ||
        out_tok == NULL || sb == out_tok) {
        return -1;
    }

    sbuf_clear(out_tok);
    pos = *cursor;

    while (pos < sb->len && strchr(delims, (unsigned char)sb->data[pos]) != NULL) {
        pos++;
    }

    if (pos >= sb->len) {
        *cursor = pos;
        return 0;
    }

    start = pos;
    while (pos < sb->len && strchr(delims, (unsigned char)sb->data[pos]) == NULL) {
        pos++;
    }

    if (sbuf_append_mem(out_tok, sb->data + start, pos - start) != 0) {
        return -1;
    }

    if (pos < sb->len) {
        pos++;
    }
    *cursor = pos;

    return 1;
}

/*
 * non-destructive single-delimiter field splitter (CSV mode):
 * unlike strtok, preserves empty fields between consecutive delimiters
 * (e.g., "a,,c" yields "a", "", "c").
 * returns 1 if a field was read, 0 at end of string, or -1 on error.
 */
int sbuf_next_field(const sbuf *sb, char delim, size_t *cursor, sbuf *out_field)
{
    size_t start;
    size_t end;

    if (sb == NULL || sb->data == NULL || cursor == NULL ||
        out_field == NULL || sb == out_field) {
        return -1;
    }

    sbuf_clear(out_field);
    if (sb->len == 0 || *cursor > sb->len) {
        return 0;
    }

    start = *cursor;
    end = start;
    while (end < sb->len && sb->data[end] != delim) {
        end++;
    }

    if (end > start) {
        if (sbuf_append_mem(out_field, sb->data + start, end - start) != 0) {
            return -1;
        }
    }

    if (end < sb->len) {
        *cursor = end + 1;
    } else {
        *cursor = sb->len + 1;
    }

    return 1;
}

/*
 * split a config line on the first occurrence of `sep` (e.g. '=') into
 * trimmed out_key and out_val buffers. returns 0 on success, -1 if not found.
 */
int sbuf_split_kv(const sbuf *sb, char sep, sbuf *out_key, sbuf *out_val)
{
    ssize_t idx;
    size_t sep_pos;

    if (sb == NULL || sb->data == NULL || out_key == NULL || out_val == NULL ||
        sb == out_key || sb == out_val || out_key == out_val) {
        return -1;
    }

    idx = sbuf_find_char(sb, sep, 0);
    if (idx < 0) {
        return -1;
    }

    sep_pos = (size_t)idx;
    sbuf_clear(out_key);
    sbuf_clear(out_val);

    if (sep_pos > 0) {
        if (sbuf_append_mem(out_key, sb->data, sep_pos) != 0) {
            return -1;
        }
    }
    if (sep_pos + 1 < sb->len) {
        if (sbuf_append_mem(out_val, sb->data + sep_pos + 1, sb->len - (sep_pos + 1)) != 0) {
            return -1;
        }
    }

    sbuf_trim(out_key);
    sbuf_trim(out_val);

    return 0;
}