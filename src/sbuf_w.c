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
 * dynamic wide-character (wchar_t) string buffer with embedded slab pool
 ******************************************************************************/

#include "libdglib.h"
#include "sbuf_w.h"

/****************************************************************************
 * embedded fixed-block memory pool engine (self-contained, static linkage)
 ****************************************************************************/
#define SBUFW_POOL_SLAB_BLOCKS 128
#define SBUFW_POOL_ALIGN_SIZE  sizeof(void *)
#define SBUFW_POOL_ALIGN(n)    (((n) + (SBUFW_POOL_ALIGN_SIZE - 1)) & ~(SBUFW_POOL_ALIGN_SIZE - 1))
#define SBUFW_MAX_UNITS        (((size_t)-1) / sizeof(wchar_t))

typedef struct sbufw_pool_slot {
    struct sbufw_pool_slot *next;
} sbufw_pool_slot;

typedef struct sbufw_pool_chunk {
    struct sbufw_pool_chunk *next;
    size_t capacity;
    size_t used;
} sbufw_pool_chunk;

typedef struct sbufw_pool {
    sbufw_pool_chunk *chunks;
    sbufw_pool_chunk *tail_chunk;
    sbufw_pool_chunk *alloc_chunk;
    sbufw_pool_slot *free_list;
    size_t stride;
    size_t blocks_per_chunk;
    int initialized;
} sbufw_pool;

#define SBUFW_CHUNK_DATA(c) ((unsigned char *)((sbufw_pool_chunk *)(c) + 1))

static sbufw_pool g_whdr_pool;
static sbufw_pool g_wbuf_pool;

static sbufw_pool_chunk *sbufw_pool_new_chunk(size_t stride, size_t blocks)
{
    sbufw_pool_chunk *chunk;

    if (stride == 0 || blocks == 0) {
        return NULL;
    }

    if (blocks > ((size_t)-1 - sizeof(sbufw_pool_chunk)) / stride) {
        return NULL;
    }

    chunk = (sbufw_pool_chunk *)g_dg_alloc.malloc_fn(sizeof(sbufw_pool_chunk) + (blocks * stride));
    if (chunk != NULL) {
        chunk->next = NULL;
        chunk->capacity = blocks;
        chunk->used = 0;
    }

    return chunk;
}

static int sbufw_pool_ensure(sbufw_pool *p, size_t block_size, size_t blocks)
{
    size_t stride;
    sbufw_pool_chunk *first;

    if (p->initialized) {
        return 0;
    }

    stride = SBUFW_POOL_ALIGN(block_size);
    if (stride < sizeof(sbufw_pool_slot)) {
        stride = sizeof(sbufw_pool_slot);
    }

    first = sbufw_pool_new_chunk(stride, blocks);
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

static void *sbufw_pool_alloc(sbufw_pool *p)
{
    sbufw_pool_slot *slot;
    sbufw_pool_chunk *chunk;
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
        chunk = sbufw_pool_new_chunk(p->stride, p->blocks_per_chunk);
        if (chunk == NULL) {
            return NULL;
        }
        p->tail_chunk->next = chunk;
        p->tail_chunk = chunk;
    }

    p->alloc_chunk = chunk;
    ptr = SBUFW_CHUNK_DATA(chunk) + (chunk->used * p->stride);
    chunk->used++;

    return ptr;
}

static void sbufw_pool_free(sbufw_pool *p, void *ptr)
{
    sbufw_pool_slot *slot;

    if (ptr == NULL || !p->initialized) {
        return;
    }

    slot = (sbufw_pool_slot *)ptr;
    slot->next = p->free_list;
    p->free_list = slot;
}

