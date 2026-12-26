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
 * @file xml.c
 * @brief ANSI & UTF-8 streaming (SAX) and hierarchical (DOM) XML parser implementation.
 */

#include "libdglib.h"

#define XML_STREAM_CHUNK  4096
#define XML_INIT_TAG_CAP  64

/* Character classification bitmasks for g_xml_ctype[256] */
#define XML_CT_SPACE      0x01  /* ' ', '\t', '\n', '\r' */
#define XML_CT_NAME_START 0x02  /* [A-Za-z_:] or >= 0x80 */
#define XML_CT_NAME_CHAR  0x04  /* XML_CT_NAME_START | [0-9.-] */
#define XML_CT_TEXT_SAFE  0x08  /* ASCII 0x01..0x7F except '<', '&', ']', '\n', '\r' */
#define XML_CT_ATTR_SAFE  0x10  /* ASCII 0x01..0x7F except '"', '\'', '<', '&', '\t', '\n', '\r' */
#define XML_CT_ASCII_NAME 0x20  /* ASCII-only name char: [A-Za-z0-9_.:-] */

/* Shorthand combinations for the 256-entry classification table */
#define XC_S  XML_CT_SPACE
#define XC_T  XML_CT_TEXT_SAFE
#define XC_A  XML_CT_ATTR_SAFE
#define XC_B  (XML_CT_TEXT_SAFE | XML_CT_ATTR_SAFE)
#define XC_C  (XML_CT_NAME_CHAR | XML_CT_ASCII_NAME)
#define XC_N  (XML_CT_NAME_START | XML_CT_NAME_CHAR | XML_CT_ASCII_NAME)
#define XC_HI (XML_CT_NAME_START | XML_CT_NAME_CHAR)

static const unsigned char g_xml_ctype[256] = {
    /* 0x00..0x0F */
    0,         XC_B,      XC_B,      XC_B,      XC_B,      XC_B,      XC_B,      XC_B,
    XC_B,      XC_S|XC_T, XC_S,      XC_B,      XC_B,      XC_S,      XC_B,      XC_B,
    /* 0x10..0x1F */
    XC_B,      XC_B,      XC_B,      XC_B,      XC_B,      XC_B,      XC_B,      XC_B,
    XC_B,      XC_B,      XC_B,      XC_B,      XC_B,      XC_B,      XC_B,      XC_B,
    /* 0x20..0x2F: ' ' ! " # $ % & ' ( ) * + , - . / */
    XC_S|XC_B, XC_B,      XC_T,      XC_B,      XC_B,      XC_B,      0,         XC_T,
    XC_B,      XC_B,      XC_B,      XC_B,      XC_B,      XC_C|XC_B, XC_C|XC_B, XC_B,
    /* 0x30..0x3F: 0-9 : ; < = > ? */
    XC_C|XC_B, XC_C|XC_B, XC_C|XC_B, XC_C|XC_B, XC_C|XC_B, XC_C|XC_B, XC_C|XC_B, XC_C|XC_B,
    XC_C|XC_B, XC_C|XC_B, XC_N|XC_B, XC_B,      0,         XC_B,      XC_B,      XC_B,
    /* 0x40..0x4F: @ A-O */
    XC_B,      XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B,
    XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B,
    /* 0x50..0x5F: P-Z [ \ ] ^ _ */
    XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B,
    XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_B,      XC_B,      XC_A,      XC_B,      XC_N|XC_B,
    /* 0x60..0x6F: ` a-o */
    XC_B,      XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B,
    XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B,
    /* 0x70..0x7F: p-z { | } ~ DEL */
    XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_N|XC_B,
    XC_N|XC_B, XC_N|XC_B, XC_N|XC_B, XC_B,      XC_B,      XC_B,      XC_B,      XC_B,
    /* 0x80..0xFF: high-bit UTF-8 / ANSI bytes */
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI,
    XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI, XC_HI
};

#undef XC_S
#undef XC_T
#undef XC_A
#undef XC_B
#undef XC_C
#undef XC_N
#undef XC_HI

/* Windows-1252 mapping for 0x80..0x9F when transcoding ANSI input to UTF-8 */
static const unsigned int g_xml_cp1252_table[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178
};

/* streaming byte reader (supports memory buffer or FILE *) */
typedef struct xml_reader {
    FILE *fp;
    const unsigned char *mem;
    size_t mem_len;
    size_t mem_pos;
    unsigned char buf[XML_STREAM_CHUNK];
    size_t buf_len;
    size_t buf_pos;
    size_t line;
    size_t col;
    int eof;
    int io_err;
    unsigned char unget[8];
    int unget_len;
} xml_reader;

/* streaming SAX parser state */
typedef struct xml_sax_state {
    xml_reader *rd;
    const xml_sax_callbacks *cb;
    void *user_ctx;
    int encoding;
    int options;

    sbuf *name_buf;
    sbuf *val_buf;
    sbuf *text_buf;

    /* pool-backed tag name stack for matching </tag> without per-tag malloc */
    sbuf *tag_names;
    size_t tag_offsets_inline[XML_INIT_TAG_CAP];
    size_t *tag_offsets;
    size_t tag_cap;
    size_t tag_depth;
    int saw_root;

    int err_code;
} xml_sax_state;

static int xml_reader_fill(xml_reader *rd)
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


static int xml_peek(xml_reader *rd)
{
    if (rd->unget_len > 0) {
        return (int)rd->unget[rd->unget_len - 1];
    }
    /* existing peek logic */
   if (rd->fp == NULL) {
        if (rd->mem_pos >= rd->mem_len) {
            rd->eof = 1;
            return EOF;
        }
        return (int)rd->mem[rd->mem_pos];
    }

    if (rd->buf_pos >= rd->buf_len) {
        if (!xml_reader_fill(rd)) {
            return EOF;
        }
    }
    return (int)rd->buf[rd->buf_pos];
}

