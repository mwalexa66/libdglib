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
 * @file json.c
 * @brief ANSI & UTF-8 streaming (SAX) and hierarchical (DOM) JSON parser implementation.
 */

#include "libdglib.h"
#include "json.h"
#include <errno.h>
#include <limits.h>
#include <stdlib.h>
#include <string.h>

#define JSON_STREAM_CHUNK 4096
#define JSON_STACK_WORDS  32    /* 32 * 32 = 1024 nesting levels on stack */

/* parser state machine states */
enum {
    JP_VALUE = 0,
    JP_OBJ_FIRST_KEY,
    JP_OBJ_KEY,
    JP_OBJ_COLON,
    JP_OBJ_AFTER_VAL,
    JP_ARR_FIRST_VAL,
    JP_ARR_AFTER_VAL,
    JP_DONE
};

/* Windows-1252 mapping for 0x80..0x9F when transcoding ANSI input to UTF-8 */
static const unsigned int g_cp1252_table[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
};

/* streaming byte reader (supports memory buffer or FILE *) */
typedef struct json_reader {
    FILE *fp;
    const unsigned char *mem;
    size_t mem_len;
    size_t mem_pos;
    unsigned char buf[JSON_STREAM_CHUNK];
    size_t buf_len;
    size_t buf_pos;
    size_t line;
    size_t col;
    int eof;
    int io_err;
    /* small push-back for UTF-8 validation without losing bytes */
    unsigned char unget[8];
    int unget_len;
} json_reader;

/* streaming SAX parser state */
typedef struct json_sax_state {
    json_reader *rd;
    const json_sax_callbacks *cb;
    void *user_ctx;
    int encoding;
    int state;

    /* bit-stack for container nesting: 0 = object, 1 = array */
    unsigned long stack_inline[JSON_STACK_WORDS];
    unsigned long *stack_words;
    size_t stack_cap_bits;
    size_t depth;

    sbuf *tok_buf;
    int err_code;
} json_sax_state;

/* open a file via narrow path or Windows wide path using portable modes */
static FILE *json_open_file(const char *filename, const wchar_t *wfilename,
                            const char *mode, const wchar_t *wmode)
{
    FILE *fp;

    fp = NULL;
    if (filename != NULL) {
        fp = fopen(filename, mode);
    } else if (wfilename != NULL) {
#if defined(_WIN32)
        fp = _wfopen(wfilename, wmode);
#else
        (void)wfilename;
        (void)wmode;
#endif
    }
    return fp;
}

/****************************************************************************
 * UTF-8 and ANSI encoding helpers
 ****************************************************************************/
static int json_append_codepoint_utf8(sbuf *out, unsigned long cp)
{
    unsigned char seq[4];

    if (cp <= 0x7FUL) {
        return sbuf_append_char(out, (char)cp);
    }
    if (cp <= 0x7FFUL) {
        seq[0] = (unsigned char)(0xC0UL | (cp >> 6));
        seq[1] = (unsigned char)(0x80UL | (cp & 0x3FUL));
        return sbuf_append_mem(out, seq, 2);
    }
    if (cp <= 0xFFFFUL) {
        if (cp >= 0xD800UL && cp <= 0xDFFFUL) {
            return -1; /* unpaired UTF-16 surrogate */
        }
        seq[0] = (unsigned char)(0xE0UL | (cp >> 12));
        seq[1] = (unsigned char)(0x80UL | ((cp >> 6) & 0x3FUL));
        seq[2] = (unsigned char)(0x80UL | (cp & 0x3FUL));
        return sbuf_append_mem(out, seq, 3);
    }
    if (cp <= 0x10FFFFUL) {
        seq[0] = (unsigned char)(0xF0UL | (cp >> 18));
        seq[1] = (unsigned char)(0x80UL | ((cp >> 12) & 0x3FUL));
        seq[2] = (unsigned char)(0x80UL | ((cp >> 6) & 0x3FUL));
        seq[3] = (unsigned char)(0x80UL | (cp & 0x3FUL));
        return sbuf_append_mem(out, seq, 4);
    }

    return -1;
}

static unsigned long json_ansi_to_codepoint(unsigned char b)
{
    if (b >= 0x80 && b <= 0x9F) {
        return (unsigned long)g_cp1252_table[b - 0x80];
    }
    return (unsigned long)b;
}

static int json_hex_digit(int ch)
{
    if (ch >= '0' && ch <= '9') {
        return ch - '0';
    }
    if (ch >= 'a' && ch <= 'f') {
        return 10 + (ch - 'a');
    }
    if (ch >= 'A' && ch <= 'F') {
        return 10 + (ch - 'A');
    }
    return -1;
}

/****************************************************************************
 * buffered byte reader (with UTF-8 BOM detection at stream start)
 ****************************************************************************/
static void json_reader_init_mem(json_reader *rd, const char *src, size_t len)
{
    memset(rd, 0, sizeof(json_reader));
    rd->mem = (const unsigned char *)src;
    rd->mem_len = len;
    rd->line = 1;
    rd->col = 1;

    /* skip optional UTF-8 BOM (EF BB BF) */
    if (len >= 3 &&
        rd->mem[0] == 0xEF && rd->mem[1] == 0xBB && rd->mem[2] == 0xBF) {
        rd->mem_pos = 3;
    }
}

static void json_reader_init_file(json_reader *rd, FILE *fp)
{
    size_t n;

    memset(rd, 0, sizeof(json_reader));
    rd->fp = fp;
    rd->line = 1;
    rd->col = 1;

    n = fread(rd->buf, 1, sizeof(rd->buf), fp);
    if (n == 0) {
        if (ferror(fp)) {
            rd->io_err = 1;
        }
        rd->eof = 1;
        return;
    }

    rd->buf_len = n;
    /* skip optional UTF-8 BOM at beginning of file */
    if (n >= 3 &&
        rd->buf[0] == 0xEF && rd->buf[1] == 0xBB && rd->buf[2] == 0xBF) {
        rd->buf_pos = 3;
    }
}

static int json_reader_fill(json_reader *rd)
{
    size_t n;

    if (rd->eof) {
        return 0;
    }

    if (rd->fp == NULL) {
        rd->eof = 1;
        return 0;
    }

    n = fread(rd->buf, 1, sizeof(rd->buf), rd->fp);
    if (n == 0) {
        if (ferror(rd->fp)) {
            rd->io_err = 1;
        }
        rd->eof = 1;
        return 0;
    }

    rd->buf_len = n;
    rd->buf_pos = 0;
    return 1;
}

static int json_peek(json_reader *rd)
{
    if (rd->unget_len > 0) {
        return (int)rd->unget[rd->unget_len - 1];
    }
    if (rd->fp == NULL) {
        if (rd->mem_pos >= rd->mem_len) {
            rd->eof = 1;
            return EOF;
        }
        return (int)rd->mem[rd->mem_pos];
    }

    if (rd->buf_pos >= rd->buf_len) {
        if (!json_reader_fill(rd)) {
            return EOF;
        }
    }
    return (int)rd->buf[rd->buf_pos];
}

static int json_get(json_reader *rd)
{
    int ch;

    ch = json_peek(rd);
    if (ch == EOF) {
        return EOF;
    }

    if (rd->unget_len > 0) {
        rd->unget_len--;
    } else if (rd->fp == NULL) {
        rd->mem_pos++;
    } else {
        rd->buf_pos++;
    }

    if (ch == '\n') {
        rd->line++;
        rd->col = 1;
    } else {
        rd->col++;
    }

    return ch;
}