static void sbufw_pool_destroy(sbufw_pool *p)
{
    sbufw_pool_chunk *curr;
    sbufw_pool_chunk *next;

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
 * pure ANSI C89 wide helper primitives (NT UTF-16 & POSIX UTF-32 portable)
 ****************************************************************************/
static size_t sbufw_slen(const wchar_t *s)
{
    const wchar_t *p = s;
    if (s == NULL) {
        return 0;
    }
    while (*p != (wchar_t)0) {
        p++;
    }
    return (size_t)(p - s);
}

static int sbufw_scmp(const wchar_t *a, const wchar_t *b)
{
    while (*a != (wchar_t)0 && *a == *b) {
        a++;
        b++;
    }
    if (*a == *b) {
        return 0;
    }
    return ((unsigned long)*a < (unsigned long)*b) ? -1 : 1;
}

static const wchar_t *sbufw_schr(const wchar_t *s, wchar_t ch)
{
    while (*s != (wchar_t)0) {
        if (*s == ch) {
            return s;
        }
        s++;
    }
    return (ch == (wchar_t)0) ? s : NULL;
}

static const wchar_t *sbufw_sstr_n(const wchar_t *hay, size_t hlen,
                                   const wchar_t *ndl, size_t nlen)
{
    size_t i;
    size_t max_pos;
    wchar_t first;

    if (nlen == 0) {
        return hay;
    }
    if (nlen > hlen) {
        return NULL;
    }

    first = ndl[0];
    max_pos = hlen - nlen;
    for (i = 0; i <= max_pos; i++) {
        if (hay[i] == first &&
            (nlen == 1 || memcmp(hay + i + 1, ndl + 1, (nlen - 1) * sizeof(wchar_t)) == 0)) {
            return hay + i;
        }
    }
    return NULL;
}

static int sbufw_is_space(wchar_t ch)
{
    unsigned long cp = (unsigned long)ch;
    if (cp <= 0x20UL) {
        return (cp == ' ' || cp == '\t' || cp == '\n' ||
                cp == '\r' || cp == '\v' || cp == '\f') ? 1 : 0;
    }
    return (cp == 0x00A0UL || cp == 0x1680UL ||
            (cp >= 0x2000UL && cp <= 0x200AUL) ||
            cp == 0x2028UL || cp == 0x2029UL ||
            cp == 0x202FUL || cp == 0x205FUL || cp == 0x3000UL) ? 1 : 0;
}

static wchar_t sbufw_to_lower_char(wchar_t ch)
{
    unsigned long cp = (unsigned long)ch;
    if (cp >= 'A' && cp <= 'Z') {
        return (wchar_t)(cp + 32UL);
    }
    if (cp >= 0x00C0UL && cp <= 0x00DEUL && cp != 0x00D7UL) {
        return (wchar_t)(cp + 32UL);
    }
    if (cp >= 0x0391UL && cp <= 0x03ABUL && cp != 0x03A2UL) {
        return (wchar_t)(cp + 32UL);
    }
    if (cp >= 0x0410UL && cp <= 0x042FUL) {
        return (wchar_t)(cp + 32UL);
    }
    return ch;
}

static wchar_t sbufw_to_upper_char(wchar_t ch)
{
    unsigned long cp = (unsigned long)ch;
    if (cp >= 'a' && cp <= 'z') {
        return (wchar_t)(cp - 32UL);
    }
    if (cp >= 0x00E0UL && cp <= 0x00FEUL && cp != 0x00F7UL) {
        return (wchar_t)(cp - 32UL);
    }
    if (cp >= 0x03B1UL && cp <= 0x03CBUL && cp != 0x03C2UL) {
        return (wchar_t)(cp - 32UL);
    }
    if (cp >= 0x0430UL && cp <= 0x044FUL) {
        return (wchar_t)(cp - 32UL);
    }
    return ch;
}

static void sbufw_fill_spaces(wchar_t *dst, size_t count)
{
    size_t i;
    for (i = 0; i < count; i++) {
        dst[i] = (wchar_t)' ';
    }
}

/****************************************************************************
 * creation, UTF-8 bridge, clearance, destruction, and pool cleanup
 ****************************************************************************/
sbuf_w EXPORT *sbuf_init_w(size_t initial_capacity)
{
    sbuf_w *sb;
    size_t req;

    if (initial_capacity >= SBUFW_MAX_UNITS) {
        return NULL;
    }

    if (sbufw_pool_ensure(&g_whdr_pool, sizeof(sbuf_w), SBUFW_POOL_SLAB_BLOCKS) != 0) {
        return NULL;
    }
    if (sbufw_pool_ensure(&g_wbuf_pool, SBUF_W_POOL_BUF_SIZE * sizeof(wchar_t), SBUFW_POOL_SLAB_BLOCKS) != 0) {
        return NULL;
    }

    sb = (sbuf_w *)sbufw_pool_alloc(&g_whdr_pool);
    if (sb == NULL) {
        return NULL;
    }

    req = initial_capacity + 1;
    if (req <= SBUF_W_POOL_BUF_SIZE) {
        sb->data = (wchar_t *)sbufw_pool_alloc(&g_wbuf_pool);
        if (sb->data == NULL) {
            sbufw_pool_free(&g_whdr_pool, sb);
            return NULL;
        }
        sb->capacity = SBUF_W_POOL_BUF_SIZE;
        sb->is_pooled = 1;
    } else {
        sb->data = (wchar_t *)g_dg_alloc.malloc_fn(req * sizeof(wchar_t));
        if (sb->data == NULL) {
            sbufw_pool_free(&g_whdr_pool, sb);
            return NULL;
        }
        sb->capacity = req;
        sb->is_pooled = 0;
    }

    sb->len = 0;
    sb->data[0] = (wchar_t)0;
    return sb;
}

sbuf_w EXPORT *sbuf_from_mem_w(const wchar_t *data, size_t len)
{
    sbuf_w *sb;

    if (data == NULL && len > 0) {
        return NULL;
    }

    sb = sbuf_init_w(len);
    if (sb == NULL) {
        return NULL;
    }

    if (len > 0) {
        memcpy(sb->data, data, len * sizeof(wchar_t));
        sb->len = len;
        sb->data[len] = (wchar_t)0;
    }

    return sb;
}

sbuf_w EXPORT *sbuf_from_cstr_w(const wchar_t *str)
{
    if (str == NULL) {
        return sbuf_init_w(0);
    }
    return sbuf_from_mem_w(str, sbufw_slen(str));
}

sbuf_w EXPORT *sbuf_from_utf8_w(const char *utf8)
{
    sbuf_w *sb;
    const unsigned char *p;

    if (utf8 == NULL) {
        return sbuf_init_w(0);
    }

    sb = sbuf_init_w(strlen(utf8));
    if (sb == NULL) {
        return NULL;
    }

    p = (const unsigned char *)utf8;
    while (*p != 0) {
        unsigned long cp;
        unsigned char c0 = *p;

        if (c0 < 0x80U) {
            cp = (unsigned long)c0;
            p += 1;
        } else if ((c0 & 0xE0U) == 0xC0U && (p[1] & 0xC0U) == 0x80U) {
            cp = ((unsigned long)(c0 & 0x1FU) << 6) | (unsigned long)(p[1] & 0x3FU);
            p += 2;
            if (cp < 0x80UL) {
                cp = 0xFFFDUL;
            }
        } else if ((c0 & 0xF0U) == 0xE0U &&
                   (p[1] & 0xC0U) == 0x80U &&
                   (p[2] & 0xC0U) == 0x80U) {
            cp = ((unsigned long)(c0 & 0x0FU) << 12) |
                 ((unsigned long)(p[1] & 0x3FU) << 6) |
                 (unsigned long)(p[2] & 0x3FU);
            p += 3;
            if (cp < 0x800UL || (cp >= 0xD800UL && cp <= 0xDFFFUL)) {
                cp = 0xFFFDUL;
            }
        } else if ((c0 & 0xF8U) == 0xF0U &&
                   (p[1] & 0xC0U) == 0x80U &&
                   (p[2] & 0xC0U) == 0x80U &&
                   (p[3] & 0xC0U) == 0x80U) {
            cp = ((unsigned long)(c0 & 0x07U) << 18) |
                 ((unsigned long)(p[1] & 0x3FU) << 12) |
                 ((unsigned long)(p[2] & 0x3FU) << 6) |
                 (unsigned long)(p[3] & 0x3FU);
            p += 4;
            if (cp < 0x10000UL || cp > 0x10FFFFUL) {
                cp = 0xFFFDUL;
            }
        } else {
            cp = 0xFFFDUL;
            p += 1;
        }

        if (sizeof(wchar_t) == 2 && cp >= 0x10000UL) {
            unsigned long v = cp - 0x10000UL;
            wchar_t hi = (wchar_t)(0xD800UL + (v >> 10));
            wchar_t lo = (wchar_t)(0xDC00UL + (v & 0x3FFUL));
            if (sbuf_append_char_w(sb, hi) != 0 || sbuf_append_char_w(sb, lo) != 0) {
                sbuf_kill_w(sb);
                return NULL;
            }
        } else {
            if (sbuf_append_char_w(sb, (wchar_t)cp) != 0) {
                sbuf_kill_w(sb);
                return NULL;
            }
        }
    }

    return sb;
}

sbuf EXPORT *sbuf_to_utf8_w(const sbuf_w *sb)
{
    sbuf *out;
    size_t i;

    if (sb == NULL) {
        return NULL;
    }

    out = sbuf_init(sb->len);
    if (out == NULL) {
        return NULL;
    }

    i = 0;
    while (i < sb->len) {
        unsigned long cp;
        char enc[4];
        size_t n = 0;

        if (sizeof(wchar_t) == 2) {
            unsigned long u0 = ((unsigned long)sb->data[i]) & 0xFFFFUL;
            if (u0 >= 0xD800UL && u0 <= 0xDBFFUL && i + 1 < sb->len) {
                unsigned long u1 = ((unsigned long)sb->data[i + 1]) & 0xFFFFUL;
                if (u1 >= 0xDC00UL && u1 <= 0xDFFFUL) {
                    cp = 0x10000UL + (((u0 - 0xD800UL) << 10) | (u1 - 0xDC00UL));
                    i += 2;
                } else {
                    cp = 0xFFFDUL;
                    i += 1;
                }
            } else if (u0 >= 0xD800UL && u0 <= 0xDFFFUL) {
                cp = 0xFFFDUL;
                i += 1;
            } else {
                cp = u0;
                i += 1;
            }
        } else {
            cp = (unsigned long)sb->data[i++];
            if (cp > 0x10FFFFUL || (cp >= 0xD800UL && cp <= 0xDFFFUL)) {
                cp = 0xFFFDUL;
            }
        }

        if (cp < 0x80UL) {
            enc[0] = (char)cp;
            n = 1;
        } else if (cp < 0x800UL) {
            enc[0] = (char)(0xC0UL | (cp >> 6));
            enc[1] = (char)(0x80UL | (cp & 0x3FUL));
            n = 2;
        } else if (cp < 0x10000UL) {
            enc[0] = (char)(0xE0UL | (cp >> 12));
            enc[1] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
            enc[2] = (char)(0x80UL | (cp & 0x3FUL));
            n = 3;
        } else {
            enc[0] = (char)(0xF0UL | (cp >> 18));
            enc[1] = (char)(0x80UL | ((cp >> 12) & 0x3FUL));
            enc[2] = (char)(0x80UL | ((cp >> 6) & 0x3FUL));
            enc[3] = (char)(0x80UL | (cp & 0x3FUL));
            n = 4;
        }

        if (sbuf_append_mem(out, enc, n) != 0) {
            sbuf_kill(out);
            return NULL;
        }
    }

    return out;
}

sbuf_w EXPORT *sbuf_clone_w(const sbuf_w *sb)
{
    if (sb == NULL) {
        return NULL;
    }
    return sbuf_from_mem_w(sb->data, sb->len);
}

sbuf_w EXPORT *sbuf_substr_w(const sbuf_w *sb, size_t pos, size_t len)
{
    size_t avail;

    if (sb == NULL || pos > sb->len) {
        return NULL;
    }

    if (sb->data == NULL) {
        return (pos == 0 && sb->len == 0) ? sbuf_init_w(0) : NULL;
    }

    avail = sb->len - pos;
    if (len > avail) {
        len = avail;
    }

    return sbuf_from_mem_w(sb->data + pos, len);
}

void EXPORT sbuf_clear_w(sbuf_w *sb)
{
    if (sb == NULL) {
        return;
    }

    sb->len = 0;
    if (sb->data != NULL) {
        sb->data[0] = (wchar_t)0;
    }
}

void EXPORT sbuf_kill_w(sbuf_w *sb)
{
    if (sb == NULL) {
        return;
    }

    if (sb->data != NULL) {
        if (sb->is_pooled) {
            sbufw_pool_free(&g_wbuf_pool, sb->data);
        } else {
            g_dg_alloc.free_fn(sb->data);
        }
        sb->data = NULL;
    }

    sb->len = 0;
    sb->capacity = 0;
    sb->is_pooled = 0;
    sbufw_pool_free(&g_whdr_pool, sb);
}

void EXPORT sbuf_pool_shutdown_w(void)
{
    sbufw_pool_destroy(&g_wbuf_pool);
    sbufw_pool_destroy(&g_whdr_pool);
}

/****************************************************************************
 * capacity management (pool -> heap promotion and heap -> pool demotion)
 ****************************************************************************/
int EXPORT sbuf_reserve_w(sbuf_w *sb, size_t additional)
{
    size_t needed;
    size_t new_cap;
    wchar_t *new_buf;

    if (sb == NULL) {
        return -1;
    }

    if (sb->len >= SBUFW_MAX_UNITS - 1 || additional > SBUFW_MAX_UNITS - 1 - sb->len) {
        return -1;
    }

    needed = sb->len + additional + 1;
    if (needed <= sb->capacity) {
        return 0;
    }

    if (sb->capacity > SBUFW_MAX_UNITS >> 1) {
        new_cap = needed;
    } else {
        new_cap = sb->capacity << 1;
        if (new_cap < needed) {
            new_cap = needed;
        }
    }

    if (sb->is_pooled) {
        new_buf = (wchar_t *)g_dg_alloc.malloc_fn(new_cap * sizeof(wchar_t));
        if (new_buf == NULL) {
            return -1;
        }
        if (sb->data != NULL) {
            memcpy(new_buf, sb->data, (sb->len + 1) * sizeof(wchar_t));
            sbufw_pool_free(&g_wbuf_pool, sb->data);
        } else {
            new_buf[0] = (wchar_t)0;
        }
        sb->data = new_buf;
        sb->capacity = new_cap;
        sb->is_pooled = 0;
    } else {
        new_buf = (wchar_t *)g_dg_alloc.realloc_fn(sb->data, new_cap * sizeof(wchar_t));
        if (new_buf == NULL) {
            return -1;
        }
        if (sb->data == NULL && sb->len == 0) {
            new_buf[0] = (wchar_t)0;
        }
        sb->data = new_buf;
        sb->capacity = new_cap;
    }

    return 0;
}

int EXPORT sbuf_shrink_to_fit_w(sbuf_w *sb)
{
    size_t needed;
    wchar_t *buf;

    if (sb == NULL || sb->data == NULL || sb->len >= SBUFW_MAX_UNITS) {
        return -1;
    }

    if (sb->is_pooled) {
        return 0;
    }

    needed = sb->len + 1;
    if (needed <= SBUF_W_POOL_BUF_SIZE && g_wbuf_pool.initialized) {
        buf = (wchar_t *)sbufw_pool_alloc(&g_wbuf_pool);
        if (buf != NULL) {
            memcpy(buf, sb->data, needed * sizeof(wchar_t));
            g_dg_alloc.free_fn(sb->data);
            sb->data = buf;
            sb->capacity = SBUF_W_POOL_BUF_SIZE;
            sb->is_pooled = 1;
            return 0;
        }
    }

    if (needed < sb->capacity) {
        buf = (wchar_t *)g_dg_alloc.realloc_fn(sb->data, needed * sizeof(wchar_t));
        if (buf == NULL) {
            return -1;
        }
        sb->data = buf;
        sb->capacity = needed;
    }

    return 0;
}

/****************************************************************************
 * appending and C89-safe wide formatted building
 ****************************************************************************/
int EXPORT sbuf_append_char_w(sbuf_w *sb, wchar_t c)
{
    if (sb == NULL) {
        return -1;
    }

    if (sb->len + 2 > sb->capacity) {
        if (sbuf_reserve_w(sb, 1) != 0) {
            return -1;
        }
    }

    sb->data[sb->len++] = c;
    sb->data[sb->len] = (wchar_t)0;
    return 0;
}

int EXPORT sbuf_append_mem_w(sbuf_w *sb, const wchar_t *data, size_t len)
{
    const wchar_t *src;
    size_t alias_offset;
    int is_aliased;

    if (sb == NULL || (data == NULL && len > 0)) {
        return -1;
    }

    if (len == 0) {
        return 0;
    }

    src = data;
    is_aliased = 0;
    alias_offset = 0;

    if (sb->data != NULL && src >= sb->data && src <= sb->data + sb->len) {
        is_aliased = 1;
        alias_offset = (size_t)(src - sb->data);
    }

    if (sbuf_reserve_w(sb, len) != 0) {
        return -1;
    }

    if (is_aliased) {
        src = sb->data + alias_offset;
    }

    memmove(sb->data + sb->len, src, len * sizeof(wchar_t));
    sb->len += len;
    sb->data[sb->len] = (wchar_t)0;
    return 0;
}

int EXPORT sbuf_append_cstr_w(sbuf_w *sb, const wchar_t *str)
{
    if (sb == NULL) {
        return -1;
    }
    if (str == NULL) {
        return 0;
    }
    return sbuf_append_mem_w(sb, str, sbufw_slen(str));
}

int EXPORT sbuf_append_sbuf_w(sbuf_w *sb, const sbuf_w *other)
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

    if (sbuf_reserve_w(sb, other_len) != 0) {
        return -1;
    }

    memmove(sb->data + sb->len, other->data, other_len * sizeof(wchar_t));
    sb->len += other_len;
    sb->data[sb->len] = (wchar_t)0;
    return 0;
}