static int xml_get(xml_reader *rd)
{
    int ch = xml_peek(rd);
    if (ch == EOF) return EOF;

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

static void xml_unget(xml_reader *rd, int ch)
{
    if (ch == EOF || rd->unget_len >= (int)sizeof(rd->unget)) return;
    rd->unget[rd->unget_len++] = (unsigned char)ch;
    if (ch == '\n') {
        if (rd->line > 1) rd->line--;
    } else if (rd->col > 1) {
        rd->col--;
    }
    rd->eof = 0;
}

/****************************************************************************
 * UTF-8, ANSI, and XML character classification helpers
 ****************************************************************************/
static int xml_append_codepoint_utf8(sbuf *out, unsigned long cp)
{
    unsigned char seq[4];

    if (cp == 0UL || cp > 0x10FFFFUL) {
        return -1;
    }
    if (cp >= 0xD800UL && cp <= 0xDFFFUL) {
        return -1;
    }
    if (cp <= 0x7FUL) {
        return sbuf_append_char(out, (char)cp);
    }
    if (cp <= 0x7FFUL) {
        seq[0] = (unsigned char)(0xC0UL | (cp >> 6));
        seq[1] = (unsigned char)(0x80UL | (cp & 0x3FUL));
        return sbuf_append_mem(out, seq, 2);
    }
    if (cp <= 0xFFFFUL) {
        seq[0] = (unsigned char)(0xE0UL | (cp >> 12));
        seq[1] = (unsigned char)(0x80UL | ((cp >> 6) & 0x3FUL));
        seq[2] = (unsigned char)(0x80UL | (cp & 0x3FUL));
        return sbuf_append_mem(out, seq, 3);
    }

    seq[0] = (unsigned char)(0xF0UL | (cp >> 18));
    seq[1] = (unsigned char)(0x80UL | ((cp >> 12) & 0x3FUL));
    seq[2] = (unsigned char)(0x80UL | ((cp >> 6) & 0x3FUL));
    seq[3] = (unsigned char)(0x80UL | (cp & 0x3FUL));
    return sbuf_append_mem(out, seq, 4);
}

static unsigned long xml_ansi_to_codepoint(unsigned char b)
{
    if (b >= 0x80 && b <= 0x9F) {
        return (unsigned long)g_xml_cp1252_table[b - 0x80];
    }
    return (unsigned long)b;
}

static int xml_is_space(int ch)
{
    return (ch != EOF && (g_xml_ctype[(unsigned char)ch] & XML_CT_SPACE) != 0) ? 1 : 0;
}

static int xml_is_name_start(int ch)
{
    return (ch != EOF && (g_xml_ctype[(unsigned char)ch] & XML_CT_NAME_START) != 0) ? 1 : 0;
}

static int xml_is_name_char(int ch)
{
    return (ch != EOF && (g_xml_ctype[(unsigned char)ch] & XML_CT_NAME_CHAR) != 0) ? 1 : 0;
}

static int xml_buffer_is_whitespace(const sbuf *sb)
{
    const char *p;
    size_t len;
    size_t i;

    p = sbuf_cstr(sb);
    len = sbuf_len(sb);
    for (i = 0; i < len; i++) {
        if ((g_xml_ctype[(unsigned char)p[i]] & XML_CT_SPACE) == 0) {
            return 0;
        }
    }
    return 1;
}

static int xml_is_xml_decl_target(const sbuf *name)
{
    const char *p;

    if (sbuf_len(name) != 3) {
        return 0;
    }
    p = sbuf_cstr(name);
    return ((p[0] == 'x' || p[0] == 'X') &&
            (p[1] == 'm' || p[1] == 'M') &&
            (p[2] == 'l' || p[2] == 'L')) ? 1 : 0;
}

/****************************************************************************
 * buffered byte reader (with UTF-8 BOM detection at stream start)
 ****************************************************************************/
static void xml_reader_init_mem(xml_reader *rd, const char *src, size_t len)
{
    memset(rd, 0, sizeof(xml_reader));
    rd->mem = (const unsigned char *)src;
    rd->mem_len = len;
    rd->line = 1;
    rd->col = 1;

    if (len >= 3 &&
        rd->mem[0] == 0xEF && rd->mem[1] == 0xBB && rd->mem[2] == 0xBF) {
        rd->mem_pos = 3;
    }
}

static void xml_reader_init_file(xml_reader *rd, FILE *fp)
{
    size_t n;

    memset(rd, 0, sizeof(xml_reader));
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
    if (n >= 3 &&
        rd->buf[0] == 0xEF && rd->buf[1] == 0xBB && rd->buf[2] == 0xBF) {
        rd->buf_pos = 3;
    }
}

/*
static int xml_peek(xml_reader *rd)
{
    if (rd->fp == NULL) {
        if (rd->mem_pos >= rd->mem_len) {
            rd->eof = 1;
            return EOF;
        }
        return (int)rd->mem[rd->mem_pos];
    }

    if (rd->buf_pos >= rd->buf_len) {
        if (!xml_reader_fill(rd)) {
            return EOF;
        }
    }
    return (int)rd->buf[rd->buf_pos];
}

static int xml_get(xml_reader *rd)
{
    int ch;

    ch = xml_peek(rd);
    if (ch == EOF) {
        return EOF;
    }

    if (rd->fp == NULL) {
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
*/
static void xml_skip_ws(xml_reader *rd)
{
    while (xml_is_space(xml_peek(rd))) {
        xml_get(rd);
    }
}

/*
 * Batch-consume contiguous safe ASCII bytes from the active reader buffer
 * without crossing newlines so `rd->line` and `rd->col` remain exact.
 */
static int xml_reader_consume_span(xml_reader *rd, sbuf *out, unsigned char mask)
{
    const unsigned char *base;
    size_t avail;
    size_t n;

    if (rd->fp == NULL) {
        if (rd->mem_pos >= rd->mem_len) {
            return 0;
        }
        base = rd->mem + rd->mem_pos;
        avail = rd->mem_len - rd->mem_pos;
    } else {
        if (rd->buf_pos >= rd->buf_len) {
            return 0;
        }
        base = rd->buf + rd->buf_pos;
        avail = rd->buf_len - rd->buf_pos;
    }

    n = 0;
    while (n < avail && (g_xml_ctype[base[n]] & mask) != 0) {
        n++;
    }

    if (n > 0) {
        if (sbuf_append_mem(out, base, n) != 0) {
            return -1;
        }
        if (rd->fp == NULL) {
            rd->mem_pos += n;
        } else {
            rd->buf_pos += n;
        }
        rd->col += n;
    }

    return 0;
}

/****************************************************************************
 * error reporting, encoded character consumption, and entity decoding
 ****************************************************************************/
static int xml_fail(xml_sax_state *st, int code, const char *msg)
{
    st->err_code = code;
    if (st->cb != NULL && st->cb->on_error != NULL) {
        st->cb->on_error(st->user_ctx, code, st->rd->line, st->rd->col, msg);
    }
    return code;
}

/*
 * append an already-consumed byte `ch` into `out`, validating UTF-8 or
 * transcoding ANSI bytes according to `st->encoding`.
 */
static int xml_append_encoded_byte(xml_sax_state *st, sbuf *out, int ch)
{
    unsigned char lead;
    unsigned char cont[3];
    size_t seq_len;
    size_t i;
    size_t consumed;          /* C89: declare here */
    int valid_utf8;

    lead = (unsigned char)ch;
    if (lead == 0) {
        return xml_fail(st, XML_ERR_SYNTAX, "NUL byte not permitted in XML");
    }
    if (lead < 0x80) {
        if (sbuf_append_char(out, (char)lead) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }
        return XML_OK;
    }
    if (st->encoding == XML_ENC_ANSI) {
        if (xml_append_codepoint_utf8(out, xml_ansi_to_codepoint(lead)) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }
        return XML_OK;
    }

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
            int next_ch = xml_peek(st->rd);
            if (next_ch == EOF || (((unsigned char)next_ch) & 0xC0) != 0x80) {
                valid_utf8 = 0;
                break;
            }
            cont[i] = (unsigned char)xml_get(st->rd);
            consumed++;
        }

        if (valid_utf8 && consumed == seq_len - 1) {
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
            for (i = consumed; i-- > 0; ) {
                xml_unget(st->rd, cont[i]);
            }
        }
    }

    /* these three paths must be live, not commented */
    if (valid_utf8) {
        if (sbuf_append_char(out, (char)lead) != 0 ||
            sbuf_append_mem(out, cont, seq_len - 1) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }
        return XML_OK;
    }

    if (st->encoding == XML_ENC_AUTO) {
        if (xml_append_codepoint_utf8(out, xml_ansi_to_codepoint(lead)) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }
        return XML_OK;
    }

    return xml_fail(st, XML_ERR_ENCODING, "invalid UTF-8 byte sequence");
}
/*
static int xml_append_encoded_byte(xml_sax_state *st, sbuf *out, int ch)
{
    unsigned char lead;
    unsigned char cont[3];
    size_t seq_len;
    size_t i;
    int valid_utf8;

    lead = (unsigned char)ch;
    if (lead == 0) {
        return xml_fail(st, XML_ERR_SYNTAX, "NUL byte not permitted in XML");
    }
    if (lead < 0x80) {
        if (sbuf_append_char(out, (char)lead) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }
        return XML_OK;
    }

    if (st->encoding == XML_ENC_ANSI) {
        if (xml_append_codepoint_utf8(out, xml_ansi_to_codepoint(lead)) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }
        return XML_OK;
    }
    
    / * after the ASCII and pure-ANSI early returns * /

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
    if (seq_len > 0) {
        int next_ch;

        valid_utf8 = 1;
        for (i = 0; i < seq_len - 1; i++) {
            next_ch = xml_peek(st->rd);
            if (next_ch == EOF || (((unsigned char)next_ch) & 0xC0) != 0x80) {
                valid_utf8 = 0;
                break;
            }
            cont[i] = (unsigned char)xml_get(st->rd);
        }

        if (valid_utf8) {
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
        }
    }

    if (valid_utf8) {
        if (sbuf_append_char(out, (char)lead) != 0 ||
            sbuf_append_mem(out, cont, seq_len - 1) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }
        return XML_OK;
    }

    if (st->encoding == XML_ENC_AUTO) {
        if (xml_append_codepoint_utf8(out, xml_ansi_to_codepoint(lead)) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }
        return XML_OK;
    }

    return xml_fail(st, XML_ERR_ENCODING, "invalid UTF-8 byte sequence"); 
}
*/


/*
 * decode an XML entity reference after '&' has been consumed, up to ';'
 */
static int xml_parse_entity(xml_sax_state *st, sbuf *out)
{
    char ent[32];
    size_t len;
    int ch;
    unsigned long cp;
    size_t i;

    len = 0;
    for (;;) {
        ch = xml_get(st->rd);
        if (ch == EOF) {
            return xml_fail(st, XML_ERR_ENTITY, "unterminated entity reference");
        }
        if (ch == ';') {
            break;
        }
        if (len + 1 >= sizeof(ent) || xml_is_space(ch) || ch == '<' || ch == '&' || ch == 0) {
            return xml_fail(st, XML_ERR_ENTITY, "invalid entity reference");
        }
        ent[len++] = (char)ch;
    }
    ent[len] = '\0';

    if (len == 0) {
        return xml_fail(st, XML_ERR_ENTITY, "empty entity reference");
    }

    if (strcmp(ent, "lt") == 0) {
        return (sbuf_append_char(out, '<') == 0) ? XML_OK : xml_fail(st, XML_ERR_NOMEM, "out of memory");
    }
    if (strcmp(ent, "gt") == 0) {
        return (sbuf_append_char(out, '>') == 0) ? XML_OK : xml_fail(st, XML_ERR_NOMEM, "out of memory");
    }
    if (strcmp(ent, "amp") == 0) {
        return (sbuf_append_char(out, '&') == 0) ? XML_OK : xml_fail(st, XML_ERR_NOMEM, "out of memory");
    }
    if (strcmp(ent, "apos") == 0) {
        return (sbuf_append_char(out, '\'') == 0) ? XML_OK : xml_fail(st, XML_ERR_NOMEM, "out of memory");
    }
    if (strcmp(ent, "quot") == 0) {
        return (sbuf_append_char(out, '"') == 0) ? XML_OK : xml_fail(st, XML_ERR_NOMEM, "out of memory");
    }

    if (ent[0] == '#') {
        cp = 0;
        if (ent[1] == 'x' || ent[1] == 'X') {
            if (len < 3) {
                return xml_fail(st, XML_ERR_ENTITY, "empty hex character reference");
            }
            for (i = 2; i < len; i++) {
                unsigned long d;

                if (ent[i] >= '0' && ent[i] <= '9') {
                    d = (unsigned long)(ent[i] - '0');
                } else if (ent[i] >= 'a' && ent[i] <= 'f') {
                    d = 10UL + (unsigned long)(ent[i] - 'a');
                } else if (ent[i] >= 'A' && ent[i] <= 'F') {
                    d = 10UL + (unsigned long)(ent[i] - 'A');
                } else {
                    return xml_fail(st, XML_ERR_ENTITY, "invalid hex character reference");
                }
                if (cp > (0x10FFFFUL >> 4)) {
                    return xml_fail(st, XML_ERR_ENTITY, "character reference out of range");
                }
                cp = (cp << 4) | d;
                if (cp > 0x10FFFFUL) {
                    return xml_fail(st, XML_ERR_ENTITY, "character reference out of range");
                }
            }
        } else {
            if (len < 2) {
                return xml_fail(st, XML_ERR_ENTITY, "empty decimal character reference");
            }
            for (i = 1; i < len; i++) {
                unsigned long d;

                if (ent[i] < '0' || ent[i] > '9') {
                    return xml_fail(st, XML_ERR_ENTITY, "invalid decimal character reference");
                }
                d = (unsigned long)(ent[i] - '0');
                if (cp > (0x10FFFFUL - d) / 10UL) {
                    return xml_fail(st, XML_ERR_ENTITY, "character reference out of range");
                }
                cp = (cp * 10UL) + d;
            }
        }

        if (xml_append_codepoint_utf8(out, cp) != 0) {
            return xml_fail(st, XML_ERR_ENTITY, "invalid Unicode codepoint in entity");
        }
        return XML_OK;
    }

    return xml_fail(st, XML_ERR_ENTITY, "unknown XML entity reference");
}