static void json_unget(json_reader *rd, int ch)
{
    if (ch == EOF || rd->unget_len >= (int)sizeof(rd->unget)) {
        return;
    }
    rd->unget[rd->unget_len++] = (unsigned char)ch;
    if (ch == '\n') {
        if (rd->line > 1) rd->line--;
        /* column restore is approximate; sufficient for error reporting */
    } else if (rd->col > 1) {
        rd->col--;
    }
    rd->eof = 0;
}

static void json_skip_ws(json_reader *rd)
{
    int ch;

    for (;;) {
        ch = json_peek(rd);
        if (ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r') {
            json_get(rd);
        } else {
            break;
        }
    }
}

/****************************************************************************
 * parser error reporting and container nesting bit-stack
 ****************************************************************************/
static int json_fail(json_sax_state *st, int code, const char *msg)
{
    st->err_code = code;
    if (st->cb != NULL && st->cb->on_error != NULL) {
        st->cb->on_error(st->user_ctx, code, st->rd->line, st->rd->col, msg);
    }
    return code;
}

static int json_stack_push(json_sax_state *st, int is_array)
{
    size_t word_idx;
    size_t bit_idx;
    size_t old_words;
    size_t new_words;
    unsigned long *grown;

    if (st->depth >= st->stack_cap_bits) {
        old_words = st->stack_cap_bits / 32;
        if (old_words > ((size_t)-1) / (32 * sizeof(unsigned long))) {
            return -1;
        }
        new_words = old_words << 1;
        if (st->stack_words == st->stack_inline) {
            grown = (unsigned long *)g_dg_alloc.calloc_fn(new_words, sizeof(unsigned long));
            if (grown == NULL) {
                return -1;
            }
            memcpy(grown, st->stack_inline, old_words * sizeof(unsigned long));
        } else {
            grown = (unsigned long *)g_dg_alloc.realloc_fn(st->stack_words,
                                             new_words * sizeof(unsigned long));
            if (grown == NULL) {
                return -1;
            }
            memset(grown + old_words, 0,
                   (new_words - old_words) * sizeof(unsigned long));
        }
        st->stack_words = grown;
        st->stack_cap_bits = new_words * 32;
    }

    word_idx = st->depth >> 5;
    bit_idx = st->depth & 31;

    if (is_array) {
        st->stack_words[word_idx] |= (1UL << bit_idx);
    } else {
        st->stack_words[word_idx] &= ~(1UL << bit_idx);
    }

    st->depth++;
    return 0;
}

static int json_stack_top_is_array(const json_sax_state *st)
{
    size_t idx;
    size_t word_idx;
    size_t bit_idx;

    idx = st->depth - 1;
    word_idx = idx >> 5;
    bit_idx = idx & 31;

    return ((st->stack_words[word_idx] & (1UL << bit_idx)) != 0UL) ? 1 : 0;
}

/****************************************************************************
 * string literal parser (handles escapes, \uXXXX + surrogate pairs,
 * UTF-8 validation, and ANSI -> UTF-8 transcoding)
 ****************************************************************************/
static int json_parse_hex4(json_reader *rd, unsigned int *out_val)
{
    unsigned int val;
    int i;
    int ch;
    int d;

    val = 0;
    for (i = 0; i < 4; i++) {
        ch = json_get(rd);
        if (ch == EOF) {
            return -1;
        }
        d = json_hex_digit(ch);
        if (d < 0) {
            return -1;
        }
        val = (val << 4) | (unsigned int)d;
    }

    *out_val = val;
    return 0;
}

static int json_parse_string(json_sax_state *st)
{
    int ch;
    int next_ch;
    unsigned int u1;
    unsigned int u2;
    unsigned long cp;
    unsigned char lead;
    unsigned char cont[3];
    size_t seq_len;
    size_t i;
    int valid_utf8;

    size_t consumed;
    sbuf_clear(st->tok_buf);

    /* consume opening '"' */
    if (json_get(st->rd) != '"') {
        return json_fail(st, JSON_ERR_SYNTAX, "expected opening quote");
    }

    for (;;) {
        ch = json_get(st->rd);
        if (ch == EOF) {
            if (st->rd->io_err) {
                return json_fail(st, JSON_ERR_IO, "stream read error in string");
            }
            return json_fail(st, JSON_ERR_SYNTAX, "unterminated string literal");
        }

        if (ch == '"') {
            return JSON_OK;
        }

        if ((unsigned char)ch < 0x20) {
            return json_fail(st, JSON_ERR_SYNTAX, "unescaped control character in string");
        }

        if (ch == '\\') {
            ch = json_get(st->rd);
            if (ch == EOF) {
                return json_fail(st, JSON_ERR_ESCAPE, "incomplete escape sequence");
            }

            switch (ch) {
                case '"':  if (sbuf_append_char(st->tok_buf, '"') != 0) return json_fail(st, JSON_ERR_NOMEM, "out of memory"); break;
                case '\\': if (sbuf_append_char(st->tok_buf, '\\') != 0) return json_fail(st, JSON_ERR_NOMEM, "out of memory"); break;
                case '/':  if (sbuf_append_char(st->tok_buf, '/') != 0) return json_fail(st, JSON_ERR_NOMEM, "out of memory"); break;
                case 'b':  if (sbuf_append_char(st->tok_buf, '\b') != 0) return json_fail(st, JSON_ERR_NOMEM, "out of memory"); break;
                case 'f':  if (sbuf_append_char(st->tok_buf, '\f') != 0) return json_fail(st, JSON_ERR_NOMEM, "out of memory"); break;
                case 'n':  if (sbuf_append_char(st->tok_buf, '\n') != 0) return json_fail(st, JSON_ERR_NOMEM, "out of memory"); break;
                case 'r':  if (sbuf_append_char(st->tok_buf, '\r') != 0) return json_fail(st, JSON_ERR_NOMEM, "out of memory"); break;
                case 't':  if (sbuf_append_char(st->tok_buf, '\t') != 0) return json_fail(st, JSON_ERR_NOMEM, "out of memory"); break;
                case 'u':
                    if (json_parse_hex4(st->rd, &u1) != 0) {
                        return json_fail(st, JSON_ERR_ESCAPE, "invalid \\uXXXX hex escape");
                    }
                    if (u1 >= 0xD800U && u1 <= 0xDBFFU) {
                        /* high surrogate: expect \uDC00..\uDFFF low surrogate */
                        if (json_get(st->rd) != '\\' || json_get(st->rd) != 'u' ||
                            json_parse_hex4(st->rd, &u2) != 0 ||
                            u2 < 0xDC00U || u2 > 0xDFFFU) {
                            return json_fail(st, JSON_ERR_ESCAPE, "invalid UTF-16 surrogate pair");
                        }
                        cp = 0x10000UL +
                             (((unsigned long)(u1 - 0xD800U) << 10) |
                              (unsigned long)(u2 - 0xDC00U));
                    } else if (u1 >= 0xDC00U && u1 <= 0xDFFFU) {
                        return json_fail(st, JSON_ERR_ESCAPE, "unexpected low UTF-16 surrogate");
                    } else {
                        cp = (unsigned long)u1;
                    }
                    if (json_append_codepoint_utf8(st->tok_buf, cp) != 0) {
                        return json_fail(st, JSON_ERR_NOMEM, "out of memory");
                    }
                    break;
                default:
                    return json_fail(st, JSON_ERR_ESCAPE, "invalid escape character");
            }
            continue;
        }

        lead = (unsigned char)ch;
        if (lead < 0x80) {
            if (sbuf_append_char(st->tok_buf, (char)lead) != 0) {
                return json_fail(st, JSON_ERR_NOMEM, "out of memory");
            }
            continue;
        }

        /* High byte (0x80..0xFF): handle according to encoding mode */
        if (st->encoding == JSON_ENC_ANSI) {
            if (json_append_codepoint_utf8(st->tok_buf, json_ansi_to_codepoint(lead)) != 0) {
                return json_fail(st, JSON_ERR_NOMEM, "out of memory");
            }
            continue;
        }

        /* Check expected UTF-8 multi-byte sequence length */
        if (lead >= 0xC2 && lead <= 0xDF) {
            seq_len = 2;
        } else if (lead >= 0xE0 && lead <= 0xEF) {
            seq_len = 3;
        } else if (lead >= 0xF0 && lead <= 0xF4) {
            seq_len = 4;
        } else {
            seq_len = 0;
        }

        valid_utf8 = 0;
        consumed = 0;
        if (seq_len > 0) {
            valid_utf8 = 1;
            for (i = 0; i < seq_len - 1; i++) {
                next_ch = json_peek(st->rd);
                if (next_ch == EOF || (((unsigned char)next_ch) & 0xC0) != 0x80) {
                    valid_utf8 = 0;
                    break;
                }
                cont[i] = (unsigned char)json_get(st->rd);
                consumed++;
            }

            if (valid_utf8 && consumed == seq_len - 1) {
                /* check overlong encodings and surrogate/range limits */
                if (seq_len == 3) {
                    if ((lead == 0xE0 && cont[0] < 0xA0) ||
                        (lead == 0xED && cont[0] > 0x9F)) {
                        valid_utf8 = 0;
                    }
                } else if (seq_len == 4) {
                    if ((lead == 0xF0 && cont[0] < 0x90) ||
                        (lead == 0xF4 && cont[0] > 0x8F)) {
                        valid_utf8 = 0;
                    }
                }
            } else {
                valid_utf8 = 0;
            }

            if (!valid_utf8 && consumed > 0) {
                /* push continuation bytes back in reverse order */
                for (i = consumed; i-- > 0; ) {
                    json_unget(st->rd, cont[i]);
                }
            }
        }

        if (valid_utf8) {
            if (sbuf_append_char(st->tok_buf, (char)lead) != 0 ||
                sbuf_append_mem(st->tok_buf, cont, seq_len - 1) != 0) {
                return json_fail(st, JSON_ERR_NOMEM, "out of memory");
            }
        } else if (st->encoding == JSON_ENC_AUTO) {
            /* Fallback: treat non-UTF8 high byte as single-byte ANSI character.
               Continuation bytes (if any) have been pushed back and will be
               re-examined on the next iteration. */
            if (json_append_codepoint_utf8(st->tok_buf, json_ansi_to_codepoint(lead)) != 0) {
                return json_fail(st, JSON_ERR_NOMEM, "out of memory");
            }
        } else {
            return json_fail(st, JSON_ERR_ENCODING, "invalid UTF-8 byte sequence");
        }
    }
}