static int sbufw_append_base(sbuf_w *sb, unsigned long val, unsigned int base, int upper)
{
    wchar_t tmp[68];
    const char *digits;
    size_t pos;

    digits = upper ? "0123456789ABCDEF" : "0123456789abcdef";
    pos = sizeof(tmp) / sizeof(tmp[0]);

    if (val == 0) {
        tmp[--pos] = (wchar_t)'0';
    } else {
        while (val > 0) {
            tmp[--pos] = (wchar_t)digits[val % base];
            val /= base;
        }
    }

    return sbuf_append_mem_w(sb, tmp + pos, (sizeof(tmp) / sizeof(tmp[0])) - pos);
}

static int sbufw_append_ptr(sbuf_w *sb, const void *ptr)
{
    size_t val;
    wchar_t tmp[2 + sizeof(void *) * 2];
    const char *digits;
    size_t pos;

    digits = "0123456789abcdef";
    val = (size_t)ptr;
    pos = sizeof(tmp) / sizeof(tmp[0]);

    if (val == 0) {
        tmp[--pos] = (wchar_t)'0';
    } else {
        while (val > 0) {
            tmp[--pos] = (wchar_t)digits[val & 0x0fU];
            val >>= 4;
        }
    }

    tmp[--pos] = (wchar_t)'x';
    tmp[--pos] = (wchar_t)'0';

    return sbuf_append_mem_w(sb, tmp + pos, (sizeof(tmp) / sizeof(tmp[0])) - pos);
}