/****************************************************************************
 * tag stack management (for start/end tag matching)
 ****************************************************************************/
static int xml_tag_push(xml_sax_state *st, const char *name, size_t len)
{
    size_t *grown;
    size_t new_cap;
    size_t offset;

    if (st->tag_depth >= st->tag_cap) {
        if (st->tag_cap > (((size_t)-1) / sizeof(size_t)) >> 1) {
            return -1;
        }
        new_cap = st->tag_cap << 1;
        if (st->tag_offsets == st->tag_offsets_inline) {
            grown = (size_t *)g_dg_alloc.malloc_fn(new_cap * sizeof(size_t));
            if (grown == NULL) {
                return -1;
            }
            memcpy(grown, st->tag_offsets_inline, st->tag_cap * sizeof(size_t));
        } else {
            grown = (size_t *)g_dg_alloc.realloc_fn(st->tag_offsets, new_cap * sizeof(size_t));
            if (grown == NULL) {
                return -1;
            }
        }
        st->tag_offsets = grown;
        st->tag_cap = new_cap;
    }

    offset = sbuf_len(st->tag_names);
    if (sbuf_append_mem(st->tag_names, name, len + 1) != 0) {
        return -1;
    }

    st->tag_offsets[st->tag_depth++] = offset;
    return 0;
}

static int xml_tag_pop_match(xml_sax_state *st, const char *closing_name)
{
    size_t offset;
    const char *expected;

    if (st->tag_depth == 0) {
        return -1;
    }

    offset = st->tag_offsets[st->tag_depth - 1];
    expected = sbuf_cstr(st->tag_names) + offset;
    if (strcmp(expected, closing_name) != 0) {
        return -1;
    }

    st->tag_depth--;
    sbuf_truncate(st->tag_names, offset);
    return 0;
}

/****************************************************************************
 * token & markup parsers
 ****************************************************************************/
static int xml_parse_name(xml_sax_state *st, sbuf *out)
{
    int ch;
    int rc;

    sbuf_clear(out);
    ch = xml_peek(st->rd);
    if (!xml_is_name_start(ch)) {
        return xml_fail(st, XML_ERR_SYNTAX, "expected valid XML name");
    }

    for (;;) {
        if (xml_reader_consume_span(st->rd, out, XML_CT_ASCII_NAME) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }
        ch = xml_peek(st->rd);
        if (!xml_is_name_char(ch)) {
            break;
        }
        xml_get(st->rd);
        rc = xml_append_encoded_byte(st, out, ch);
        if (rc != XML_OK) {
            return rc;
        }
    }

    return XML_OK;
}

static int xml_parse_attr_value(xml_sax_state *st, sbuf *out)
{
    int quote;
    int ch;
    int rc;

    sbuf_clear(out);
    quote = xml_get(st->rd);
    if (quote != '"' && quote != '\'') {
        return xml_fail(st, XML_ERR_SYNTAX, "expected '\"' or '\\'' for attribute value");
    }

    for (;;) {
        if (xml_reader_consume_span(st->rd, out, XML_CT_ATTR_SAFE) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }

        ch = xml_get(st->rd);
        if (ch == EOF) {
            return xml_fail(st, XML_ERR_SYNTAX, "unterminated attribute value");
        }
        if (ch == quote) {
            return XML_OK;
        }
        if (ch == '<') {
            return xml_fail(st, XML_ERR_SYNTAX, "unescaped '<' not allowed in attribute value");
        }
        if (ch == '&') {
            rc = xml_parse_entity(st, out);
            if (rc != XML_OK) {
                return rc;
            }
            continue;
        }
        if (ch == '\t' || ch == '\n' || ch == '\r') {
            /* XML attribute value normalization turns raw whitespace into space */
            if (ch == '\r' && xml_peek(st->rd) == '\n') {
                xml_get(st->rd);
            }
            if (sbuf_append_char(out, ' ') != 0) {
                return xml_fail(st, XML_ERR_NOMEM, "out of memory");
            }
            continue;
        }

        rc = xml_append_encoded_byte(st, out, ch);
        if (rc != XML_OK) {
            return rc;
        }
    }
}

/*
 * called after "<!--" has been consumed
 */
static int xml_parse_comment(xml_sax_state *st)
{
    int ch;
    int rc;

    sbuf_clear(st->text_buf);

    for (;;) {
        ch = xml_get(st->rd);
        if (ch == EOF) {
            return xml_fail(st, XML_ERR_SYNTAX, "unterminated XML comment");
        }

        if (ch == '-' && xml_peek(st->rd) == '-') {
            xml_get(st->rd);
            if (xml_peek(st->rd) == '>') {
                xml_get(st->rd);
                break;
            }
            return xml_fail(st, XML_ERR_SYNTAX, "'--' not permitted inside XML comment");
        }

        rc = xml_append_encoded_byte(st, st->text_buf, ch);
        if (rc != XML_OK) {
            return rc;
        }
    }

    if (st->cb != NULL && st->cb->on_comment != NULL) {
        if (st->cb->on_comment(st->user_ctx,
                               sbuf_cstr(st->text_buf),
                               sbuf_len(st->text_buf)) != 0) {
            st->err_code = XML_ERR_ABORTED;
            return XML_ERR_ABORTED;
        }
    }

    return XML_OK;
}

/*
 * called after "<![CDATA[" has been consumed
 */
static int xml_parse_cdata(xml_sax_state *st)
{
    int ch;
    int rc;

    if (st->tag_depth == 0) {
        return xml_fail(st, XML_ERR_SYNTAX, "CDATA section not allowed outside root element");
    }

    sbuf_clear(st->text_buf);

    for (;;) {
        ch = xml_get(st->rd);
        if (ch == EOF) {
            return xml_fail(st, XML_ERR_SYNTAX, "unterminated CDATA section");
        }

        if (ch == ']' && xml_peek(st->rd) == ']') {
            xml_get(st->rd);
            while (xml_peek(st->rd) == ']') {
                xml_get(st->rd);
                if (sbuf_append_char(st->text_buf, ']') != 0) {
                    return xml_fail(st, XML_ERR_NOMEM, "out of memory");
                }
            }
            if (xml_peek(st->rd) == '>') {
                xml_get(st->rd);
                break;
            }
            if (sbuf_append_cstr(st->text_buf, "]]") != 0) {
                return xml_fail(st, XML_ERR_NOMEM, "out of memory");
            }
            continue;
        }

        rc = xml_append_encoded_byte(st, st->text_buf, ch);
        if (rc != XML_OK) {
            return rc;
        }
    }

    if (st->cb != NULL && st->cb->on_cdata != NULL) {
        if (st->cb->on_cdata(st->user_ctx,
                             sbuf_cstr(st->text_buf),
                             sbuf_len(st->text_buf)) != 0) {
            st->err_code = XML_ERR_ABORTED;
            return XML_ERR_ABORTED;
        }
    }

    return XML_OK;
}

/*
 * called after "<?" has been consumed
 */
static int xml_parse_pi(xml_sax_state *st)
{
    int ch;
    int rc;

    rc = xml_parse_name(st, st->name_buf);
    if (rc != XML_OK) {
        return rc;
    }

    if (xml_is_xml_decl_target(st->name_buf) &&
        (st->saw_root || st->tag_depth > 0)) {
        return xml_fail(st, XML_ERR_SYNTAX, "XML declaration only permitted in prolog");
    }

    sbuf_clear(st->val_buf);
    ch = xml_peek(st->rd);
    if (ch == '?') {
        xml_get(st->rd);
        if (xml_get(st->rd) != '>') {
            return xml_fail(st, XML_ERR_SYNTAX, "expected '>' after '?' in processing instruction");
        }
    } else if (xml_is_space(ch)) {
        xml_skip_ws(st->rd);
        for (;;) {
            ch = xml_get(st->rd);
            if (ch == EOF) {
                return xml_fail(st, XML_ERR_SYNTAX, "unterminated processing instruction");
            }
            if (ch == '?' && xml_peek(st->rd) == '>') {
                xml_get(st->rd);
                break;
            }
            rc = xml_append_encoded_byte(st, st->val_buf, ch);
            if (rc != XML_OK) {
                return rc;
            }
        }
    } else {
        return xml_fail(st, XML_ERR_SYNTAX, "invalid processing instruction syntax");
    }

    if (st->cb != NULL && st->cb->on_pi != NULL) {
        if (st->cb->on_pi(st->user_ctx,
                          sbuf_cstr(st->name_buf), sbuf_len(st->name_buf),
                          sbuf_cstr(st->val_buf), sbuf_len(st->val_buf)) != 0) {
            st->err_code = XML_ERR_ABORTED;
            return XML_ERR_ABORTED;
        }
    }

    return XML_OK;
}

/*
 * called after "<!" has been consumed and matched "DOCTYPE"
 */