/****************************************************************************
 * number and keyword (true / false / null) parsers
 ****************************************************************************/
static int json_parse_number(json_sax_state *st)
{
    int ch;
    int has_frac;
    int has_exp;
    int is_int;
    long int_val;
    double num_val;
    const char *raw;
    char *endptr;

    sbuf_clear(st->tok_buf);
    has_frac = 0;
    has_exp = 0;

    ch = json_peek(st->rd);
    if (ch == '-') {
        if (sbuf_append_char(st->tok_buf, (char)json_get(st->rd)) != 0) {
            return json_fail(st, JSON_ERR_NOMEM, "out of memory");
        }
        ch = json_peek(st->rd);
    }

    if (ch == '0') {
        if (sbuf_append_char(st->tok_buf, (char)json_get(st->rd)) != 0) {
            return json_fail(st, JSON_ERR_NOMEM, "out of memory");
        }
        ch = json_peek(st->rd);
        if (ch >= '0' && ch <= '9') {
            return json_fail(st, JSON_ERR_NUMBER, "leading zeros not allowed in JSON number");
        }
    } else if (ch >= '1' && ch <= '9') {
        while ((ch = json_peek(st->rd)) >= '0' && ch <= '9') {
            if (sbuf_append_char(st->tok_buf, (char)json_get(st->rd)) != 0) {
                return json_fail(st, JSON_ERR_NOMEM, "out of memory");
            }
        }
    } else {
        return json_fail(st, JSON_ERR_NUMBER, "invalid number syntax");
    }

    /* fractional part */
    if (json_peek(st->rd) == '.') {
        has_frac = 1;
        if (sbuf_append_char(st->tok_buf, (char)json_get(st->rd)) != 0) {
            return json_fail(st, JSON_ERR_NOMEM, "out of memory");
        }
        ch = json_peek(st->rd);
        if (ch < '0' || ch > '9') {
            return json_fail(st, JSON_ERR_NUMBER, "expected digit after decimal point");
        }
        while ((ch = json_peek(st->rd)) >= '0' && ch <= '9') {
            if (sbuf_append_char(st->tok_buf, (char)json_get(st->rd)) != 0) {
                return json_fail(st, JSON_ERR_NOMEM, "out of memory");
            }
        }
    }

    /* exponent part */
    ch = json_peek(st->rd);
    if (ch == 'e' || ch == 'E') {
        has_exp = 1;
        if (sbuf_append_char(st->tok_buf, (char)json_get(st->rd)) != 0) {
            return json_fail(st, JSON_ERR_NOMEM, "out of memory");
        }
        ch = json_peek(st->rd);
        if (ch == '+' || ch == '-') {
            if (sbuf_append_char(st->tok_buf, (char)json_get(st->rd)) != 0) {
                return json_fail(st, JSON_ERR_NOMEM, "out of memory");
            }
        }
        ch = json_peek(st->rd);
        if (ch < '0' || ch > '9') {
            return json_fail(st, JSON_ERR_NUMBER, "expected digit in number exponent");
        }
        while ((ch = json_peek(st->rd)) >= '0' && ch <= '9') {
            if (sbuf_append_char(st->tok_buf, (char)json_get(st->rd)) != 0) {
                return json_fail(st, JSON_ERR_NOMEM, "out of memory");
            }
        }
    }

    raw = sbuf_cstr(st->tok_buf);
    errno = 0;
    num_val = strtod(raw, &endptr);
    if (errno == ERANGE || endptr == raw || *endptr != '\0') {
        return json_fail(st, JSON_ERR_NUMBER, "numeric value out of range");
    }

    is_int = 0;
    int_val = 0;
    if (!has_frac && !has_exp) {
        errno = 0;
        int_val = strtol(raw, &endptr, 10);
        if (errno != ERANGE && *endptr == '\0') {
            is_int = 1;
        }
    }

    if (st->cb != NULL && st->cb->on_number != NULL) {
        if (st->cb->on_number(st->user_ctx, raw, sbuf_len(st->tok_buf),
                              num_val, int_val, is_int) != 0) {
            st->err_code = JSON_ERR_ABORTED;
            return JSON_ERR_ABORTED;
        }
    }

    return JSON_OK;
}