static int sbufw_append_narrow_ascii(sbuf_w *sb, const char *s)
{
    size_t n;
    size_t i;
    if (s == NULL) {
        return sbuf_append_cstr_w(sb, L"(null)");
    }
    n = strlen(s);
    if (n == 0) {
        return 0;
    }
    if (sbuf_reserve_w(sb, n) != 0) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        sb->data[sb->len + i] = (wchar_t)(unsigned char)s[i];
    }
    sb->len += n;
    sb->data[sb->len] = (wchar_t)0;
    return 0;
}

int EXPORT sbuf_append_uint_w(sbuf_w *sb, unsigned long val)
{
    if (sb == NULL) {
        return -1;
    }
    return sbufw_append_base(sb, val, 10, 0);
}

int EXPORT sbuf_append_int_w(sbuf_w *sb, long val)
{
    unsigned long mag;

    if (sb == NULL) {
        return -1;
    }

    if (val < 0) {
        if (sbuf_append_char_w(sb, (wchar_t)'-') != 0) {
            return -1;
        }
        mag = (unsigned long)(-(val + 1)) + 1UL;
    } else {
        mag = (unsigned long)val;
    }

    return sbufw_append_base(sb, mag, 10, 0);
}

int EXPORT sbuf_append_fmt_w(sbuf_w *sb, const wchar_t *fmt, ...)
{
    va_list ap;
    const wchar_t *p;
    const wchar_t *seg;
    const wchar_t *ws_arg;
    const char *hs_arg;
    int is_long;
    int is_short;
    int rc;

    if (sb == NULL || fmt == NULL) {
        return -1;
    }

    rc = 0;
    va_start(ap, fmt);

    p = fmt;
    seg = fmt;

    while (*p != (wchar_t)0) {
        if (*p != (wchar_t)'%') {
            p++;
            continue;
        }

        if (p > seg) {
            if (sbuf_append_mem_w(sb, seg, (size_t)(p - seg)) != 0) {
                rc = -1;
                break;
            }
        }

        p++;
        is_long = 0;
        is_short = 0;
        if (*p == (wchar_t)'l') {
            is_long = 1;
            p++;
        } else if (*p == (wchar_t)'h') {
            is_short = 1;
            p++;
        }

        switch (*p) {
            case (wchar_t)0:
                rc = -1;
                break;
            case (wchar_t)'%':
                rc = sbuf_append_char_w(sb, (wchar_t)'%');
                break;
            case (wchar_t)'c':
                rc = sbuf_append_char_w(sb, (wchar_t)va_arg(ap, int));
                break;
            case (wchar_t)'s':
                if (is_short) {
                    hs_arg = va_arg(ap, const char *);
                    rc = sbufw_append_narrow_ascii(sb, hs_arg);
                } else {
                    ws_arg = va_arg(ap, const wchar_t *);
                    rc = sbuf_append_cstr_w(sb, (ws_arg != NULL) ? ws_arg : L"(null)");
                }
                break;
            case (wchar_t)'d':
            case (wchar_t)'i':
                if (is_long) {
                    rc = sbuf_append_int_w(sb, va_arg(ap, long));
                } else {
                    rc = sbuf_append_int_w(sb, (long)va_arg(ap, int));
                }
                break;
            case (wchar_t)'u':
                if (is_long) {
                    rc = sbuf_append_uint_w(sb, va_arg(ap, unsigned long));
                } else {
                    rc = sbuf_append_uint_w(sb, (unsigned long)va_arg(ap, unsigned int));
                }
                break;
            case (wchar_t)'x':
                if (is_long) {
                    rc = sbufw_append_base(sb, va_arg(ap, unsigned long), 16, 0);
                } else {
                    rc = sbufw_append_base(sb, (unsigned long)va_arg(ap, unsigned int), 16, 0);
                }
                break;
            case (wchar_t)'X':
                if (is_long) {
                    rc = sbufw_append_base(sb, va_arg(ap, unsigned long), 16, 1);
                } else {
                    rc = sbufw_append_base(sb, (unsigned long)va_arg(ap, unsigned int), 16, 1);
                }
                break;
            case (wchar_t)'p':
                rc = sbufw_append_ptr(sb, va_arg(ap, void *));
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
        if (sbuf_append_mem_w(sb, seg, (size_t)(p - seg)) != 0) {
            rc = -1;
        }
    }

    va_end(ap);
    return rc;
}

/****************************************************************************
 * in-place mutation, slicing, and text justification
 ****************************************************************************/
int EXPORT sbuf_insert_w(sbuf_w *sb, size_t pos, const wchar_t *str)
{
    size_t slen;
    size_t tail_len;
    size_t alias_offset;
    int is_aliased;

    if (sb == NULL || str == NULL || pos > sb->len) {
        return -1;
    }

    slen = sbufw_slen(str);
    if (slen == 0) {
        return 0;
    }

    is_aliased = 0;
    alias_offset = 0;
    if (sb->data != NULL && str >= sb->data && str <= sb->data + sb->len) {
        is_aliased = 1;
        alias_offset = (size_t)(str - sb->data);
    }

    if (sbuf_reserve_w(sb, slen) != 0) {
        return -1;
    }

    tail_len = sb->len - pos;
    memmove(sb->data + pos + slen, sb->data + pos, (tail_len + 1) * sizeof(wchar_t));

    if (!is_aliased) {
        memcpy(sb->data + pos, str, slen * sizeof(wchar_t));
    } else if (alias_offset >= pos) {
        memmove(sb->data + pos, sb->data + alias_offset + slen, slen * sizeof(wchar_t));
    } else if (alias_offset + slen <= pos) {
        memmove(sb->data + pos, sb->data + alias_offset, slen * sizeof(wchar_t));
    } else {
        size_t left_part = pos - alias_offset;
        memmove(sb->data + pos, sb->data + alias_offset, left_part * sizeof(wchar_t));
        memmove(sb->data + pos + left_part, sb->data + pos + slen, (slen - left_part) * sizeof(wchar_t));
    }

    sb->len += slen;
    return 0;
}

int EXPORT sbuf_erase_w(sbuf_w *sb, size_t pos, size_t count)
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
        sb->data[pos] = (wchar_t)0;
        return 0;
    }

    tail_len = sb->len - (pos + count);
    memmove(sb->data + pos, sb->data + pos + count, (tail_len + 1) * sizeof(wchar_t));
    sb->len -= count;
    return 0;
}