static int xml_skip_doctype(xml_sax_state *st)
{
    int depth;
    int quote;
    int ch;

    if (st->saw_root || st->tag_depth > 0) {
        return xml_fail(st, XML_ERR_SYNTAX, "DOCTYPE declaration only allowed in prolog");
    }

    depth = 1;
    quote = 0;

    while (depth > 0) {
        ch = xml_get(st->rd);
        if (ch == EOF) {
            return xml_fail(st, XML_ERR_SYNTAX, "unterminated DOCTYPE declaration");
        }
        if (quote != 0) {
            if (ch == quote) {
                quote = 0;
            }
        } else {
            if (ch == '"' || ch == '\'') {
                quote = ch;
            } else if (ch == '<') {
                depth++;
            } else if (ch == '>') {
                depth--;
            }
        }
    }

    return XML_OK;
}

/*
 * called after "</" has been consumed
 */
static int xml_parse_end_tag(xml_sax_state *st)
{
    int rc;

    rc = xml_parse_name(st, st->name_buf);
    if (rc != XML_OK) {
        return rc;
    }

    xml_skip_ws(st->rd);
    if (xml_get(st->rd) != '>') {
        return xml_fail(st, XML_ERR_SYNTAX, "expected '>' at end of closing tag");
    }

    if (xml_tag_pop_match(st, sbuf_cstr(st->name_buf)) != 0) {
        return xml_fail(st, XML_ERR_TAG_MISMATCH, "mismatched closing XML tag");
    }

    if (st->cb != NULL && st->cb->on_elem_end != NULL) {
        if (st->cb->on_elem_end(st->user_ctx,
                                sbuf_cstr(st->name_buf),
                                sbuf_len(st->name_buf)) != 0) {
            st->err_code = XML_ERR_ABORTED;
            return XML_ERR_ABORTED;
        }
    }

    return XML_OK;
}

/*
 * called after '<' has been consumed and next char is a valid name start
 */
static int xml_parse_start_tag(xml_sax_state *st)
{
    int ch;
    int rc;
    int is_self_closing;
    size_t elem_offset;
    size_t tag_len;

    if (st->tag_depth == 0 && st->saw_root) {
        return xml_fail(st, XML_ERR_SYNTAX, "multiple root elements in XML document");
    }

    rc = xml_parse_name(st, st->name_buf);
    if (rc != XML_OK) {
        return rc;
    }

    tag_len = sbuf_len(st->name_buf);
    if (xml_tag_push(st, sbuf_cstr(st->name_buf), tag_len) != 0) {
        return xml_fail(st, XML_ERR_NOMEM, "out of memory");
    }
    st->saw_root = 1;
    elem_offset = st->tag_offsets[st->tag_depth - 1];

    if (st->cb != NULL && st->cb->on_elem_start != NULL) {
        if (st->cb->on_elem_start(st->user_ctx,
                                  sbuf_cstr(st->tag_names) + elem_offset,
                                  tag_len) != 0) {
            st->err_code = XML_ERR_ABORTED;
            return XML_ERR_ABORTED;
        }
    }

    is_self_closing = 0;
    for (;;) {
        xml_skip_ws(st->rd);
        ch = xml_peek(st->rd);
        if (ch == EOF) {
            return xml_fail(st, XML_ERR_SYNTAX, "unterminated start tag");
        }

        if (ch == '>') {
            xml_get(st->rd);
            break;
        }

        if (ch == '/') {
            xml_get(st->rd);
            if (xml_get(st->rd) != '>') {
                return xml_fail(st, XML_ERR_SYNTAX, "expected '>' after '/' in empty tag");
            }
            is_self_closing = 1;
            break;
        }

        /* parse attribute name = "value" */
        rc = xml_parse_name(st, st->name_buf);
        if (rc != XML_OK) {
            return rc;
        }

        xml_skip_ws(st->rd);
        if (xml_get(st->rd) != '=') {
            return xml_fail(st, XML_ERR_SYNTAX, "expected '=' after attribute name");
        }

        xml_skip_ws(st->rd);
        rc = xml_parse_attr_value(st, st->val_buf);
        if (rc != XML_OK) {
            return rc;
        }

        if (st->cb != NULL && st->cb->on_attr != NULL) {
            if (st->cb->on_attr(st->user_ctx,
                                sbuf_cstr(st->name_buf), sbuf_len(st->name_buf),
                                sbuf_cstr(st->val_buf), sbuf_len(st->val_buf)) != 0) {
                st->err_code = XML_ERR_ABORTED;
                return XML_ERR_ABORTED;
            }
        }
    }

    if (st->cb != NULL && st->cb->on_elem_open_end != NULL) {
        const char *tag = sbuf_cstr(st->tag_names) + elem_offset;

        if (st->cb->on_elem_open_end(st->user_ctx, tag, tag_len,
                                     is_self_closing) != 0) {
            st->err_code = XML_ERR_ABORTED;
            return XML_ERR_ABORTED;
        }
    }

    if (is_self_closing) {
        const char *tag = sbuf_cstr(st->tag_names) + elem_offset;

        if (st->cb != NULL && st->cb->on_elem_end != NULL) {
            if (st->cb->on_elem_end(st->user_ctx, tag, tag_len) != 0) {
                st->err_code = XML_ERR_ABORTED;
                return XML_ERR_ABORTED;
            }
        }
        st->tag_depth--;
        sbuf_truncate(st->tag_names, elem_offset);
    }

    return XML_OK;
}

static int xml_match_bang_keyword(xml_reader *rd, const char *kw)
{
    size_t i;

    for (i = 0; kw[i] != '\0'; i++) {
        if (xml_get(rd) != (int)(unsigned char)kw[i]) {
            return -1;
        }
    }
    return 0;
}

static int xml_parse_text_until_lt(xml_sax_state *st)
{
    int ch;
    int rc;

    sbuf_clear(st->text_buf);

    for (;;) {
        if (xml_reader_consume_span(st->rd, st->text_buf, XML_CT_TEXT_SAFE) != 0) {
            return xml_fail(st, XML_ERR_NOMEM, "out of memory");
        }

        ch = xml_peek(st->rd);
        if (ch == EOF || ch == '<') {
            break;
        }

        xml_get(st->rd);
        if (ch == '&') {
            rc = xml_parse_entity(st, st->text_buf);
            if (rc != XML_OK) {
                return rc;
            }
            continue;
        }

        if (ch == ']' && xml_peek(st->rd) == ']') {
            /* check for illegal "]]>" inside regular character data */
            xml_get(st->rd);
            if (xml_peek(st->rd) == '>') {
                return xml_fail(st, XML_ERR_SYNTAX, "']]>' not permitted in text content");
            }
            if (sbuf_append_cstr(st->text_buf, "]]") != 0) {
                return xml_fail(st, XML_ERR_NOMEM, "out of memory");
            }
            continue;
        }

        rc = xml_append_encoded_byte(st, st->text_buf, ch);
        if (rc != XML_OK) {
            return rc;
        }
    }

    if (sbuf_len(st->text_buf) == 0) {
        return XML_OK;
    }

    if (st->tag_depth == 0) {
        if (!xml_buffer_is_whitespace(st->text_buf)) {
            return xml_fail(st, XML_ERR_SYNTAX, "character data not allowed outside root element");
        }
        return XML_OK;
    }

    if (!(st->options & XML_OPT_KEEP_WHITESPACE) &&
        xml_buffer_is_whitespace(st->text_buf)) {
        return XML_OK;
    }

    if (st->cb != NULL && st->cb->on_text != NULL) {
        if (st->cb->on_text(st->user_ctx,
                            sbuf_cstr(st->text_buf),
                            sbuf_len(st->text_buf)) != 0) {
            st->err_code = XML_ERR_ABORTED;
            return XML_ERR_ABORTED;
        }
    }

    return XML_OK;
}

/****************************************************************************
 * core streaming XML SAX driver
 ****************************************************************************/
static int xml_run_sax(xml_reader *rd, const xml_sax_callbacks *cb,
                       void *user_ctx, int encoding, int options)
{
    xml_sax_state st;
    int ch;
    int rc;

    memset(&st, 0, sizeof(xml_sax_state));
    st.rd = rd;
    st.cb = cb;
    st.user_ctx = user_ctx;
    st.encoding = encoding;
    st.options = options;
    st.tag_offsets = st.tag_offsets_inline;
    st.tag_cap = XML_INIT_TAG_CAP;
    st.tag_depth = 0;
    st.saw_root = 0;

    st.name_buf  = sbuf_init(0);
    st.val_buf   = sbuf_init(0);
    st.text_buf  = sbuf_init(0);
    st.tag_names = sbuf_init(0);

    if (st.name_buf == NULL || st.val_buf == NULL ||
        st.text_buf == NULL || st.tag_names == NULL) {
        sbuf_kill(st.name_buf);
        sbuf_kill(st.val_buf);
        sbuf_kill(st.text_buf);
        sbuf_kill(st.tag_names);
        return xml_fail(&st, XML_ERR_NOMEM, "out of memory");
    }

    rc = XML_OK;
    while (rc == XML_OK) {
        if (rd->io_err) {
            rc = xml_fail(&st, XML_ERR_IO, "I/O error reading XML stream");
            break;
        }

        ch = xml_peek(rd);
        if (ch == EOF) {
            if (st.tag_depth > 0) {
                rc = xml_fail(&st, XML_ERR_UNCLOSED, "unexpected EOF with unclosed XML tags");
            } else if (!st.saw_root) {
                rc = xml_fail(&st, XML_ERR_SYNTAX, "empty XML document (missing root element)");
            }
            break;
        }

        if (ch != '<') {
            rc = xml_parse_text_until_lt(&st);
            continue;
        }

        /* consume '<' */
        xml_get(rd);
        ch = xml_peek(rd);
        if (ch == EOF) {
            rc = xml_fail(&st, XML_ERR_SYNTAX, "unexpected EOF after '<'");
            break;
        }

        if (ch == '/') {
            xml_get(rd);
            rc = xml_parse_end_tag(&st);
        } else if (ch == '?') {
            xml_get(rd);
            rc = xml_parse_pi(&st);
        } else if (ch == '!') {
            xml_get(rd);
            ch = xml_peek(rd);
            if (ch == '-') {
                xml_get(rd);
                if (xml_get(rd) != '-') {
                    rc = xml_fail(&st, XML_ERR_SYNTAX, "expected '<!--' comment opener");
                } else {
                    rc = xml_parse_comment(&st);
                }
            } else if (ch == '[') {
                xml_get(rd);
                if (xml_match_bang_keyword(rd, "CDATA[") != 0) {
                    rc = xml_fail(&st, XML_ERR_SYNTAX, "expected '<![CDATA[' section opener");
                } else {
                    rc = xml_parse_cdata(&st);
                }
            } else if (ch == 'D') {
                if (xml_match_bang_keyword(rd, "DOCTYPE") != 0) {
                    rc = xml_fail(&st, XML_ERR_SYNTAX, "invalid '<!' declaration");
                } else {
                    rc = xml_skip_doctype(&st);
                }
            } else {
                rc = xml_fail(&st, XML_ERR_SYNTAX, "invalid '<!' markup construct");
            }
        } else if (xml_is_name_start(ch)) {
            rc = xml_parse_start_tag(&st);
        } else {
            rc = xml_fail(&st, XML_ERR_SYNTAX, "invalid character following '<'");
        }
    }

    if (st.tag_offsets != st.tag_offsets_inline) {
        g_dg_alloc.free_fn(st.tag_offsets);
    }
    sbuf_kill(st.name_buf);
    sbuf_kill(st.val_buf);
    sbuf_kill(st.text_buf);
    sbuf_kill(st.tag_names);

    return rc;
}