static int json_match_literal(json_reader *rd, const char *lit)
{
    size_t i;
    int ch;

    for (i = 0; lit[i] != '\0'; i++) {
        ch = json_get(rd);
        if (ch != (int)(unsigned char)lit[i]) {
            return -1;
        }
    }
    return 0;
}

/****************************************************************************
 * core streaming state machine
 ****************************************************************************/
static void json_transition_after_value(json_sax_state *st)
{
    if (st->depth == 0) {
        st->state = JP_DONE;
    } else if (json_stack_top_is_array(st)) {
        st->state = JP_ARR_AFTER_VAL;
    } else {
        st->state = JP_OBJ_AFTER_VAL;
    }
}

static int json_parse_value(json_sax_state *st)
{
    int ch;
    int rc;

    ch = json_peek(st->rd);
    if (ch == EOF) {
        return json_fail(st, JSON_ERR_SYNTAX, "unexpected end of input while expecting value");
    }

    if (ch == '{') {
        json_get(st->rd);
        if (json_stack_push(st, 0) != 0) {
            return json_fail(st, JSON_ERR_NOMEM, "out of memory");
        }
        if (st->cb != NULL && st->cb->on_object_start != NULL) {
            if (st->cb->on_object_start(st->user_ctx) != 0) {
                st->err_code = JSON_ERR_ABORTED;
                return JSON_ERR_ABORTED;
            }
        }
        st->state = JP_OBJ_FIRST_KEY;
        return JSON_OK;
    }

    if (ch == '[') {
        json_get(st->rd);
        if (json_stack_push(st, 1) != 0) {
            return json_fail(st, JSON_ERR_NOMEM, "out of memory");
        }
        if (st->cb != NULL && st->cb->on_array_start != NULL) {
            if (st->cb->on_array_start(st->user_ctx) != 0) {
                st->err_code = JSON_ERR_ABORTED;
                return JSON_ERR_ABORTED;
            }
        }
        st->state = JP_ARR_FIRST_VAL;
        return JSON_OK;
    }

    if (ch == '"') {
        rc = json_parse_string(st);
        if (rc != JSON_OK) {
            return rc;
        }
        if (st->cb != NULL && st->cb->on_string != NULL) {
            if (st->cb->on_string(st->user_ctx,
                                  sbuf_cstr(st->tok_buf),
                                  sbuf_len(st->tok_buf)) != 0) {
                st->err_code = JSON_ERR_ABORTED;
                return JSON_ERR_ABORTED;
            }
        }
        json_transition_after_value(st);
        return JSON_OK;
    }

    if (ch == 't') {
        if (json_match_literal(st->rd, "true") != 0) {
            return json_fail(st, JSON_ERR_SYNTAX, "invalid literal (expected 'true')");
        }
        if (st->cb != NULL && st->cb->on_bool != NULL) {
            if (st->cb->on_bool(st->user_ctx, 1) != 0) {
                st->err_code = JSON_ERR_ABORTED;
                return JSON_ERR_ABORTED;
            }
        }
        json_transition_after_value(st);
        return JSON_OK;
    }

    if (ch == 'f') {
        if (json_match_literal(st->rd, "false") != 0) {
            return json_fail(st, JSON_ERR_SYNTAX, "invalid literal (expected 'false')");
        }
        if (st->cb != NULL && st->cb->on_bool != NULL) {
            if (st->cb->on_bool(st->user_ctx, 0) != 0) {
                st->err_code = JSON_ERR_ABORTED;
                return JSON_ERR_ABORTED;
            }
        }
        json_transition_after_value(st);
        return JSON_OK;
    }

    if (ch == 'n') {
        if (json_match_literal(st->rd, "null") != 0) {
            return json_fail(st, JSON_ERR_SYNTAX, "invalid literal (expected 'null')");
        }
        if (st->cb != NULL && st->cb->on_null != NULL) {
            if (st->cb->on_null(st->user_ctx) != 0) {
                st->err_code = JSON_ERR_ABORTED;
                return JSON_ERR_ABORTED;
            }
        }
        json_transition_after_value(st);
        return JSON_OK;
    }

    if (ch == '-' || (ch >= '0' && ch <= '9')) {
        rc = json_parse_number(st);
        if (rc != JSON_OK) {
            return rc;
        }
        json_transition_after_value(st);
        return JSON_OK;
    }

    return json_fail(st, JSON_ERR_SYNTAX, "unexpected token while expecting JSON value");
}

static int json_run_sax(json_reader *rd, const json_sax_callbacks *cb,
                        void *user_ctx, int encoding)
{
    json_sax_state st;
    int ch;
    int rc;

    memset(&st, 0, sizeof(json_sax_state));
    st.rd = rd;
    st.cb = cb;
    st.user_ctx = user_ctx;
    st.encoding = encoding;
    st.state = JP_VALUE;
    st.stack_words = st.stack_inline;
    st.stack_cap_bits = JSON_STACK_WORDS * 32;
    st.depth = 0;

    if (encoding != JSON_ENC_AUTO &&
        encoding != JSON_ENC_UTF8 &&
        encoding != JSON_ENC_ANSI) {
        return json_fail(&st, JSON_ERR_INVALID, "invalid character encoding mode");
    }

    st.tok_buf = sbuf_init(0);
    if (st.tok_buf == NULL) {
        return json_fail(&st, JSON_ERR_NOMEM, "out of memory");
    }

    rc = JSON_OK;
    while (rc == JSON_OK) {
        json_skip_ws(rd);
        if (rd->io_err) {
            rc = json_fail(&st, JSON_ERR_IO, "I/O error reading JSON stream");
            break;
        }

        ch = json_peek(rd);

        switch (st.state) {
            case JP_VALUE:
                rc = json_parse_value(&st);
                break;

            case JP_OBJ_FIRST_KEY:
                if (ch == '}') {
                    json_get(rd);
                    st.depth--;
                    if (cb != NULL && cb->on_object_end != NULL) {
                        if (cb->on_object_end(user_ctx) != 0) {
                            st.err_code = JSON_ERR_ABORTED;
                            rc = JSON_ERR_ABORTED;
                            break;
                        }
                    }
                    json_transition_after_value(&st);
                } else if (ch == '"') {
                    rc = json_parse_string(&st);
                    if (rc == JSON_OK) {
                        if (cb != NULL && cb->on_key != NULL) {
                            if (cb->on_key(user_ctx,
                                           sbuf_cstr(st.tok_buf),
                                           sbuf_len(st.tok_buf)) != 0) {
                                st.err_code = JSON_ERR_ABORTED;
                                rc = JSON_ERR_ABORTED;
                                break;
                            }
                        }
                        st.state = JP_OBJ_COLON;
                    }
                } else {
                    rc = json_fail(&st, JSON_ERR_SYNTAX, "expected object key string or '}'");
                }
                break;

            case JP_OBJ_KEY:
                if (ch == '"') {
                    rc = json_parse_string(&st);
                    if (rc == JSON_OK) {
                        if (cb != NULL && cb->on_key != NULL) {
                            if (cb->on_key(user_ctx,
                                           sbuf_cstr(st.tok_buf),
                                           sbuf_len(st.tok_buf)) != 0) {
                                st.err_code = JSON_ERR_ABORTED;
                                rc = JSON_ERR_ABORTED;
                                break;
                            }
                        }
                        st.state = JP_OBJ_COLON;
                    }
                } else {
                    rc = json_fail(&st, JSON_ERR_SYNTAX, "expected object key string after ','");
                }
                break;

            case JP_OBJ_COLON:
                if (ch == ':') {
                    json_get(rd);
                    st.state = JP_VALUE;
                } else {
                    rc = json_fail(&st, JSON_ERR_SYNTAX, "expected ':' after object key");
                }
                break;

            case JP_OBJ_AFTER_VAL:
                if (ch == ',') {
                    json_get(rd);
                    st.state = JP_OBJ_KEY;
                } else if (ch == '}') {
                    json_get(rd);
                    st.depth--;
                    if (cb != NULL && cb->on_object_end != NULL) {
                        if (cb->on_object_end(user_ctx) != 0) {
                            st.err_code = JSON_ERR_ABORTED;
                            rc = JSON_ERR_ABORTED;
                            break;
                        }
                    }
                    json_transition_after_value(&st);
                } else {
                    rc = json_fail(&st, JSON_ERR_SYNTAX, "expected ',' or '}' in object");
                }
                break;

            case JP_ARR_FIRST_VAL:
                if (ch == ']') {
                    json_get(rd);
                    st.depth--;
                    if (cb != NULL && cb->on_array_end != NULL) {
                        if (cb->on_array_end(user_ctx) != 0) {
                            st.err_code = JSON_ERR_ABORTED;
                            rc = JSON_ERR_ABORTED;
                            break;
                        }
                    }
                    json_transition_after_value(&st);
                } else {
                    rc = json_parse_value(&st);
                }
                break;

            case JP_ARR_AFTER_VAL:
                if (ch == ',') {
                    json_get(rd);
                    st.state = JP_VALUE;
                } else if (ch == ']') {
                    json_get(rd);
                    st.depth--;
                    if (cb != NULL && cb->on_array_end != NULL) {
                        if (cb->on_array_end(user_ctx) != 0) {
                            st.err_code = JSON_ERR_ABORTED;
                            rc = JSON_ERR_ABORTED;
                            break;
                        }
                    }
                    json_transition_after_value(&st);
                } else {
                    rc = json_fail(&st, JSON_ERR_SYNTAX, "expected ',' or ']' in array");
                }
                break;

            case JP_DONE:
                if (ch == EOF) {
                    goto done;
                }
                rc = json_fail(&st, JSON_ERR_SYNTAX, "unexpected trailing content after root JSON value");
                break;
        }
    }

done:
    if (st.stack_words != st.stack_inline) {
        g_dg_alloc.free_fn(st.stack_words);
    }
    sbuf_kill(st.tok_buf);
    return rc;
}