void EXPORT sbuf_truncate_w(sbuf_w *sb, size_t new_len)
{
    if (sb == NULL || sb->data == NULL || new_len >= sb->len) {
        return;
    }

    sb->len = new_len;
    sb->data[new_len] = (wchar_t)0;
}

void EXPORT sbuf_trim_w(sbuf_w *sb)
{
    size_t start;
    size_t end;
    size_t new_len;

    if (sb == NULL || sb->data == NULL || sb->len == 0) {
        return;
    }

    start = 0;
    while (start < sb->len && sbufw_is_space(sb->data[start])) {
        start++;
    }

    if (start == sb->len) {
        sb->len = 0;
        sb->data[0] = (wchar_t)0;
        return;
    }

    end = sb->len;
    while (end > start && sbufw_is_space(sb->data[end - 1])) {
        end--;
    }

    new_len = end - start;
    if (start > 0) {
        memmove(sb->data, sb->data + start, new_len * sizeof(wchar_t));
    }
    sb->len = new_len;
    sb->data[new_len] = (wchar_t)0;
}

void EXPORT sbuf_left_trim_w(sbuf_w *sb)
{
    size_t start;
    size_t new_len;

    if (sb == NULL || sb->data == NULL || sb->len == 0) {
        return;
    }

    start = 0;
    while (start < sb->len && sbufw_is_space(sb->data[start])) {
        start++;
    }

    if (start == 0) {
        return;
    }

    new_len = sb->len - start;
    if (new_len > 0) {
        memmove(sb->data, sb->data + start, new_len * sizeof(wchar_t));
    }
    sb->len = new_len;
    sb->data[new_len] = (wchar_t)0;
}