/****************************************************************************
 * public SAX entry points
 ****************************************************************************/

/**
 * @brief Stream-parse an XML memory buffer using SAX event callbacks.
 *
 * @param src      Pointer to the XML character buffer.
 * @param len      Length of @p src in bytes.
 * @param cb       Optional table of SAX callbacks (may be NULL for validation-only).
 * @param user_ctx Opaque caller context pointer forwarded to callbacks.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @return `XML_OK` on success, or a negative `XML_ERR_*` status code on failure.
 */
int xml_sax_parse_str(const char *src, size_t len,
                      const xml_sax_callbacks *cb, void *user_ctx,
                      int encoding, int options)
{
    xml_reader rd;

    if (src == NULL) {
        return XML_ERR_INVALID;
    }

    xml_reader_init_mem(&rd, src, len);
    return xml_run_sax(&rd, cb, user_ctx, encoding, options);
}

/**
 * @brief Stream-parse an XML document from an open `FILE *` stream using SAX callbacks.
 *
 * @param fp       Open readable stream positioned at the start of XML content.
 * @param cb       Optional table of SAX callbacks (may be NULL for validation-only).
 * @param user_ctx Opaque caller context pointer forwarded to callbacks.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @return `XML_OK` on success, or a negative `XML_ERR_*` status code on failure.
 */
int xml_sax_parse_stream(FILE *fp,
                         const xml_sax_callbacks *cb, void *user_ctx,
                         int encoding, int options)
{
    xml_reader rd;

    if (fp == NULL) {
        return XML_ERR_INVALID;
    }

    xml_reader_init_file(&rd, fp);
    if (rd.io_err) {
        return XML_ERR_IO;
    }
    return xml_run_sax(&rd, cb, user_ctx, encoding, options);
}

/**
 * @brief Open an XML file on disk and stream-parse it using SAX callbacks.
 *
 * @param filename Path to the XML file to read.
 * @param cb       Optional table of SAX callbacks (may be NULL for validation-only).
 * @param user_ctx Opaque caller context pointer forwarded to callbacks.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @return `XML_OK` on success, or a negative `XML_ERR_*` status code on failure.
 */
int xml_sax_parse_file(const char *filename,
                       const xml_sax_callbacks *cb, void *user_ctx,
                       int encoding, int options)
{
    FILE *fp;
    int rc;

    if (filename == NULL) {
        return XML_ERR_INVALID;
    }

    fp = fopen(filename, "rb");
    if (fp == NULL) {
        return XML_ERR_IO;
    }

    rc = xml_sax_parse_stream(fp, cb, user_ctx, encoding, options);
    fclose(fp);
    return rc;
}

/****************************************************************************
 * DOM builder implemented on top of the SAX engine (using dom + sbuf)
 ****************************************************************************/
typedef struct xml_dom_ctx {
    dom_tree *tree;
    xml_node *curr_parent;
    int options;
    xml_error *err;
    int alloc_failed;
} xml_dom_ctx;

static xml_node *xml_dom_attach_node(xml_dom_ctx *dc, xml_type type,
                                     const char *name, size_t name_len,
                                     const char *val, size_t val_len)
{
    xml_node *node;

    node = (xml_node *)dom_newnode(sizeof(xml_node));
    if (node == NULL) {
        dc->alloc_failed = 1;
        return NULL;
    }

    node->type = type;
    node->name = NULL;
    node->value = NULL;

    if (name != NULL) {
        node->name = sbuf_from_mem(name, name_len);
        if (node->name == NULL) {
            dom_freenode(node);
            dc->alloc_failed = 1;
            return NULL;
        }
    }

    if (val != NULL) {
        node->value = sbuf_from_mem(val, val_len);
        if (node->value == NULL) {
            if (node->name != NULL) {
                sbuf_kill(node->name);
            }
            dom_freenode(node);
            dc->alloc_failed = 1;
            return NULL;
        }
    }

    if (dom_append_child(dc->tree, dc->curr_parent, node) == NULL) {
        xml_freenode(node);
        dc->alloc_failed = 1;
        return NULL;
    }

    return node;
}

static int xml_dom_cb_elem_start(void *ctx, const char *name, size_t name_len)
{
    xml_dom_ctx *dc = (xml_dom_ctx *)ctx;
    xml_node *elem;

    elem = xml_dom_attach_node(dc, XML_ELEMENT, name, name_len, NULL, 0);
    if (elem == NULL) {
        return -1;
    }
    dc->curr_parent = elem;
    return 0;
}

static int xml_dom_cb_attr(void *ctx, const char *name, size_t name_len,
                           const char *val, size_t val_len)
{
    xml_dom_ctx *dc = (xml_dom_ctx *)ctx;
    xml_node *attr;

    /* attributes are attached as child nodes of the current XML_ELEMENT */
    attr = xml_dom_attach_node(dc, XML_ATTRIBUTE, name, name_len, val, val_len);
    return (attr != NULL) ? 0 : -1;
}

static int xml_dom_cb_elem_end(void *ctx, const char *name, size_t name_len)
{
    xml_dom_ctx *dc = (xml_dom_ctx *)ctx;

    (void)name;
    (void)name_len;

    if (dc->curr_parent != NULL) {
        dc->curr_parent = (xml_node *)dom_parent(dc->curr_parent);
    }
    return 0;
}

static int xml_dom_cb_text(void *ctx, const char *text, size_t len)
{
    xml_dom_ctx *dc = (xml_dom_ctx *)ctx;
    xml_node *last;

    if (dc->curr_parent == NULL) {
        return 0;
    }

    /* coalesce adjacent XML_TEXT nodes (e.g. text split across entities) */
    last = (xml_node *)dom_last_child(dc->curr_parent);
    if (last != NULL && last->type == XML_TEXT && last->value != NULL) {
        if (sbuf_append_mem(last->value, text, len) != 0) {
            dc->alloc_failed = 1;
            return -1;
        }
        return 0;
    }

    return (xml_dom_attach_node(dc, XML_TEXT, NULL, 0, text, len) != NULL) ? 0 : -1;
}

static int xml_dom_cb_cdata(void *ctx, const char *data, size_t len)
{
    xml_dom_ctx *dc = (xml_dom_ctx *)ctx;

    if (dc->curr_parent == NULL) {
        return 0;
    }
    return (xml_dom_attach_node(dc, XML_CDATA, NULL, 0, data, len) != NULL) ? 0 : -1;
}

static int xml_dom_cb_comment(void *ctx, const char *text, size_t len)
{
    xml_dom_ctx *dc = (xml_dom_ctx *)ctx;

    if (!(dc->options & XML_OPT_KEEP_COMMENTS) || dc->curr_parent == NULL) {
        return 0;
    }
    return (xml_dom_attach_node(dc, XML_COMMENT, NULL, 0, text, len) != NULL) ? 0 : -1;
}

static int xml_dom_cb_pi(void *ctx, const char *target, size_t target_len,
                         const char *data, size_t data_len)
{
    xml_dom_ctx *dc = (xml_dom_ctx *)ctx;

    if (!(dc->options & XML_OPT_KEEP_PI) || dc->curr_parent == NULL) {
        return 0;
    }
    return (xml_dom_attach_node(dc, XML_PI, target, target_len, data, data_len) != NULL) ? 0 : -1;
}

static void xml_dom_cb_error(void *ctx, int err_code, size_t line, size_t col,
                             const char *msg)
{
    xml_dom_ctx *dc = (xml_dom_ctx *)ctx;

    if (dc->err != NULL) {
        dc->err->code = err_code;
        dc->err->line = line;
        dc->err->col = col;
        strncpy(dc->err->msg, msg, sizeof(dc->err->msg) - 1);
        dc->err->msg[sizeof(dc->err->msg) - 1] = '\0';
    }
}