/****************************************************************************
 * public SAX entry points
 ****************************************************************************/

/**
 * @brief Parse a JSON memory buffer using the streaming SAX engine.
 *
 * @param src      Pointer to the JSON byte buffer.
 * @param len      Length of @p src in bytes.
 * @param cb       Optional table of SAX event callbacks.
 * @param user_ctx Opaque user pointer forwarded to every SAX callback.
 * @param encoding Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @return `JSON_OK` on success, or a negative `JSON_ERR_*` code on failure.
 */
int json_sax_parse_str(const char *src, size_t len,
                       const json_sax_callbacks *cb, void *user_ctx,
                       int encoding)
{
    json_reader rd;

    if (src == NULL) {
        return JSON_ERR_INVALID;
    }

    json_reader_init_mem(&rd, src, len);
    return json_run_sax(&rd, cb, user_ctx, encoding);
}

/**
 * @brief Parse a JSON input stream (`FILE *`) using the streaming SAX engine.
 *
 * @param fp       Open readable binary stream positioned at the start of JSON data.
 * @param cb       Optional table of SAX event callbacks.
 * @param user_ctx Opaque user pointer forwarded to every SAX callback.
 * @param encoding Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @return `JSON_OK` on success, or a negative `JSON_ERR_*` code on failure.
 */
int json_sax_parse_stream(FILE *fp,
                          const json_sax_callbacks *cb, void *user_ctx,
                          int encoding)
{
    json_reader rd;

    if (fp == NULL) {
        return JSON_ERR_INVALID;
    }

    json_reader_init_file(&rd, fp);
    if (rd.io_err) {
        return JSON_ERR_IO;
    }
    return json_run_sax(&rd, cb, user_ctx, encoding);
}

/**
 * @brief Open and parse a JSON file on disk using the streaming SAX engine.
 *
 * @param filename  Narrow multibyte file path (checked first if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param cb        Optional table of SAX event callbacks.
 * @param user_ctx  Opaque user pointer forwarded to every SAX callback.
 * @param encoding  Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @return `JSON_OK` on success, or a negative `JSON_ERR_*` code on failure.
 */
int json_sax_parse_file(const char *filename, const wchar_t *wfilename,
                        const json_sax_callbacks *cb, void *user_ctx,
                        int encoding)
{
    FILE *fp;
    int rc;

    if (filename == NULL && wfilename == NULL) {
        return JSON_ERR_INVALID;
    }

    fp = json_open_file(filename, wfilename, "rb", L"rb");
    if (fp == NULL) {
        return JSON_ERR_IO;
    }

    rc = json_sax_parse_stream(fp, cb, user_ctx, encoding);
    fclose(fp);
    return rc;
}

/****************************************************************************
 * DOM builder implemented on top of the SAX engine (using dom + sbuf)
 ****************************************************************************/
typedef struct json_dom_ctx {
    dom_tree *tree;
    json_node *curr_parent;
    sbuf *pending_key;
    json_error *err;
    int alloc_failed;
} json_dom_ctx;

static json_node *json_dom_attach_new(json_dom_ctx *dc, json_type type)
{
    json_node *node;

    node = (json_node *)dom_newnode(sizeof(json_node));
    if (node == NULL) {
        dc->alloc_failed = 1;
        return NULL;
    }

    memset(node, 0, sizeof(json_node));
    node->type = type;
    node->key = dc->pending_key;
    dc->pending_key = NULL;

    if (dom_append_child(dc->tree, dc->curr_parent, node) == NULL) {
        if (node->key != NULL) {
            sbuf_kill(node->key);
        }
        dom_freenode(node);
        dc->alloc_failed = 1;
        return NULL;
    }

    return node;
}

static int dom_cb_object_start(void *ctx)
{
    json_dom_ctx *dc = (json_dom_ctx *)ctx;
    json_node *node = json_dom_attach_new(dc, JSON_OBJECT);
    if (node == NULL) {
        return -1;
    }
    dc->curr_parent = node;
    return 0;
}

static int dom_cb_object_end(void *ctx)
{
    json_dom_ctx *dc = (json_dom_ctx *)ctx;
    if (dc->curr_parent != NULL) {
        dc->curr_parent = (json_node *)dom_parent(dc->curr_parent);
    }
    return 0;
}

static int dom_cb_array_start(void *ctx)
{
    json_dom_ctx *dc = (json_dom_ctx *)ctx;
    json_node *node = json_dom_attach_new(dc, JSON_ARRAY);
    if (node == NULL) {
        return -1;
    }
    dc->curr_parent = node;
    return 0;
}

static int dom_cb_array_end(void *ctx)
{
    json_dom_ctx *dc = (json_dom_ctx *)ctx;
    if (dc->curr_parent != NULL) {
        dc->curr_parent = (json_node *)dom_parent(dc->curr_parent);
    }
    return 0;
}