void EXPORT sbuf_right_trim_w(sbuf_w *sb)
{
    size_t end;

    if (sb == NULL || sb->data == NULL || sb->len == 0) {
        return;
    }

    end = sb->len;
    while (end > 0 && sbufw_is_space(sb->data[end - 1])) {
        end--;
    }

    sb->len = end;
    sb->data[end] = (wchar_t)0;
}

void EXPORT sbuf_left_w(sbuf_w *sb, size_t count)
{
    if (sb == NULL || sb->data == NULL || count >= sb->len) {
        return;
    }

    sb->len = count;
    sb->data[count] = (wchar_t)0;
}

void EXPORT sbuf_right_w(sbuf_w *sb, size_t count)
{
    size_t start;

    if (sb == NULL || sb->data == NULL || count >= sb->len) {
        return;
    }

    start = sb->len - count;
    if (count > 0) {
        memmove(sb->data, sb->data + start, count * sizeof(wchar_t));
    }
    sb->len = count;
    sb->data[count] = (wchar_t)0;
}

void EXPORT sbuf_mid_w(sbuf_w *sb, size_t start, size_t count)
{
    size_t avail;
    size_t take;

    if (sb == NULL || sb->data == NULL) {
        return;
    }

    if (start >= sb->len || count == 0) {
        sb->len = 0;
        sb->data[0] = (wchar_t)0;
        return;
    }

    avail = sb->len - start;
    take = (count < avail) ? count : avail;
    if (start > 0) {
        memmove(sb->data, sb->data + start, take * sizeof(wchar_t));
    }
    sb->len = take;
    sb->data[take] = (wchar_t)0;
}

int EXPORT sbuf_left_justify_w(sbuf_w *sb, const size_t spaces)
{
    size_t pad;

    if (sb == NULL || sb->data == NULL) {
        return -1;
    }
    if (sb->len >= spaces) {
        return 0;
    }

    pad = spaces - sb->len;
    if (sbuf_reserve_w(sb, pad) != 0) {
        return -1;
    }

    sbufw_fill_spaces(sb->data + sb->len, pad);
    sb->len = spaces;
    sb->data[spaces] = (wchar_t)0;
    return 0;
}

int EXPORT sbuf_center_w(sbuf_w *sb, const size_t spaces)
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
    if (sbuf_reserve_w(sb, pad) != 0) {
        return -1;
    }

    left_pad = pad / 2;
    right_pad = pad - left_pad;

    if (left_pad > 0 && orig_len > 0) {
        memmove(sb->data + left_pad, sb->data, orig_len * sizeof(wchar_t));
    }
    if (left_pad > 0) {
        sbufw_fill_spaces(sb->data, left_pad);
    }
    if (right_pad > 0) {
        sbufw_fill_spaces(sb->data + left_pad + orig_len, right_pad);
    }
    sb->len = spaces;
    sb->data[spaces] = (wchar_t)0;
    return 0;
}

int EXPORT sbuf_right_justify_w(sbuf_w *sb, const size_t spaces)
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
    if (sbuf_reserve_w(sb, pad) != 0) {
        return -1;
    }

    if (orig_len > 0) {
        memmove(sb->data + pad, sb->data, orig_len * sizeof(wchar_t));
    }
    sbufw_fill_spaces(sb->data, pad);
    sb->len = spaces;
    sb->data[spaces] = (wchar_t)0;
    return 0;
}

void EXPORT sbuf_to_lower_w(sbuf_w *sb)
{
    size_t i;

    if (sb == NULL || sb->data == NULL) {
        return;
    }

    for (i = 0; i < sb->len; i++) {
        sb->data[i] = sbufw_to_lower_char(sb->data[i]);
    }
}

void EXPORT sbuf_to_upper_w(sbuf_w *sb)
{
    size_t i;

    if (sb == NULL || sb->data == NULL) {
        return;
    }

    for (i = 0; i < sb->len; i++) {
        sb->data[i] = sbufw_to_upper_char(sb->data[i]);
    }
}