static void xml_init_dom_callbacks(xml_sax_callbacks *cb)
{
    memset(cb, 0, sizeof(xml_sax_callbacks));
    cb->on_elem_start = xml_dom_cb_elem_start;
    cb->on_attr       = xml_dom_cb_attr;
    cb->on_elem_end   = xml_dom_cb_elem_end;
    cb->on_text       = xml_dom_cb_text;
    cb->on_cdata      = xml_dom_cb_cdata;
    cb->on_comment    = xml_dom_cb_comment;
    cb->on_pi         = xml_dom_cb_pi;
    cb->on_error      = xml_dom_cb_error;
}

static dom_tree *xml_finish_dom_parse(xml_dom_ctx *dc, int sax_rc)
{
    if (sax_rc != XML_OK) {
        if (dc->alloc_failed && dc->err != NULL) {
            dc->err->code = XML_ERR_NOMEM;
            strncpy(dc->err->msg, "out of memory allocating DOM node",
                    sizeof(dc->err->msg) - 1);
            dc->err->msg[sizeof(dc->err->msg) - 1] = '\0';
        }
        xml_kill(dc->tree);
        return NULL;
    }

    if (dc->err != NULL) {
        dc->err->code = XML_OK;
        dc->err->line = 0;
        dc->err->col = 0;
        dc->err->msg[0] = '\0';
    }

    return dc->tree;
}

/**
 * @brief Parse an XML memory buffer into a hierarchical @c dom_tree of @c xml_node payloads.
 *
 * @param src      Pointer to the XML character buffer.
 * @param len      Length of @p src in bytes.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @param err      Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree *xml_parse_str(const char *src, size_t len,
                        int encoding, int options, xml_error *err)
{
    xml_sax_callbacks cb;
    xml_dom_ctx dc;
    int rc;

    memset(&dc, 0, sizeof(xml_dom_ctx));
    dc.options = options;
    dc.err = err;
    dc.tree = dom_init();
    if (dc.tree == NULL) {
        if (err != NULL) {
            err->code = XML_ERR_NOMEM;
            err->line = 0;
            err->col = 0;
            strncpy(err->msg, "out of memory initializing DOM tree",
                    sizeof(err->msg) - 1);
            err->msg[sizeof(err->msg) - 1] = '\0';
        }
        return NULL;
    }

    xml_init_dom_callbacks(&cb);
    rc = xml_sax_parse_str(src, len, &cb, &dc, encoding, options);
    return xml_finish_dom_parse(&dc, rc);
}

/**
 * @brief Parse an XML document from an open `FILE *` stream into a @c dom_tree.
 *
 * @param fp       Open readable stream positioned at the start of XML content.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @param err      Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree *xml_parse_stream(FILE *fp,
                           int encoding, int options, xml_error *err)
{
    xml_sax_callbacks cb;
    xml_dom_ctx dc;
    int rc;

    memset(&dc, 0, sizeof(xml_dom_ctx));
    dc.options = options;
    dc.err = err;
    dc.tree = dom_init();
    if (dc.tree == NULL) {
        if (err != NULL) {
            err->code = XML_ERR_NOMEM;
            err->line = 0;
            err->col = 0;
            strncpy(err->msg, "out of memory initializing DOM tree",
                    sizeof(err->msg) - 1);
            err->msg[sizeof(err->msg) - 1] = '\0';
        }
        return NULL;
    }

    xml_init_dom_callbacks(&cb);
    rc = xml_sax_parse_stream(fp, &cb, &dc, encoding, options);
    return xml_finish_dom_parse(&dc, rc);
}

/**
 * @brief Open and parse an XML file on disk into a @c dom_tree.
 *
 * @param filename Path to the XML file to read.
 * @param encoding Character encoding mode (`XML_ENC_AUTO`, `XML_ENC_UTF8`, or `XML_ENC_ANSI`).
 * @param options  Bitwise OR of `XML_OPT_*` flags.
 * @param err      Optional diagnostic output structure (may be NULL).
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree *xml_parse_file(const char *filename,
                         int encoding, int options, xml_error *err)
{
    FILE *fp;
    dom_tree *doc;

    if (filename == NULL) {
        if (err != NULL) {
            err->code = XML_ERR_INVALID;
            err->line = 0;
            err->col = 0;
            strncpy(err->msg, "NULL filename", sizeof(err->msg) - 1);
            err->msg[sizeof(err->msg) - 1] = '\0';
        }
        return NULL;
    }

    fp = fopen(filename, "rb");
    if (fp == NULL) {
        if (err != NULL) {
            err->code = XML_ERR_IO;
            err->line = 0;
            err->col = 0;
            strncpy(err->msg, "failed to open XML file", sizeof(err->msg) - 1);
            err->msg[sizeof(err->msg) - 1] = '\0';
        }
        return NULL;
    }

    doc = xml_parse_stream(fp, encoding, options, err);
    fclose(fp);
    return doc;
}

/****************************************************************************
 * DOM node constructors, destructor, and tree cleanup
 ****************************************************************************/
static xml_node *xml_alloc_node(xml_type type, const char *name, const char *val)
{
    xml_node *node;

    node = (xml_node *)dom_newnode(sizeof(xml_node));
    if (node == NULL) {
        return NULL;
    }

    node->type = type;
    node->name = NULL;
    node->value = NULL;

    if (name != NULL) {
        node->name = sbuf_from_cstr(name);
        if (node->name == NULL) {
            dom_freenode(node);
            return NULL;
        }
    }

    if (val != NULL) {
        node->value = sbuf_from_cstr(val);
        if (node->value == NULL) {
            if (node->name != NULL) {
                sbuf_kill(node->name);
            }
            dom_freenode(node);
            return NULL;
        }
    }

    return node;
}

/**
 * @brief Allocate a detached `XML_ELEMENT` node with the given tag name.
 *
 * @param name Non-empty NUL-terminated element tag name.
 * @return Newly allocated @c xml_node payload pointer, or NULL on invalid input or OOM.
 */
xml_node *xml_new_element(const char *name)
{
    if (name == NULL || *name == '\0') {
        return NULL;
    }
    return xml_alloc_node(XML_ELEMENT, name, NULL);
}

/**
 * @brief Allocate a detached `XML_ATTRIBUTE` node with the given name and value.
 *
 * @param name  Non-empty NUL-terminated attribute name.
 * @param value Attribute value string (NULL is stored as `""`).
 * @return Newly allocated @c xml_node payload pointer, or NULL on invalid input or OOM.
 */
xml_node *xml_new_attr(const char *name, const char *value)
{
    if (name == NULL || *name == '\0') {
        return NULL;
    }
    return xml_alloc_node(XML_ATTRIBUTE, name, (value != NULL) ? value : "");
}

/**
 * @brief Allocate a detached `XML_TEXT` node.
 *
 * @param text Text content (NULL is stored as `""`).
 * @return Newly allocated @c xml_node payload pointer, or NULL on OOM.
 */
xml_node *xml_new_text(const char *text)
{
    return xml_alloc_node(XML_TEXT, NULL, (text != NULL) ? text : "");
}

/**
 * @brief Allocate a detached `XML_CDATA` node.
 *
 * @param data Raw CDATA content (NULL is stored as `""`).
 * @return Newly allocated @c xml_node payload pointer, or NULL on OOM.
 */
xml_node *xml_new_cdata(const char *data)
{
    return xml_alloc_node(XML_CDATA, NULL, (data != NULL) ? data : "");
}

/**
 * @brief Allocate a detached `XML_COMMENT` node.
 *
 * @param text Comment text (NULL is stored as `""`).
 * @return Newly allocated @c xml_node payload pointer, or NULL on OOM.
 */
xml_node *xml_new_comment(const char *text)
{
    return xml_alloc_node(XML_COMMENT, NULL, (text != NULL) ? text : "");
}

/**
 * @brief Allocate a detached `XML_PI` processing instruction node.
 *
 * @param target Non-empty NUL-terminated processing instruction target.
 * @param data   Optional instruction payload (NULL is stored as `""`).
 * @return Newly allocated @c xml_node payload pointer, or NULL on invalid input or OOM.
 */
xml_node *xml_new_pi(const char *target, const char *data)
{
    if (target == NULL || *target == '\0') {
        return NULL;
    }
    return xml_alloc_node(XML_PI, target, (data != NULL) ? data : "");
}

/**
 * @brief Release any @c sbuf strings owned by @p ptr and return the @c dom_node to its slab pool.
 *
 * @param ptr Pointer to an @c xml_node payload (NULL-safe).
 */
void xml_freenode(void *ptr)
{
    xml_node *xn = (xml_node *)ptr;

    if (xn != NULL) {
        if (xn->name != NULL) {
            sbuf_kill(xn->name);
            xn->name = NULL;
        }
        if (xn->value != NULL) {
            sbuf_kill(xn->value);
            xn->value = NULL;
        }
        dom_freenode(xn);
    }
}

void xml_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    xml_freenode(ptr);
}

/**
 * @brief Destroy an entire XML @c dom_tree and all contained @c xml_node payloads.
 *
 * @param doc Target XML DOM tree to destroy (NULL-safe).
 */
void xml_kill(dom_tree *doc)
{
    if (doc != NULL) {
        dom_kill(doc, xml_freenode_cb, NULL);
    }
}

/****************************************************************************
 * DOM navigation, attribute access, and mutation helpers
 ****************************************************************************/

/**
 * @brief Return the root `XML_ELEMENT` node of an XML DOM tree.
 *
 * @param doc Source XML DOM tree.
 * @return Root @c xml_node pointer, or NULL if @p doc is NULL or empty.
 */
xml_node *xml_root(const dom_tree *doc)
{
    return (doc != NULL) ? (xml_node *)dom_root(doc) : NULL;
}

/**
 * @brief Return the first `XML_ATTRIBUTE` child node of @p elem.
 *
 * @param elem Target `XML_ELEMENT` node.
 * @return First attribute @c xml_node, or NULL if @p elem has no attributes.
 */