static int dom_cb_key(void *ctx, const char *key, size_t len)
{
    json_dom_ctx *dc = (json_dom_ctx *)ctx;
    if (dc->pending_key != NULL) {
        sbuf_kill(dc->pending_key);
    }
    dc->pending_key = sbuf_from_mem(key, len);
    if (dc->pending_key == NULL) {
        dc->alloc_failed = 1;
        return -1;
    }
    return 0;
}

static int dom_cb_string(void *ctx, const char *val, size_t len)
{
    json_dom_ctx *dc = (json_dom_ctx *)ctx;
    json_node *node = json_dom_attach_new(dc, JSON_STRING);
    if (node == NULL) {
        return -1;
    }
    node->str_val = sbuf_from_mem(val, len);
    if (node->str_val == NULL) {
        dc->alloc_failed = 1;
        return -1;
    }
    return 0;
}

static int dom_cb_number(void *ctx, const char *raw, size_t len,
                         double num_val, long int_val, int is_int)
{
    json_dom_ctx *dc = (json_dom_ctx *)ctx;
    json_node *node = json_dom_attach_new(dc, JSON_NUMBER);
    (void)raw;
    (void)len;
    if (node == NULL) {
        return -1;
    }
    node->num_val = num_val;
    node->int_val = int_val;
    node->is_int = is_int;
    return 0;
}

static int dom_cb_bool(void *ctx, int val)
{
    json_dom_ctx *dc = (json_dom_ctx *)ctx;
    json_node *node = json_dom_attach_new(dc, JSON_BOOL);
    if (node == NULL) {
        return -1;
    }
    node->bool_val = val ? 1 : 0;
    return 0;
}

static int dom_cb_null(void *ctx)
{
    json_dom_ctx *dc = (json_dom_ctx *)ctx;
    return (json_dom_attach_new(dc, JSON_NULL) != NULL) ? 0 : -1;
}

static void dom_cb_error(void *ctx, int err_code, size_t line, size_t col,
                         const char *msg)
{
    json_dom_ctx *dc = (json_dom_ctx *)ctx;
    if (dc->err != NULL) {
        dc->err->code = err_code;
        dc->err->line = line;
        dc->err->col = col;
        strncpy(dc->err->msg, msg, sizeof(dc->err->msg) - 1);
        dc->err->msg[sizeof(dc->err->msg) - 1] = '\0';
    }
}

static void json_init_dom_callbacks(json_sax_callbacks *cb)
{
    cb->on_object_start = dom_cb_object_start;
    cb->on_object_end   = dom_cb_object_end;
    cb->on_array_start  = dom_cb_array_start;
    cb->on_array_end    = dom_cb_array_end;
    cb->on_key          = dom_cb_key;
    cb->on_string       = dom_cb_string;
    cb->on_number       = dom_cb_number;
    cb->on_bool         = dom_cb_bool;
    cb->on_null         = dom_cb_null;
    cb->on_error        = dom_cb_error;
}

static dom_tree *json_finish_dom_parse(json_dom_ctx *dc, int sax_rc)
{
    if (dc->pending_key != NULL) {
        sbuf_kill(dc->pending_key);
        dc->pending_key = NULL;
    }

    if (sax_rc != JSON_OK) {
        if (dc->alloc_failed && dc->err != NULL) {
            dc->err->code = JSON_ERR_NOMEM;
            strncpy(dc->err->msg, "out of memory allocating DOM node",
                    sizeof(dc->err->msg) - 1);
            dc->err->msg[sizeof(dc->err->msg) - 1] = '\0';
        }
        json_kill(dc->tree);
        return NULL;
    }

    if (dc->err != NULL) {
        dc->err->code = JSON_OK;
        dc->err->line = 0;
        dc->err->col = 0;
        dc->err->msg[0] = '\0';
    }

    return dc->tree;
}

/**
 * @brief Parse a JSON memory buffer into a hierarchical @c dom_tree of @c json_node items.
 *
 * @param src      Pointer to the JSON byte buffer.
 * @param len      Length of @p src in bytes.
 * @param encoding Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @param err      Optional diagnostic structure receiving error details on failure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree *json_parse_str(const char *src, size_t len, int encoding, json_error *err)
{
    json_sax_callbacks cb;
    json_dom_ctx dc;
    int rc;

    memset(&dc, 0, sizeof(json_dom_ctx));
    dc.err = err;
    dc.tree = dom_init();
    if (dc.tree == NULL) {
        if (err != NULL) {
            err->code = JSON_ERR_NOMEM;
            err->line = 0;
            err->col = 0;
            strncpy(err->msg, "out of memory initializing DOM tree",
                    sizeof(err->msg) - 1);
            err->msg[sizeof(err->msg) - 1] = '\0';
        }
        return NULL;
    }

    json_init_dom_callbacks(&cb);
    rc = json_sax_parse_str(src, len, &cb, &dc, encoding);
    return json_finish_dom_parse(&dc, rc);
}

/**
 * @brief Parse a JSON `FILE *` stream into a hierarchical @c dom_tree of @c json_node items.
 *
 * @param fp       Open readable binary stream positioned at the start of JSON data.
 * @param encoding Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @param err      Optional diagnostic structure receiving error details on failure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree *json_parse_stream(FILE *fp, int encoding, json_error *err)
{
    json_sax_callbacks cb;
    json_dom_ctx dc;
    int rc;

    memset(&dc, 0, sizeof(json_dom_ctx));
    dc.err = err;
    dc.tree = dom_init();
    if (dc.tree == NULL) {
        if (err != NULL) {
            err->code = JSON_ERR_NOMEM;
            err->line = 0;
            err->col = 0;
            strncpy(err->msg, "out of memory initializing DOM tree",
                    sizeof(err->msg) - 1);
            err->msg[sizeof(err->msg) - 1] = '\0';
        }
        return NULL;
    }

    json_init_dom_callbacks(&cb);
    rc = json_sax_parse_stream(fp, &cb, &dc, encoding);
    return json_finish_dom_parse(&dc, rc);
}

/**
 * @brief Open and parse a JSON file on disk into a hierarchical @c dom_tree of @c json_node items.
 *
 * @param filename  Narrow multibyte file path (checked first if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param encoding  Input character encoding mode (`JSON_ENC_AUTO`, `JSON_ENC_UTF8`, or `JSON_ENC_ANSI`).
 * @param err       Optional diagnostic structure receiving error details on failure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree *json_parse_file(const char *filename, const wchar_t *wfilename,
                          int encoding, json_error *err)
{
    FILE *fp;
    dom_tree *doc;

    if (filename == NULL && wfilename == NULL) {
        if (err != NULL) {
            err->code = JSON_ERR_INVALID;
            err->line = 0;
            err->col = 0;
            strncpy(err->msg, "NULL filename", sizeof(err->msg) - 1);
            err->msg[sizeof(err->msg) - 1] = '\0';
        }
        return NULL;
    }

    fp = json_open_file(filename, wfilename, "rb", L"rb");
    if (fp == NULL) {
        if (err != NULL) {
            err->code = JSON_ERR_IO;
            err->line = 0;
            err->col = 0;
            strncpy(err->msg, "failed to open JSON file", sizeof(err->msg) - 1);
            err->msg[sizeof(err->msg) - 1] = '\0';
        }
        return NULL;
    }

    doc = json_parse_stream(fp, encoding, err);
    fclose(fp);
    return doc;
}

/****************************************************************************
 * DOM node destructor and tree cleanup
 ****************************************************************************/