int EXPORT sbuf_replace_w(sbuf_w *sb, const wchar_t *old_sub, const wchar_t *new_sub)
{
    size_t old_len;
    size_t new_len;
    size_t count;
    size_t final_len;
    const wchar_t *scan;
    const wchar_t *end_ptr;
    const wchar_t *hit;
    wchar_t *dst;
    wchar_t *out;
    unsigned char out_pooled;
    size_t out_cap;
    size_t seg_len;

    if (sb == NULL || sb->data == NULL || old_sub == NULL || new_sub == NULL) {
        return -1;
    }

    old_len = sbufw_slen(old_sub);
    if (old_len == 0) {
        return -1;
    }

    new_len = sbufw_slen(new_sub);
    count = 0;
    scan = sb->data;
    end_ptr = sb->data + sb->len;

    while ((hit = sbufw_sstr_n(scan, (size_t)(end_ptr - scan), old_sub, old_len)) != NULL) {
        count++;
        scan = hit + old_len;
    }

    if (count == 0) {
        return 0;
    }

    if (new_len >= old_len) {
        if (sb->len >= SBUFW_MAX_UNITS - 1 ||
            (new_len - old_len) > (SBUFW_MAX_UNITS - 1 - sb->len) / count) {
            return -1;
        }
        final_len = sb->len + count * (new_len - old_len);
    } else {
        final_len = sb->len - count * (old_len - new_len);
    }

    if (final_len + 1 <= SBUF_W_POOL_BUF_SIZE) {
        if (sbufw_pool_ensure(&g_wbuf_pool, SBUF_W_POOL_BUF_SIZE * sizeof(wchar_t), SBUFW_POOL_SLAB_BLOCKS) != 0) {
            return -1;
        }
        out = (wchar_t *)sbufw_pool_alloc(&g_wbuf_pool);
        if (out == NULL) {
            return -1;
        }
        out_pooled = 1;
        out_cap = SBUF_W_POOL_BUF_SIZE;
    } else {
        out_cap = final_len + 1;
        out = (wchar_t *)g_dg_alloc.malloc_fn(out_cap * sizeof(wchar_t));
        if (out == NULL) {
            return -1;
        }
        out_pooled = 0;
    }

    dst = out;
    scan = sb->data;
    while ((hit = sbufw_sstr_n(scan, (size_t)(end_ptr - scan), old_sub, old_len)) != NULL) {
        seg_len = (size_t)(hit - scan);
        if (seg_len > 0) {
            memcpy(dst, scan, seg_len * sizeof(wchar_t));
            dst += seg_len;
        }
        if (new_len > 0) {
            memcpy(dst, new_sub, new_len * sizeof(wchar_t));
            dst += new_len;
        }
        scan = hit + old_len;
    }

    seg_len = (size_t)(end_ptr - scan);
    if (seg_len > 0) {
        memcpy(dst, scan, seg_len * sizeof(wchar_t));
        dst += seg_len;
    }
    *dst = (wchar_t)0;

    if (sb->is_pooled) {
        sbufw_pool_free(&g_wbuf_pool, sb->data);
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
const wchar_t EXPORT *sbuf_cstr_w(const sbuf_w *sb)
{
    if (sb == NULL || sb->data == NULL) {
        return L"";
    }
    return sb->data;
}

wchar_t EXPORT *sbuf_data_w(sbuf_w *sb)
{
    return (sb != NULL) ? sb->data : NULL;
}

size_t EXPORT sbuf_len_w(const sbuf_w *sb)
{
    return (sb != NULL) ? sb->len : 0;
}

size_t EXPORT sbuf_capacity_w(const sbuf_w *sb)
{
    return (sb != NULL) ? sb->capacity : 0;
}

int EXPORT sbuf_is_empty_w(const sbuf_w *sb)
{
    return (sb == NULL || sb->len == 0) ? 1 : 0;
}

int EXPORT sbuf_is_pooled_w(const sbuf_w *sb)
{
    return (sb != NULL && sb->is_pooled) ? 1 : 0;
}

int EXPORT sbuf_cmp_w(const sbuf_w *a, const sbuf_w *b)
{
    if (a == b) {
        return 0;
    }
    return sbufw_scmp(sbuf_cstr_w(a), sbuf_cstr_w(b));
}

int EXPORT sbuf_cmp_cstr_w(const sbuf_w *sb, const wchar_t *str)
{
    return sbufw_scmp(sbuf_cstr_w(sb), (str != NULL) ? str : L"");
}

int EXPORT sbuf_starts_with_w(const sbuf_w *sb, const wchar_t *prefix)
{
    size_t plen;

    if (sb == NULL || sb->data == NULL || prefix == NULL) {
        return 0;
    }

    plen = sbufw_slen(prefix);
    if (plen > sb->len) {
        return 0;
    }

    return (plen == 0 || memcmp(sb->data, prefix, plen * sizeof(wchar_t)) == 0) ? 1 : 0;
}

int EXPORT sbuf_ends_with_w(const sbuf_w *sb, const wchar_t *suffix)
{
    size_t slen;

    if (sb == NULL || sb->data == NULL || suffix == NULL) {
        return 0;
    }

    slen = sbufw_slen(suffix);
    if (slen > sb->len) {
        return 0;
    }

    return (slen == 0 || memcmp(sb->data + (sb->len - slen), suffix, slen * sizeof(wchar_t)) == 0) ? 1 : 0;
}

/****************************************************************************
 * wide string search equivalents (pointer and index variants)
 ****************************************************************************/
wchar_t EXPORT *sbuf_strstr_w(const sbuf_w *sb, const wchar_t *needle)
{
    size_t nlen;

    if (sb == NULL || sb->data == NULL || needle == NULL) {
        return NULL;
    }
    nlen = sbufw_slen(needle);
    if (nlen == 0) {
        return sb->data;
    }
    return (wchar_t *)sbufw_sstr_n(sb->data, sb->len, needle, nlen);
}

wchar_t EXPORT *sbuf_strchr_w(const sbuf_w *sb, wchar_t ch)
{
    size_t i;

    if (sb == NULL || sb->data == NULL) {
        return NULL;
    }

    if (ch == (wchar_t)0) {
        return sb->data + sb->len;
    }

    for (i = 0; i < sb->len; i++) {
        if (sb->data[i] == ch) {
            return sb->data + i;
        }
    }

    return NULL;
}

wchar_t EXPORT *sbuf_strrchr_w(const sbuf_w *sb, wchar_t ch)
{
    size_t i;

    if (sb == NULL || sb->data == NULL) {
        return NULL;
    }

    if (ch == (wchar_t)0) {
        return sb->data + sb->len;
    }

    i = sb->len;
    while (i > 0) {
        i--;
        if (sb->data[i] == ch) {
            return sb->data + i;
        }
    }

    return NULL;
}

wchar_t EXPORT *sbuf_strpbrk_w(const sbuf_w *sb, const wchar_t *accept)
{
    size_t i;

    if (sb == NULL || sb->data == NULL || accept == NULL) {
        return NULL;
    }

    for (i = 0; i < sb->len; i++) {
        if (sb->data[i] != (wchar_t)0 && sbufw_schr(accept, sb->data[i]) != NULL) {
            return sb->data + i;
        }
    }

    return NULL;
}

size_t EXPORT sbuf_strspn_w(const sbuf_w *sb, const wchar_t *accept)
{
    size_t i;

    if (sb == NULL || sb->data == NULL || accept == NULL) {
        return 0;
    }

    for (i = 0; i < sb->len; i++) {
        if (sb->data[i] == (wchar_t)0 || sbufw_schr(accept, sb->data[i]) == NULL) {
            break;
        }
    }

    return i;
}

size_t EXPORT sbuf_strcspn_w(const sbuf_w *sb, const wchar_t *reject)
{
    size_t i;

    if (sb == NULL || sb->data == NULL || reject == NULL) {
        return 0;
    }

    for (i = 0; i < sb->len; i++) {
        if (sb->data[i] == (wchar_t)0 || sbufw_schr(reject, sb->data[i]) != NULL) {
            break;
        }
    }

    return i;
}

ssize_t EXPORT sbuf_find_w(const sbuf_w *sb, const wchar_t *needle, size_t start_pos)
{
    const wchar_t *hit;
    size_t nlen;

    if (sb == NULL || sb->data == NULL || needle == NULL || start_pos > sb->len) {
        return -1;
    }

    nlen = sbufw_slen(needle);
    if (nlen == 0) {
        return (ssize_t)start_pos;
    }

    hit = sbufw_sstr_n(sb->data + start_pos, sb->len - start_pos, needle, nlen);
    if (hit == NULL) {
        return -1;
    }

    return (ssize_t)(hit - sb->data);
}

ssize_t EXPORT sbuf_rfind_w(const sbuf_w *sb, const wchar_t *needle)
{
    size_t nlen;
    size_t i;

    if (sb == NULL || sb->data == NULL || needle == NULL) {
        return -1;
    }

    nlen = sbufw_slen(needle);
    if (nlen == 0) {
        return (ssize_t)sb->len;
    }
    if (nlen > sb->len) {
        return -1;
    }

    i = sb->len - nlen + 1;
    while (i > 0) {
        i--;
        if (memcmp(sb->data + i, needle, nlen * sizeof(wchar_t)) == 0) {
            return (ssize_t)i;
        }
    }

    return -1;
}

ssize_t EXPORT sbuf_find_char_w(const sbuf_w *sb, wchar_t ch, size_t start_pos)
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

ssize_t EXPORT sbuf_rfind_char_w(const sbuf_w *sb, wchar_t ch)
{
    wchar_t *hit;

    hit = sbuf_strrchr_w(sb, ch);
    if (hit == NULL) {
        return -1;
    }

    return (ssize_t)(hit - sb->data);
}

/****************************************************************************
 * tokenization and config/CSV parsing helpers
 ****************************************************************************/
wchar_t EXPORT *sbuf_strtok_w(sbuf_w *sb, const wchar_t *delims, size_t *cursor)
{
    size_t pos;
    size_t start;

    if (sb == NULL || sb->data == NULL || delims == NULL || cursor == NULL) {
        return NULL;
    }

    pos = *cursor;
    while (pos < sb->len && sbufw_schr(delims, sb->data[pos]) != NULL) {
        pos++;
    }

    if (pos >= sb->len) {
        *cursor = pos;
        return NULL;
    }

    start = pos;
    while (pos < sb->len && sbufw_schr(delims, sb->data[pos]) == NULL) {
        pos++;
    }

    if (pos < sb->len) {
        sb->data[pos] = (wchar_t)0;
        pos++;
    }

    *cursor = pos;
    return sb->data + start;
}

int EXPORT sbuf_next_token_w(const sbuf_w *sb, const wchar_t *delims, size_t *cursor, sbuf_w *out_tok)
{
    size_t pos;
    size_t start;

    if (sb == NULL || sb->data == NULL || delims == NULL || cursor == NULL ||
        out_tok == NULL || sb == out_tok) {
        return -1;
    }

    sbuf_clear_w(out_tok);
    pos = *cursor;

    while (pos < sb->len && sbufw_schr(delims, sb->data[pos]) != NULL) {
        pos++;
    }

    if (pos >= sb->len) {
        *cursor = pos;
        return 0;
    }

    start = pos;
    while (pos < sb->len && sbufw_schr(delims, sb->data[pos]) == NULL) {
        pos++;
    }

    if (sbuf_append_mem_w(out_tok, sb->data + start, pos - start) != 0) {
        return -1;
    }

    if (pos < sb->len) {
        pos++;
    }
    *cursor = pos;
    return 1;
}

int EXPORT sbuf_next_field_w(const sbuf_w *sb, wchar_t delim, size_t *cursor, sbuf_w *out_field)
{
    size_t start;
    size_t end;

    if (sb == NULL || sb->data == NULL || cursor == NULL ||
        out_field == NULL || sb == out_field) {
        return -1;
    }

    sbuf_clear_w(out_field);
    if (sb->len == 0 || *cursor > sb->len) {
        return 0;
    }

    start = *cursor;
    end = start;
    while (end < sb->len && sb->data[end] != delim) {
        end++;
    }

    if (end > start) {
        if (sbuf_append_mem_w(out_field, sb->data + start, end - start) != 0) {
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

int EXPORT sbuf_split_kv_w(const sbuf_w *sb, wchar_t sep, sbuf_w *out_key, sbuf_w *out_val)
{
    ssize_t idx;
    size_t sep_pos;

    if (sb == NULL || sb->data == NULL || out_key == NULL || out_val == NULL ||
        sb == out_key || sb == out_val || out_key == out_val) {
        return -1;
    }

    idx = sbuf_find_char_w(sb, sep, 0);
    if (idx < 0) {
        return -1;
    }

    sep_pos = (size_t)idx;
    sbuf_clear_w(out_key);
    sbuf_clear_w(out_val);

    if (sep_pos > 0) {
        if (sbuf_append_mem_w(out_key, sb->data, sep_pos) != 0) {
            return -1;
        }
    }
    if (sep_pos + 1 < sb->len) {
        if (sbuf_append_mem_w(out_val, sb->data + sep_pos + 1, sb->len - (sep_pos + 1)) != 0) {
            return -1;
        }
    }

    sbuf_trim_w(out_key);
    sbuf_trim_w(out_val);
    return 0;
}