xml_node *xml_first_attr(const xml_node *elem)
{
    xml_node *child;

    if (elem == NULL || elem->type != XML_ELEMENT) {
        return NULL;
    }

    for (child = (xml_node *)dom_first_child(elem);
         child != NULL;
         child = (xml_node *)dom_next_sibling(child)) {
        if (child->type == XML_ATTRIBUTE) {
            return child;
        }
    }

    return NULL;
}

/**
 * @brief Return the next `XML_ATTRIBUTE` sibling following @p attr.
 *
 * @param attr Current `XML_ATTRIBUTE` node.
 * @return Next attribute @c xml_node, or NULL if none remain.
 */
xml_node *xml_next_attr(const xml_node *attr)
{
    xml_node *sib;

    if (attr == NULL || attr->type != XML_ATTRIBUTE) {
        return NULL;
    }

    for (sib = (xml_node *)dom_next_sibling(attr);
         sib != NULL;
         sib = (xml_node *)dom_next_sibling(sib)) {
        if (sib->type == XML_ATTRIBUTE) {
            return sib;
        }
    }

    return NULL;
}

/**
 * @brief Find an attribute node on @p elem by exact attribute name.
 *
 * @param elem Target `XML_ELEMENT` node.
 * @param name NUL-terminated attribute name to look up.
 * @return Matching `XML_ATTRIBUTE` node, or NULL if not found.
 */
xml_node *xml_get_attr(const xml_node *elem, const char *name)
{
    xml_node *attr;

    if (elem == NULL || elem->type != XML_ELEMENT || name == NULL) {
        return NULL;
    }

    for (attr = xml_first_attr(elem); attr != NULL; attr = xml_next_attr(attr)) {
        if (attr->name != NULL && sbuf_cmp_cstr(attr->name, name) == 0) {
            return attr;
        }
    }

    return NULL;
}

/**
 * @brief Retrieve the NUL-terminated string value of an attribute on @p elem.
 *
 * @param elem     Target `XML_ELEMENT` node.
 * @param name     NUL-terminated attribute name to look up.
 * @param fallback Value returned if the attribute is not present.
 * @return NUL-terminated attribute value, or @p fallback.
 */
const char *xml_get_attr_cstr(const xml_node *elem, const char *name,
                              const char *fallback)
{
    xml_node *attr = xml_get_attr(elem, name);

    if (attr == NULL || attr->value == NULL) {
        return fallback;
    }
    return sbuf_cstr(attr->value);
}

/**
 * @brief Create or update an attribute on @p elem inside @p doc.
 *
 * @param doc   Owning XML DOM tree.
 * @param elem  Target `XML_ELEMENT` node.
 * @param name  Non-empty NUL-terminated attribute name.
 * @param value Attribute value string (NULL is stored as `""`).
 * @return Created or updated `XML_ATTRIBUTE` node, or NULL on error.
 */
xml_node *xml_set_attr(dom_tree *doc, xml_node *elem,
                       const char *name, const char *value)
{
    xml_node *existing;
    xml_node *last_attr;
    xml_node *it;
    xml_node *attr;

    if (doc == NULL || elem == NULL || elem->type != XML_ELEMENT ||
        name == NULL || *name == '\0') {
        return NULL;
    }

    existing = NULL;
    last_attr = NULL;
    for (it = xml_first_attr(elem); it != NULL; it = xml_next_attr(it)) {
        last_attr = it;
        if (existing == NULL && it->name != NULL && sbuf_cmp_cstr(it->name, name) == 0) {
            existing = it;
        }
    }

    if (existing != NULL) {
        if (existing->value == NULL) {
            existing->value = sbuf_from_cstr((value != NULL) ? value : "");
            return (existing->value != NULL) ? existing : NULL;
        }
        sbuf_clear(existing->value);
        if (value != NULL && sbuf_append_cstr(existing->value, value) != 0) {
            return NULL;
        }
        return existing;
    }

    attr = xml_new_attr(name, value);
    if (attr == NULL) {
        return NULL;
    }

    if (last_attr != NULL) {
        if (dom_insert_after(doc, last_attr, attr) == NULL) {
            xml_freenode(attr);
            return NULL;
        }
    } else {
        if (dom_prepend_child(doc, elem, attr) == NULL) {
            xml_freenode(attr);
            return NULL;
        }
    }

    return attr;
}

/**
 * @brief Remove and free a named attribute from @p elem inside @p doc.
 *
 * @param doc  Owning XML DOM tree.
 * @param elem Target `XML_ELEMENT` node.
 * @param name NUL-terminated attribute name to remove.
 * @return `0` on success, or `-1` if the attribute or arguments are invalid.
 */
int xml_remove_attr(dom_tree *doc, xml_node *elem, const char *name)
{
    xml_node *attr;

    attr = xml_get_attr(elem, name);
    if (attr == NULL) {
        return -1;
    }

    return dom_delete(doc, attr, xml_freenode_cb, NULL);
}

/**
 * @brief Return the first direct child node of type `XML_ELEMENT` under @p parent.
 *
 * @param parent Parent `XML_ELEMENT` node.
 * @return First child element @c xml_node, or NULL if none exists.
 */
xml_node *xml_first_child_elem(const xml_node *parent)
{
    xml_node *child;

    if (parent == NULL || parent->type != XML_ELEMENT) {
        return NULL;
    }

    for (child = (xml_node *)dom_first_child(parent);
         child != NULL;
         child = (xml_node *)dom_next_sibling(child)) {
        if (child->type == XML_ELEMENT) {
            return child;
        }
    }

    return NULL;
}

/**
 * @brief Return the next following sibling node of type `XML_ELEMENT` after @p elem.
 *
 * @param elem Reference @c xml_node.
 * @return Next sibling element @c xml_node, or NULL if none exists.
 */
xml_node *xml_next_sibling_elem(const xml_node *elem)
{
    xml_node *sib;

    if (elem == NULL) {
        return NULL;
    }

    for (sib = (xml_node *)dom_next_sibling(elem);
         sib != NULL;
         sib = (xml_node *)dom_next_sibling(sib)) {
        if (sib->type == XML_ELEMENT) {
            return sib;
        }
    }

    return NULL;
}

/**
 * @brief Find the first direct child element of @p parent with tag name @p tag_name.
 *
 * @param parent   Parent `XML_ELEMENT` node.
 * @param tag_name NUL-terminated child element tag name.
 * @return Matching child `XML_ELEMENT` node, or NULL if not found.
 */
xml_node *xml_find_elem(const xml_node *parent, const char *tag_name)
{
    xml_node *child;

    if (parent == NULL || tag_name == NULL) {
        return NULL;
    }

    for (child = xml_first_child_elem(parent);
         child != NULL;
         child = xml_next_sibling_elem(child)) {
        if (child->name != NULL && sbuf_cmp_cstr(child->name, tag_name) == 0) {
            return child;
        }
    }

    return NULL;
}

/**
 * @brief Append all direct `XML_TEXT` and `XML_CDATA` child contents of @p elem into @p out.
 *
 * @param elem Source @c xml_node.
 * @param out  Destination @c sbuf buffer (appended to).
 * @return `0` on success, or `-1` on NULL arguments or allocation failure.
 */
int xml_elem_text(const xml_node *elem, sbuf *out)
{
    const xml_node *child;

    if (elem == NULL || out == NULL) {
        return -1;
    }

    for (child = (const xml_node *)dom_first_child(elem);
         child != NULL;
         child = (const xml_node *)dom_next_sibling(child)) {
        if ((child->type == XML_TEXT || child->type == XML_CDATA) &&
            child->value != NULL) {
            if (sbuf_append_sbuf(out, child->value) != 0) {
                return -1;
            }
        }
    }

    return 0;
}

/**
 * @brief Return the NUL-terminated string of the first direct `XML_TEXT` or `XML_CDATA` child of @p elem.
 *
 * @param elem     Source @c xml_node.
 * @param fallback Value returned if @p elem has no text or CDATA child.
 * @return NUL-terminated text pointer, or @p fallback.
 */
const char *xml_elem_text_cstr(const xml_node *elem, const char *fallback)
{
    const xml_node *child;

    if (elem == NULL) {
        return fallback;
    }

    for (child = (const xml_node *)dom_first_child(elem);
         child != NULL;
         child = (const xml_node *)dom_next_sibling(child)) {
        if ((child->type == XML_TEXT || child->type == XML_CDATA) &&
            child->value != NULL) {
            return sbuf_cstr(child->value);
        }
    }

    return fallback;
}

/****************************************************************************
 * DOM serialization and directory-style tree dump
 ****************************************************************************/
static int xml_escape_sbuf(sbuf *out, const sbuf *src, int in_attr)
{
    const char *p;
    size_t len;
    size_t i;
    size_t run_start;
    unsigned char ch;

    if (src == NULL) {
        return 0;
    }

    p = sbuf_cstr(src);
    len = sbuf_len(src);
    run_start = 0;

    for (i = 0; i < len; i++) {
        ch = (unsigned char)p[i];
        if (ch == '&' || ch == '<' || ch == '>' || (in_attr && ch == '"')) {
            if (i > run_start &&
                sbuf_append_mem(out, p + run_start, i - run_start) != 0) {
                return -1;
            }
            switch (ch) {
                case '&':
                    if (sbuf_append_cstr(out, "&amp;") != 0) {
                        return -1;
                    }
                    break;
                case '<':
                    if (sbuf_append_cstr(out, "&lt;") != 0) {
                        return -1;
                    }
                    break;
                case '>':
                    if (sbuf_append_cstr(out, "&gt;") != 0) {
                        return -1;
                    }
                    break;
                default:
                    if (sbuf_append_cstr(out, "&quot;") != 0) {
                        return -1;
                    }
                    break;
            }
            run_start = i + 1;
        }
    }

    if (len > run_start &&
        sbuf_append_mem(out, p + run_start, len - run_start) != 0) {
        return -1;
    }

    return 0;
}