/**
 * @brief Destroy a single @c json_node payload and any owned @c sbuf strings.
 *
 * @param ptr Pointer to a @c json_node instance (NULL-safe).
 */
void json_freenode(void *ptr)
{
    json_node *jn = (json_node *)ptr;

    if (jn != NULL) {
        if (jn->key != NULL) {
            sbuf_kill(jn->key);
            jn->key = NULL;
        }
        if (jn->type == JSON_STRING && jn->str_val != NULL) {
            sbuf_kill(jn->str_val);
            jn->str_val = NULL;
        }
        dom_freenode(jn);
    }
}

void json_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    json_freenode(ptr);
}

/**
 * @brief Destroy an entire JSON @c dom_tree and all contained @c json_node payloads.
 *
 * @param doc Target DOM tree to destroy (NULL-safe).
 */
void json_kill(dom_tree *doc)
{
    if (doc != NULL) {
        dom_kill(doc, json_freenode_cb, NULL);
    }
}

/****************************************************************************
 * DOM query and inspection helpers
 ****************************************************************************/

/**
 * @brief Retrieve the root @c json_node of a parsed JSON DOM tree.
 *
 * @param doc Source JSON DOM tree.
 * @return Root @c json_node pointer, or NULL if @p doc is NULL or empty.
 */
json_node *json_root(const dom_tree *doc)
{
    return (doc != NULL) ? (json_node *)dom_root(doc) : NULL;
}

static int json_match_key_pred(const void *node, const void *ctx)
{
    const json_node *jn = (const json_node *)node;
    const char *target_key = (const char *)ctx;

    if (jn == NULL || jn->key == NULL || target_key == NULL) {
        return 0;
    }
    return (sbuf_cmp_cstr(jn->key, target_key) == 0) ? 1 : 0;
}

/**
 * @brief Look up a direct child member by key inside a `JSON_OBJECT` node.
 *
 * @param obj Object node (`obj->type == JSON_OBJECT`).
 * @param key NUL-terminated UTF-8 member key to search for.
 * @return Matching child @c json_node, or NULL if not found or invalid.
 */
json_node *json_object_get(const json_node *obj, const char *key)
{
    if (obj == NULL || obj->type != JSON_OBJECT || key == NULL) {
        return NULL;
    }
    return (json_node *)dom_find_child(obj, json_match_key_pred, key);
}

/**
 * @brief Retrieve the element at zero-based @p index inside a `JSON_ARRAY` node.
 *
 * @param arr   Array node (`arr->type == JSON_ARRAY`).
 * @param index Zero-based element index.
 * @return Child @c json_node at @p index, or NULL if out of bounds or invalid.
 */
json_node *json_array_get(const json_node *arr, size_t index)
{
    dom_iter it;
    json_node *child;
    size_t i;

    if (arr == NULL || arr->type != JSON_ARRAY) {
        return NULL;
    }

    i = 0;
    dom_iter_children(&it, arr);
    while ((child = (json_node *)dom_iter_next(&it)) != NULL) {
        if (i == index) {
            return child;
        }
        i++;
    }

    return NULL;
}

/**
 * @brief Extract the NUL-terminated string from a `JSON_STRING` node.
 *
 * @param node     Target node.
 * @param fallback Value returned if @p node is NULL or not `JSON_STRING`.
 * @return Pointer to the node's string buffer, or @p fallback.
 */
const char *json_get_cstr(const json_node *node, const char *fallback)
{
    if (node == NULL || node->type != JSON_STRING || node->str_val == NULL) {
        return fallback;
    }
    return sbuf_cstr(node->str_val);
}

/**
 * @brief Extract the floating-point value from a `JSON_NUMBER` node.
 *
 * @param node     Target node.
 * @param fallback Value returned if @p node is NULL or not `JSON_NUMBER`.
 * @return Numeric @c double value, or @p fallback.
 */
double json_get_num(const json_node *node, double fallback)
{
    if (node == NULL || node->type != JSON_NUMBER) {
        return fallback;
    }
    return node->num_val;
}

/**
 * @brief Extract a signed @c long integer value from a `JSON_NUMBER` node.
 *
 * @param node     Target node.
 * @param fallback Value returned if @p node is NULL, not `JSON_NUMBER`, or out of range.
 * @return Signed @c long value, or @p fallback.
 */
long json_get_int(const json_node *node, long fallback)
{
    if (node == NULL || node->type != JSON_NUMBER) {
        return fallback;
    }
    if (node->is_int) {
        return node->int_val;
    }
    if (node->num_val > (double)LONG_MAX || node->num_val < (double)LONG_MIN) {
        return fallback;
    }
    return (long)node->num_val;
}

/**
 * @brief Extract the boolean flag from a `JSON_BOOL` node.
 *
 * @param node     Target node.
 * @param fallback Value returned if @p node is NULL or not `JSON_BOOL`.
 * @return `1` for true, `0` for false, or @p fallback if not `JSON_BOOL`.
 */
int json_get_bool(const json_node *node, int fallback)
{
    if (node == NULL || node->type != JSON_BOOL) {
        return fallback;
    }
    return node->bool_val;
}

/****************************************************************************
 * DOM serialization and directory-style tree dump
 ****************************************************************************/
static int json_escape_sbuf(sbuf *out, const sbuf *src)
{
    const char *p;
    size_t len;
    size_t i;
    unsigned char ch;
    char hex[7];
    const char *digits = "0123456789abcdef";

    if (src == NULL) {
        return sbuf_append_cstr(out, "\"\"");
    }

    if (sbuf_append_char(out, '"') != 0) {
        return -1;
    }

    p = sbuf_cstr(src);
    len = sbuf_len(src);

    for (i = 0; i < len; i++) {
        ch = (unsigned char)p[i];
        switch (ch) {
            case '"':  if (sbuf_append_cstr(out, "\\\"") != 0) return -1; break;
            case '\\': if (sbuf_append_cstr(out, "\\\\") != 0) return -1; break;
            case '\b': if (sbuf_append_cstr(out, "\\b") != 0) return -1; break;
            case '\f': if (sbuf_append_cstr(out, "\\f") != 0) return -1; break;
            case '\n': if (sbuf_append_cstr(out, "\\n") != 0) return -1; break;
            case '\r': if (sbuf_append_cstr(out, "\\r") != 0) return -1; break;
            case '\t': if (sbuf_append_cstr(out, "\\t") != 0) return -1; break;
            default:
                if (ch < 0x20) {
                    hex[0] = '\\';
                    hex[1] = 'u';
                    hex[2] = '0';
                    hex[3] = '0';
                    hex[4] = digits[(ch >> 4) & 0x0F];
                    hex[5] = digits[ch & 0x0F];
                    hex[6] = '\0';
                    if (sbuf_append_mem(out, hex, 6) != 0) {
                        return -1;
                    }
                } else {
                    if (sbuf_append_char(out, (char)ch) != 0) {
                        return -1;
                    }
                }
                break;
        }
    }

    return sbuf_append_char(out, '"');
}

static int json_append_indent(sbuf *out, size_t depth)
{
    size_t i;
    for (i = 0; i < depth; i++) {
        if (sbuf_append_cstr(out, "  ") != 0) {
            return -1;
        }
    }
    return 0;
}

static int json_serialize_node(const json_node *node, sbuf *out,
                               int pretty, size_t depth)
{
    const json_node *child;
    char num_buf[64];

    if (node == NULL) {
        return sbuf_append_cstr(out, "null");
    }

    switch (node->type) {
        case JSON_OBJECT:
            if (sbuf_append_char(out, '{') != 0) {
                return -1;
            }
            child = (const json_node *)dom_first_child(node);
            if (child != NULL) {
                if (pretty && sbuf_append_char(out, '\n') != 0) {
                    return -1;
                }
                while (child != NULL) {
                    if (pretty && json_append_indent(out, depth + 1) != 0) {
                        return -1;
                    }
                    if (child->key != NULL) {
                        if (json_escape_sbuf(out, child->key) != 0) {
                            return -1;
                        }
                    } else {
                        if (sbuf_append_cstr(out, "\"\"") != 0) {
                            return -1;
                        }
                    }
                    if (sbuf_append_cstr(out, pretty ? ": " : ":") != 0) {
                        return -1;
                    }
                    if (json_serialize_node(child, out, pretty, depth + 1) != 0) {
                        return -1;
                    }
                    child = (const json_node *)dom_next_sibling(child);
                    if (child != NULL && sbuf_append_char(out, ',') != 0) {
                        return -1;
                    }
                    if (pretty && sbuf_append_char(out, '\n') != 0) {
                        return -1;
                    }
                }
                if (pretty && json_append_indent(out, depth) != 0) {
                    return -1;
                }
            }
            return sbuf_append_char(out, '}');

        case JSON_ARRAY:
            if (sbuf_append_char(out, '[') != 0) {
                return -1;
            }
            child = (const json_node *)dom_first_child(node);
            if (child != NULL) {
                if (pretty && sbuf_append_char(out, '\n') != 0) {
                    return -1;
                }
                while (child != NULL) {
                    if (pretty && json_append_indent(out, depth + 1) != 0) {
                        return -1;
                    }
                    if (json_serialize_node(child, out, pretty, depth + 1) != 0) {
                        return -1;
                    }
                    child = (const json_node *)dom_next_sibling(child);
                    if (child != NULL && sbuf_append_char(out, ',') != 0) {
                        return -1;
                    }
                    if (pretty && sbuf_append_char(out, '\n') != 0) {
                        return -1;
                    }
                }
                if (pretty && json_append_indent(out, depth) != 0) {
                    return -1;
                }
            }
            return sbuf_append_char(out, ']');

        case JSON_STRING:
            return json_escape_sbuf(out, node->str_val);

        case JSON_NUMBER:
            if (node->is_int) {
                return sbuf_append_int(out, node->int_val);
            }
            sprintf(num_buf, "%.15g", node->num_val);
            return sbuf_append_cstr(out, num_buf);

        case JSON_BOOL:
            return sbuf_append_cstr(out, node->bool_val ? "true" : "false");

        case JSON_NULL:
            return sbuf_append_cstr(out, "null");
    }

    return -1;
}

/**
 * @brief Serialize a JSON DOM tree into an @c sbuf string buffer.
 *
 * @param doc    Source JSON DOM tree.
 * @param out    Destination @c sbuf buffer (appended to).
 * @param pretty Non-zero for 2-space indented formatting, zero for compact output.
 * @return `JSON_OK` on success, `JSON_ERR_INVALID` on NULL arguments, or `JSON_ERR_NOMEM`.
 */
int json_to_sbuf(const dom_tree *doc, sbuf *out, int pretty)
{
    if (doc == NULL || out == NULL) {
        return JSON_ERR_INVALID;
    }

    if (json_serialize_node(json_root(doc), out, pretty, 0) != 0) {
        return JSON_ERR_NOMEM;
    }

    return JSON_OK;
}

/**
 * @brief Serialize a JSON DOM tree directly to a `FILE *` stream.
 *
 * @param doc    Source JSON DOM tree.
 * @param fp     Open writable stream.
 * @param pretty Non-zero for 2-space indented formatting, zero for compact output.
 * @return `JSON_OK` on success, or a negative `JSON_ERR_*` code on failure.
 */
int json_dump(const dom_tree *doc, FILE *fp, int pretty)
{
    sbuf *tmp;
    size_t len;
    size_t written;

    if (doc == NULL || fp == NULL) {
        return JSON_ERR_INVALID;
    }

    tmp = sbuf_init(256);
    if (tmp == NULL) {
        return JSON_ERR_NOMEM;
    }

    if (json_to_sbuf(doc, tmp, pretty) != JSON_OK) {
        sbuf_kill(tmp);
        return JSON_ERR_NOMEM;
    }

    len = sbuf_len(tmp);
    written = fwrite(sbuf_cstr(tmp), 1, len, fp);
    sbuf_kill(tmp);

    if (written != len) {
        return JSON_ERR_IO;
    }

    if (pretty) {
        if (fputc('\n', fp) == EOF) {
            return JSON_ERR_IO;
        }
    }

    return JSON_OK;
}

static void json_print_dom_node(FILE *fp, const void *ptr, void *user_ctx)
{
    const json_node *jn = (const json_node *)ptr;

    (void)user_ctx;

    if (jn == NULL) {
        return;
    }

    if (jn->key != NULL) {
        fprintf(fp, "\"%s\": ", sbuf_cstr(jn->key));
    }

    switch (jn->type) {
        case JSON_OBJECT:
            fprintf(fp, "{object}");
            break;
        case JSON_ARRAY:
            fprintf(fp, "[array]");
            break;
        case JSON_STRING:
            fprintf(fp, "\"%s\"", jn->str_val != NULL ? sbuf_cstr(jn->str_val) : "");
            break;
        case JSON_NUMBER:
            if (jn->is_int) {
                fprintf(fp, "%ld", jn->int_val);
            } else {
                fprintf(fp, "%.15g", jn->num_val);
            }
            break;
        case JSON_BOOL:
            fprintf(fp, "%s", jn->bool_val ? "true" : "false");
            break;
        case JSON_NULL:
            fprintf(fp, "null");
            break;
    }
}

/**
 * @brief Print a human-readable hierarchical structure dump of a JSON DOM tree.
 *
 * @param doc Source JSON DOM tree (NULL-safe).
 * @param fp  Open writable stream (NULL-safe).
 */
void json_dump_tree(const dom_tree *doc, FILE *fp)
{
    if (doc != NULL && fp != NULL) {
        dom_dump(doc, fp, json_print_dom_node, NULL);
    }
}

/**
 * @brief Serialize a JSON DOM tree and write it to a file on disk.
 *
 * @param doc    Source JSON DOM tree.
 * @param astr   Narrow multibyte destination path (checked first if non-NULL).
 * @param wstr   Wide-character destination path used on Windows when @p astr is NULL.
 * @param pretty Non-zero for 2-space indented formatting, zero for compact output.
 * @return `JSON_OK` on success, or a negative `JSON_ERR_*` code on failure.
 */
int json_dump_tofile(const dom_tree *doc, const char *astr,
                     const wchar_t *wstr, int pretty)
{
    FILE *fp;
    int rc;

    if (doc == NULL || (astr == NULL && wstr == NULL)) {
        return JSON_ERR_INVALID;
    }

    fp = json_open_file(astr, wstr, "wb", L"wb");
    if (fp == NULL) {
        return JSON_ERR_IO;
    }

    rc = json_dump(doc, fp, pretty);
    if (fclose(fp) != 0 && rc == JSON_OK) {
        rc = JSON_ERR_IO;
    }
    return rc;
}