static int xml_append_indent(sbuf *out, size_t depth)
{
    size_t i;

    for (i = 0; i < depth; i++) {
        if (sbuf_append_cstr(out, "  ") != 0) {
            return -1;
        }
    }
    return 0;
}

static int xml_serialize_node(const xml_node *node, sbuf *out,
                              int pretty, size_t depth)
{
    const xml_node *child;
    size_t content_count;
    const xml_node *single_content;

    if (node == NULL) {
        return 0;
    }

    switch (node->type) {
        case XML_ELEMENT:
            if (pretty && depth > 0 && xml_append_indent(out, depth) != 0) {
                return -1;
            }
            if (sbuf_append_char(out, '<') != 0 ||
                sbuf_append_sbuf(out, node->name) != 0) {
                return -1;
            }

            /* emit all XML_ATTRIBUTE child nodes first */
            content_count = 0;
            single_content = NULL;
            for (child = (const xml_node *)dom_first_child(node);
                 child != NULL;
                 child = (const xml_node *)dom_next_sibling(child)) {
                if (child->type == XML_ATTRIBUTE) {
                    if (sbuf_append_char(out, ' ') != 0 ||
                        sbuf_append_sbuf(out, child->name) != 0 ||
                        sbuf_append_cstr(out, "=\"") != 0 ||
                        xml_escape_sbuf(out, child->value, 1) != 0 ||
                        sbuf_append_char(out, '"') != 0) {
                        return -1;
                    }
                } else {
                    content_count++;
                    single_content = child;
                }
            }

            if (content_count == 0) {
                return sbuf_append_cstr(out, "/>");
            }

            if (sbuf_append_char(out, '>') != 0) {
                return -1;
            }

            /* keep single leaf text/CDATA inline even in pretty mode */
            if (content_count == 1 &&
                (single_content->type == XML_TEXT || single_content->type == XML_CDATA)) {
                if (xml_serialize_node(single_content, out, 0, depth + 1) != 0) {
                    return -1;
                }
            } else {
                if (pretty && sbuf_append_char(out, '\n') != 0) {
                    return -1;
                }
                for (child = (const xml_node *)dom_first_child(node);
                     child != NULL;
                     child = (const xml_node *)dom_next_sibling(child)) {
                    if (child->type == XML_ATTRIBUTE) {
                        continue;
                    }
                    if (xml_serialize_node(child, out, pretty, depth + 1) != 0) {
                        return -1;
                    }
                    if (pretty && sbuf_append_char(out, '\n') != 0) {
                        return -1;
                    }
                }
                if (pretty && xml_append_indent(out, depth) != 0) {
                    return -1;
                }
            }

            return (sbuf_append_cstr(out, "</") == 0 &&
                    sbuf_append_sbuf(out, node->name) == 0 &&
                    sbuf_append_char(out, '>') == 0) ? 0 : -1;

        case XML_ATTRIBUTE:
            /* standalone attribute serialization fallback */
            return (sbuf_append_sbuf(out, node->name) == 0 &&
                    sbuf_append_cstr(out, "=\"") == 0 &&
                    xml_escape_sbuf(out, node->value, 1) == 0 &&
                    sbuf_append_char(out, '"') == 0) ? 0 : -1;

        case XML_TEXT:
            if (pretty && depth > 0 && xml_append_indent(out, depth) != 0) {
                return -1;
            }
            return xml_escape_sbuf(out, node->value, 0);

        case XML_CDATA:
            if (pretty && depth > 0 && xml_append_indent(out, depth) != 0) {
                return -1;
            }
            return (sbuf_append_cstr(out, "<![CDATA[") == 0 &&
                    (node->value == NULL || sbuf_append_sbuf(out, node->value) == 0) &&
                    sbuf_append_cstr(out, "]]>") == 0) ? 0 : -1;

        case XML_COMMENT:
            if (pretty && depth > 0 && xml_append_indent(out, depth) != 0) {
                return -1;
            }
            return (sbuf_append_cstr(out, "<!--") == 0 &&
                    (node->value == NULL || sbuf_append_sbuf(out, node->value) == 0) &&
                    sbuf_append_cstr(out, "-->") == 0) ? 0 : -1;

        case XML_PI:
            if (pretty && depth > 0 && xml_append_indent(out, depth) != 0) {
                return -1;
            }
            if (sbuf_append_cstr(out, "<?") != 0 ||
                sbuf_append_sbuf(out, node->name) != 0) {
                return -1;
            }
            if (node->value != NULL && sbuf_len(node->value) > 0) {
                if (sbuf_append_char(out, ' ') != 0 ||
                    sbuf_append_sbuf(out, node->value) != 0) {
                    return -1;
                }
            }
            return sbuf_append_cstr(out, "?>");
    }

    return -1;
}

/**
 * @brief Serialize an XML DOM tree into an @c sbuf string buffer.
 *
 * @param doc    Source XML DOM tree.
 * @param out    Destination @c sbuf buffer (appended to).
 * @param pretty Non-zero to emit 2-space indented pretty-printed XML, `0` for compact output.
 * @return `XML_OK` on success, `XML_ERR_INVALID` on NULL arguments, or `XML_ERR_NOMEM`.
 */
int xml_to_sbuf(const dom_tree *doc, sbuf *out, int pretty)
{
    if (doc == NULL || out == NULL) {
        return XML_ERR_INVALID;
    }

    if (xml_serialize_node(xml_root(doc), out, pretty, 0) != 0) {
        return XML_ERR_NOMEM;
    }

    return XML_OK;
}

/**
 * @brief Serialize an XML DOM tree and write it to an open `FILE *` stream.
 *
 * @param doc    Source XML DOM tree.
 * @param fp     Open writable stream.
 * @param pretty Non-zero to emit indented pretty-printed XML with a trailing newline.
 * @return `XML_OK` on success, or a negative `XML_ERR_*` status code on failure.
 */
int xml_dump(const dom_tree *doc, FILE *fp, int pretty)
{
    sbuf *tmp;
    size_t len;
    size_t written;

    if (doc == NULL || fp == NULL) {
        return XML_ERR_INVALID;
    }

    tmp = sbuf_init(256);
    if (tmp == NULL) {
        return XML_ERR_NOMEM;
    }

    if (xml_to_sbuf(doc, tmp, pretty) != XML_OK) {
        sbuf_kill(tmp);
        return XML_ERR_NOMEM;
    }

    len = sbuf_len(tmp);
    written = fwrite(sbuf_cstr(tmp), 1, len, fp);
    sbuf_kill(tmp);

    if (written != len) {
        return XML_ERR_IO;
    }

    if (pretty && fputc('\n', fp) == EOF) {
        return XML_ERR_IO;
    }

    return XML_OK;
}

static void xml_print_dom_node(FILE *fp, const void *ptr, void *user_ctx)
{
    const xml_node *xn = (const xml_node *)ptr;

    (void)user_ctx;

    switch (xn->type) {
        case XML_ELEMENT:
            fprintf(fp, "<%s>", sbuf_cstr(xn->name));
            break;
        case XML_ATTRIBUTE:
            fprintf(fp, "@%s=\"%s\"",
                    sbuf_cstr(xn->name), sbuf_cstr(xn->value));
            break;
        case XML_TEXT:
            fprintf(fp, "#text \"%s\"", sbuf_cstr(xn->value));
            break;
        case XML_CDATA:
            fprintf(fp, "<![CDATA[%s]]>", sbuf_cstr(xn->value));
            break;
        case XML_COMMENT:
            fprintf(fp, "<!-- %s -->", sbuf_cstr(xn->value));
            break;
        case XML_PI:
            fprintf(fp, "<?%s %s?>",
                    sbuf_cstr(xn->name), sbuf_cstr(xn->value));
            break;
    }
}

/**
 * @brief Print an ASCII directory-style hierarchy dump of an XML DOM tree to @p fp.
 *
 * @param doc Source XML DOM tree (NULL-safe).
 * @param fp  Open writable stream (NULL-safe).
 */
void xml_dump_tree(const dom_tree *doc, FILE *fp)
{
    if (doc != NULL && fp != NULL) {
        dom_dump(doc, fp, xml_print_dom_node, NULL);
    }
}

static FILE *xml_fopen_write(const char *filename, const wchar_t *wfilename)
{
    if (filename != NULL) {
        return fopen(filename, "wb");
    }
#if defined(_WIN32)
    if (wfilename != NULL) {
        return _wfopen(wfilename, L"wb");
    }
#else
    (void)wfilename;
#endif
    return NULL;
}

/**
 * @brief Serialize an XML DOM tree and save it to a file on disk.
 *
 * @param doc       Source XML DOM tree.
 * @param filename  Narrow multibyte destination path (checked first if non-NULL).
 * @param wfilename Wide-character destination path used on Windows when @p filename is NULL.
 * @param pretty    Non-zero to emit indented pretty-printed XML, `0` for compact output.
 * @return `XML_OK` on success, or a negative `XML_ERR_*` status code on failure.
 */
int xml_dump_tofile(const dom_tree *doc, const char *filename,
                    const wchar_t *wfilename, int pretty)
{
    FILE *fp;
    int rc;

    if (doc == NULL || (filename == NULL && wfilename == NULL)) {
        return XML_ERR_INVALID;
    }

    fp = xml_fopen_write(filename, wfilename);
    if (fp == NULL) {
        return XML_ERR_IO;
    }

    rc = xml_dump(doc, fp, pretty);
    if (fclose(fp) != 0 && rc == XML_OK) {
        rc = XML_ERR_IO;
    }

    return rc;
}