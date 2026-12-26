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
 * comment-aware CSS stylesheet parser & serializer implementation
 * strict ANSI C (C89/C90), backed by dom.h and sbuf.h
 ******************************************************************************/

#include "libdglib.h"
#include "css.h"

#define CSS_READ_CHUNK 4096

/* character classification bitflags for O(1) table lookup */
#define CSS_CH_WS    0x01u /* ASCII whitespace: ' ', '\t', '\n', '\r', '\f', '\v' */
#define CSS_CH_HWS   0x02u /* Horizontal whitespace: ' ', '\t' */
#define CSS_CH_IDENT 0x04u /* Identifier character: [0-9A-Za-z_-] */

/* at-rule structural categories for sorted table binary search */
#define CSS_AT_STMT   1 /* Statement-only at-rule (must end with ';') */
#define CSS_AT_BLOCK  2 /* Block-structured at-rule (expects '{ ... }') */
#define CSS_AT_EITHER 3 /* Permits either ';' or '{ ... }' (e.g., @layer) */

typedef struct css_parser {
    const char *src;
    size_t len;
    size_t pos;
    size_t line;
    size_t col;
    int options;
    dom_tree *doc;
    css_error *err;
} css_parser;

typedef struct css_at_rule_spec {
    const char *name;
    int kind;
} css_at_rule_spec;

/* 256-entry ASCII character class lookup table */
static const unsigned char css_ctype_tbl[256] = {
    0,0,0,0,0,0,0,0,0,CSS_CH_WS|CSS_CH_HWS,CSS_CH_WS,CSS_CH_WS,CSS_CH_WS,CSS_CH_WS,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    CSS_CH_WS|CSS_CH_HWS,0,0,0,0,0,0,0,0,0,0,0,0,CSS_CH_IDENT,0,0,
    CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,
    CSS_CH_IDENT,CSS_CH_IDENT,0,0,0,0,0,0,
    0,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,
    CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,
    CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,
    CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,0,0,0,0,CSS_CH_IDENT,
    0,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,
    CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,
    CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,
    CSS_CH_IDENT,CSS_CH_IDENT,CSS_CH_IDENT,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,
    0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0
};

/* 256-entry locale-independent ASCII lowercase lookup table */
static const unsigned char css_lower_tbl[256] = {
    0x00,0x01,0x02,0x03,0x04,0x05,0x06,0x07,0x08,0x09,0x0A,0x0B,0x0C,0x0D,0x0E,0x0F,
    0x10,0x11,0x12,0x13,0x14,0x15,0x16,0x17,0x18,0x19,0x1A,0x1B,0x1C,0x1D,0x1E,0x1F,
    0x20,0x21,0x22,0x23,0x24,0x25,0x26,0x27,0x28,0x29,0x2A,0x2B,0x2C,0x2D,0x2E,0x2F,
    0x30,0x31,0x32,0x33,0x34,0x35,0x36,0x37,0x38,0x39,0x3A,0x3B,0x3C,0x3D,0x3E,0x3F,
    0x40,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6A,0x6B,0x6C,0x6D,0x6E,0x6F,
    0x70,0x71,0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x5B,0x5C,0x5D,0x5E,0x5F,
    0x60,0x61,0x62,0x63,0x64,0x65,0x66,0x67,0x68,0x69,0x6A,0x6B,0x6C,0x6D,0x6E,0x6F,
    0x70,0x71,0x72,0x73,0x74,0x75,0x76,0x77,0x78,0x79,0x7A,0x7B,0x7C,0x7D,0x7E,0x7F,
    0x80,0x81,0x82,0x83,0x84,0x85,0x86,0x87,0x88,0x89,0x8A,0x8B,0x8C,0x8D,0x8E,0x8F,
    0x90,0x91,0x92,0x93,0x94,0x95,0x96,0x97,0x98,0x99,0x9A,0x9B,0x9C,0x9D,0x9E,0x9F,
    0xA0,0xA1,0xA2,0xA3,0xA4,0xA5,0xA6,0xA7,0xA8,0xA9,0xAA,0xAB,0xAC,0xAD,0xAE,0xAF,
    0xB0,0xB1,0xB2,0xB3,0xB4,0xB5,0xB6,0xB7,0xB8,0xB9,0xBA,0xBB,0xBC,0xBD,0xBE,0xBF,
    0xC0,0xC1,0xC2,0xC3,0xC4,0xC5,0xC6,0xC7,0xC8,0xC9,0xCA,0xCB,0xCC,0xCD,0xCE,0xCF,
    0xD0,0xD1,0xD2,0xD3,0xD4,0xD5,0xD6,0xD7,0xD8,0xD9,0xDA,0xDB,0xDC,0xDD,0xDE,0xDF,
    0xE0,0xE1,0xE2,0xE3,0xE4,0xE5,0xE6,0xE7,0xE8,0xE9,0xEA,0xEB,0xEC,0xED,0xEE,0xEF,
    0xF0,0xF1,0xF2,0xF3,0xF4,0xF5,0xF6,0xF7,0xF8,0xF9,0xFA,0xFB,0xFC,0xFD,0xFE,0xFF
};

/* strictly sorted table of standard CSS at-rules for iterative binary search */
static const css_at_rule_spec css_at_rule_table[] = {
    { "charset",             CSS_AT_STMT   },
    { "container",           CSS_AT_BLOCK  },
    { "counter-style",       CSS_AT_BLOCK  },
    { "document",            CSS_AT_BLOCK  },
    { "font-face",           CSS_AT_BLOCK  },
    { "font-feature-values", CSS_AT_BLOCK  },
    { "import",              CSS_AT_STMT   },
    { "keyframes",           CSS_AT_BLOCK  },
    { "layer",               CSS_AT_EITHER },
    { "media",               CSS_AT_BLOCK  },
    { "namespace",           CSS_AT_STMT   },
    { "page",                CSS_AT_BLOCK  },
    { "property",            CSS_AT_BLOCK  },
    { "scope",               CSS_AT_BLOCK  },
    { "starting-style",      CSS_AT_BLOCK  },
    { "supports",            CSS_AT_BLOCK  },
    { "viewport",            CSS_AT_BLOCK  }
};

#define CSS_IS_WS(c)    ((css_ctype_tbl[(unsigned char)(c)] & CSS_CH_WS) != 0)
#define CSS_IS_HWS(c)   ((css_ctype_tbl[(unsigned char)(c)] & CSS_CH_HWS) != 0)
#define CSS_IS_IDENT(c) ((css_ctype_tbl[(unsigned char)(c)] & CSS_CH_IDENT) != 0)
#define CSS_TOLOWER(c)  (css_lower_tbl[(unsigned char)(c)])

/****************************************************************************
 * internal error, file-open, binary lookup, and character scanning helpers
 ****************************************************************************/
static void css_set_error(css_error *err, int code, size_t line, size_t col,
                          const char *msg)
{
    if (err == NULL) {
        return;
    }
    err->code = code;
    err->line = line;
    err->col = col;
    if (msg != NULL) {
        strncpy(err->msg, msg, sizeof(err->msg) - 1);
        err->msg[sizeof(err->msg) - 1] = '\0';
    } else {
        err->msg[0] = '\0';
    }
}

static FILE *css_fopen(const char *filename, const wchar_t *wfilename,
                       const char *mode, const wchar_t *wmode)
{
    if (filename != NULL) {
        return fopen(filename, mode);
    }
#if defined(_WIN32)
    if (wfilename != NULL) {
        return _wfopen(wfilename, wmode);
    }
#else
    (void)wfilename;
    (void)wmode;
#endif
    return NULL;
}

static int css_str_icmp(const char *a, const char *b)
{
    unsigned char ca;
    unsigned char cb;

    if (a == NULL || b == NULL) {
        if (a == b) {
            return 0;
        }
        return (a == NULL) ? -1 : 1;
    }

    while (*a != '\0' && *b != '\0') {
        ca = CSS_TOLOWER(*a);
        cb = CSS_TOLOWER(*b);
        if (ca != cb) {
            return (int)ca - (int)cb;
        }
        a++;
        b++;
    }

    return (int)CSS_TOLOWER(*a) - (int)CSS_TOLOWER(*b);
}

static int css_str_ieq(const char *a, const char *b)
{
    return (css_str_icmp(a, b) == 0) ? 1 : 0;
}

/*
 * iterative binary search over sorted standard CSS at-rule metadata table
 */
static int css_lookup_at_rule_spec(const char *name)
{
    size_t lo;
    size_t hi;
    size_t mid;
    int cmp;

    if (name == NULL || name[0] == '\0') {
        return 0;
    }

    lo = 0;
    hi = sizeof(css_at_rule_table) / sizeof(css_at_rule_table[0]);

    while (lo < hi) {
        mid = lo + (hi - lo) / 2;
        cmp = css_str_icmp(name, css_at_rule_table[mid].name);
        if (cmp == 0) {
            return css_at_rule_table[mid].kind;
        }
        if (cmp < 0) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }

    return 0;
}

static void css_advance(css_parser *p)
{
    char ch;

    if (p->pos >= p->len) {
        return;
    }

    ch = p->src[p->pos++];
    if (ch == '\r') {
        if (p->pos < p->len && p->src[p->pos] == '\n') {
            p->pos++;
        }
        p->line++;
        p->col = 1;
    } else if (ch == '\n') {
        p->line++;
        p->col = 1;
    } else {
        p->col++;
    }
}

static void css_skip_ws(css_parser *p)
{
    while (p->pos < p->len && CSS_IS_WS(p->src[p->pos])) {
        css_advance(p);
    }
}

static void css_skip_horiz_ws(css_parser *p)
{
    while (p->pos < p->len && CSS_IS_HWS(p->src[p->pos])) {
        css_advance(p);
    }
}

static int css_looking_at_comment(const css_parser *p)
{
    return (p->pos + 1 < p->len &&
            p->src[p->pos] == '/' &&
            p->src[p->pos + 1] == '*') ? 1 : 0;
}

/*
 * parses a block comment starting at p->pos.
 * if out_text != NULL, appends the raw inner comment text to out_text.
 */
static int css_parse_comment(css_parser *p, sbuf *out_text)
{
    size_t start_line;
    size_t start_col;
    size_t seg_start;

    start_line = p->line;
    start_col = p->col;

    /* consume opening slash-star */
    css_advance(p);
    css_advance(p);

    seg_start = p->pos;
    while (p->pos < p->len) {
        if (p->pos + 1 < p->len &&
            p->src[p->pos] == '*' && p->src[p->pos + 1] == '/') {
            if (out_text != NULL && p->pos > seg_start) {
                if (sbuf_append_mem(out_text, p->src + seg_start,
                                    p->pos - seg_start) != 0) {
                    css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col,
                                  "out of memory while reading comment");
                    return CSS_ERR_NOMEM;
                }
            }
            css_advance(p);
            css_advance(p);
            return CSS_OK;
        }
        if (out_text != NULL && p->src[p->pos] == '\r') {
            if (p->pos > seg_start) {
                if (sbuf_append_mem(out_text, p->src + seg_start,
                                    p->pos - seg_start) != 0) {
                    css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col,
                                  "out of memory while reading comment");
                    return CSS_ERR_NOMEM;
                }
            }
            if (sbuf_append_char(out_text, '\n') != 0) {
                css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col,
                              "out of memory while reading comment");
                return CSS_ERR_NOMEM;
            }
            css_advance(p);
            seg_start = p->pos;
            continue;
        }
        css_advance(p);
    }

    css_set_error(p->err, CSS_ERR_UNCLOSED, start_line, start_col,
                  "unterminated /* ... */ comment");
    return CSS_ERR_UNCLOSED;
}

/*
 * appends a quoted string ("..." or '...') verbatim, preserving backslash escapes
 */
static int css_parse_quoted(css_parser *p, sbuf *out)
{
    char quote;
    size_t start_line;
    size_t start_col;
    size_t seg_start;
    char ch;

    quote = p->src[p->pos];
    start_line = p->line;
    start_col = p->col;

    if (sbuf_append_char(out, quote) != 0) {
        return CSS_ERR_NOMEM;
    }
    css_advance(p);

    seg_start = p->pos;
    while (p->pos < p->len) {
        ch = p->src[p->pos];
        if (ch == '\\') {
            css_advance(p);
            if (p->pos < p->len) {
                css_advance(p);
            }
            continue;
        }

        if (ch == quote) {
            css_advance(p);
            if (sbuf_append_mem(out, p->src + seg_start,
                                p->pos - seg_start) != 0) {
                return CSS_ERR_NOMEM;
            }
            return CSS_OK;
        }

        css_advance(p);
    }

    css_set_error(p->err, CSS_ERR_UNCLOSED, start_line, start_col,
                  "unterminated quoted string");
    return CSS_ERR_UNCLOSED;
}

/*
 * lookahead scanner to distinguish a qualified rule (`selector { ... }`)
 * from a property declaration (`prop: value;` or `prop: value}`) without
 * mutating parser state.
 * returns: '{', ';', '}', or '\0' on EOF / error.
 */
static char css_classify_statement(const css_parser *p)
{
    size_t i;
    int paren_depth;
    int bracket_depth;
    char quote;
    char ch;

    i = p->pos;
    paren_depth = 0;
    bracket_depth = 0;
    quote = '\0';

    while (i < p->len) {
        ch = p->src[i];

        if (quote != '\0') {
            if (ch == '\\' && i + 1 < p->len) {
                i += 2;
                continue;
            }
            if (ch == quote) {
                quote = '\0';
            }
            i++;
            continue;
        }

        if (ch == '\\' && i + 1 < p->len) {
            i += 2;
            continue;
        }

        if (ch == '/' && i + 1 < p->len && p->src[i + 1] == '*') {
            i += 2;
            while (i + 1 < p->len &&
                   !(p->src[i] == '*' && p->src[i + 1] == '/')) {
                i++;
            }
            if (i + 1 >= p->len) {
                return '\0';
            }
            i += 2;
            continue;
        }

        if (ch == '"' || ch == '\'') {
            quote = ch;
            i++;
            continue;
        }

        if (ch == '(') {
            paren_depth++;
        } else if (ch == ')' && paren_depth > 0) {
            paren_depth--;
        } else if (ch == '[') {
            bracket_depth++;
        } else if (ch == ']' && bracket_depth > 0) {
            bracket_depth--;
        } else if (paren_depth == 0 && bracket_depth == 0) {
            if (ch == '{' || ch == ';' || ch == '}') {
                return ch;
            }
        }

        i++;
    }

    return '\0';
}

/****************************************************************************
 * DOM node constructors, destructor, and tree cleanup
 ****************************************************************************/

/**
 * @brief Allocate and initialize a root @ref CSS_STYLESHEET node.
 */
css_node *css_new_stylesheet(void)
{
    css_node *node;

    node = (css_node *)dom_newnode(sizeof(css_node));
    if (node != NULL) {
        node->type = CSS_STYLESHEET;
        node->name = NULL;
        node->value = NULL;
        node->inline_comment = NULL;
        node->important = 0;
        node->is_block = 1;
    }
    return node;
}

/**
 * @brief Allocate and initialize a @ref CSS_RULE node with the given selector.
 */
css_node *css_new_rule(const char *selector)
{
    css_node *node;

    if (selector == NULL) {
        return NULL;
    }

    node = (css_node *)dom_newnode(sizeof(css_node));
    if (node != NULL) {
        node->type = CSS_RULE;
        node->name = sbuf_from_cstr(selector);
        node->value = NULL;
        node->inline_comment = NULL;
        node->important = 0;
        node->is_block = 1;
        if (node->name == NULL) {
            dom_freenode(node);
            return NULL;
        }
    }
    return node;
}

/**
 * @brief Allocate and initialize a @ref CSS_DECLARATION node.
 */
css_node *css_new_declaration(const char *prop, const char *value, int important)
{
    css_node *node;

    if (prop == NULL || value == NULL) {
        return NULL;
    }

    node = (css_node *)dom_newnode(sizeof(css_node));
    if (node != NULL) {
        node->type = CSS_DECLARATION;
        node->name = sbuf_from_cstr(prop);
        node->value = sbuf_from_cstr(value);
        node->inline_comment = NULL;
        node->important = important ? 1 : 0;
        node->is_block = 0;
        if (node->name == NULL || node->value == NULL) {
            css_freenode(node);
            return NULL;
        }
    }
    return node;
}

/**
 * @brief Allocate and initialize a @ref CSS_AT_RULE node.
 */
css_node *css_new_at_rule(const char *name, const char *prelude, int is_block)
{
    css_node *node;

    if (name == NULL) {
        return NULL;
    }

    node = (css_node *)dom_newnode(sizeof(css_node));
    if (node != NULL) {
        node->type = CSS_AT_RULE;
        node->name = sbuf_from_cstr(name);
        node->value = sbuf_from_cstr((prelude != NULL) ? prelude : "");
        node->inline_comment = NULL;
        node->important = 0;
        node->is_block = is_block ? 1 : 0;
        if (node->name == NULL || node->value == NULL) {
            css_freenode(node);
            return NULL;
        }
    }
    return node;
}

/**
 * @brief Allocate and initialize a standalone @ref CSS_COMMENT node.
 */
css_node *css_new_comment(const char *text)
{
    css_node *node;

    node = (css_node *)dom_newnode(sizeof(css_node));
    if (node != NULL) {
        node->type = CSS_COMMENT;
        node->name = NULL;
        node->value = sbuf_from_cstr((text != NULL) ? text : "");
        node->inline_comment = NULL;
        node->important = 0;
        node->is_block = 0;
        if (node->value == NULL) {
            dom_freenode(node);
            return NULL;
        }
    }
    return node;
}

/**
 * @brief Release all buffers owned by a @ref css_node and return it to the pool.
 */
void css_freenode(void *ptr)
{
    css_node *node;

    node = (css_node *)ptr;
    if (node != NULL) {
        if (node->name != NULL) {
            sbuf_kill(node->name);
        }
        if (node->value != NULL) {
            sbuf_kill(node->value);
        }
        if (node->inline_comment != NULL) {
            sbuf_kill(node->inline_comment);
        }
        dom_freenode(node);
    }
}

void css_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    css_freenode(ptr);
}

/**
 * @brief Destroy an entire CSS @c dom_tree and all owned nodes.
 */
void css_kill(dom_tree *doc)
{
    if (doc != NULL) {
        dom_kill(doc, css_freenode_cb, NULL);
    }
}

/****************************************************************************
 * recursive-descent / iterative CSS parser routines
 ****************************************************************************/
static int css_parse_block_body(css_parser *p, css_node *container, int is_root);

/*
 * reads a normalized header string (selector or at-rule prelude) up to `stop1`
 * or `stop2` at depth 0, collapsing whitespace runs and stripping inline comments
 */
static int css_parse_header_text(css_parser *p, sbuf *out, char stop1, char stop2,
                                 char *out_term)
{
    size_t start_line;
    size_t start_col;
    size_t seg_start;
    int paren_depth;
    int bracket_depth;
    int pending_space;
    char ch;
    int rc;

    start_line = p->line;
    start_col = p->col;
    paren_depth = 0;
    bracket_depth = 0;
    pending_space = 0;
    *out_term = '\0';

    while (p->pos < p->len) {
        ch = p->src[p->pos];

        if (css_looking_at_comment(p)) {
            rc = css_parse_comment(p, NULL);
            if (rc != CSS_OK) {
                return rc;
            }
            if (sbuf_len(out) > 0) {
                pending_space = 1;
            }
            continue;
        }

        if (ch == '"' || ch == '\'') {
            if (pending_space && sbuf_len(out) > 0) {
                if (sbuf_append_char(out, ' ') != 0) {
                    return CSS_ERR_NOMEM;
                }
                pending_space = 0;
            }
            rc = css_parse_quoted(p, out);
            if (rc != CSS_OK) {
                return rc;
            }
            continue;
        }

        if (paren_depth == 0 && bracket_depth == 0 &&
            (ch == stop1 || (stop2 != '\0' && ch == stop2))) {
            *out_term = ch;
            return CSS_OK;
        }

        if (CSS_IS_WS(ch)) {
            if (sbuf_len(out) > 0) {
                pending_space = 1;
            }
            css_advance(p);
            continue;
        }

        if (pending_space && sbuf_len(out) > 0) {
            if (sbuf_append_char(out, ' ') != 0) {
                return CSS_ERR_NOMEM;
            }
            pending_space = 0;
        }

        /* scan contiguous non-whitespace, non-comment, non-quote segment */
        seg_start = p->pos;
        while (p->pos < p->len) {
            ch = p->src[p->pos];
            if (ch == '\\') {
                css_advance(p);
                if (p->pos < p->len) {
                    css_advance(p);
                }
                continue;
            }
            if (ch == '"' || ch == '\'' || CSS_IS_WS(ch) ||
                css_looking_at_comment(p)) {
                break;
            }
            if (paren_depth == 0 && bracket_depth == 0 &&
                (ch == stop1 || (stop2 != '\0' && ch == stop2))) {
                break;
            }
            if (ch == '(') {
                paren_depth++;
            } else if (ch == ')' && paren_depth > 0) {
                paren_depth--;
            } else if (ch == '[') {
                bracket_depth++;
            } else if (ch == ']' && bracket_depth > 0) {
                bracket_depth--;
            }
            css_advance(p);
        }

        if (p->pos > seg_start) {
            if (sbuf_append_mem(out, p->src + seg_start,
                                p->pos - seg_start) != 0) {
                return CSS_ERR_NOMEM;
            }
        }
    }

    if (paren_depth != 0 || bracket_depth != 0) {
        css_set_error(p->err, CSS_ERR_UNCLOSED, start_line, start_col,
                      "unterminated '(' or '[' in header");
        return CSS_ERR_UNCLOSED;
    }

    return CSS_OK;
}

static void css_extract_important(sbuf *val_buf, int *out_important)
{
    const char *s;
    size_t len;
    size_t i;
    const char *kw;
    size_t kw_len;

    *out_important = 0;
    sbuf_trim(val_buf);

    s = sbuf_cstr(val_buf);
    len = sbuf_len(val_buf);
    kw = "important";
    kw_len = 9;

    if (len < kw_len + 1) {
        return;
    }

    /* match trailing "important" (case-insensitive) */
    for (i = 0; i < kw_len; i++) {
        if (CSS_TOLOWER(s[len - kw_len + i]) != (unsigned char)kw[i]) {
            return;
        }
    }

    /* skip optional whitespace between '!' and "important" */
    i = len - kw_len;
    while (i > 0 && CSS_IS_WS(s[i - 1])) {
        i--;
    }

    if (i > 0 && s[i - 1] == '!') {
        *out_important = 1;
        sbuf_truncate(val_buf, i - 1);
        sbuf_trim(val_buf);
    }
}

static int css_parse_at_rule(css_parser *p, css_node *container)
{
    size_t start_line;
    size_t start_col;
    size_t id_start;
    sbuf *name_buf;
    sbuf *prelude_buf;
    css_node *at_node;
    char term;
    int spec;
    int rc;

    start_line = p->line;
    start_col = p->col;

    /* consume '@' */
    css_advance(p);

    name_buf = sbuf_init(0);
    prelude_buf = sbuf_init(0);
    if (name_buf == NULL || prelude_buf == NULL) {
        sbuf_kill(name_buf);
        sbuf_kill(prelude_buf);
        css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col, "out of memory");
        return CSS_ERR_NOMEM;
    }

    /* read at-rule keyword (e.g. media, keyframes, import, font-face) */
    id_start = p->pos;
    while (p->pos < p->len && CSS_IS_IDENT(p->src[p->pos])) {
        css_advance(p);
    }
    if (p->pos > id_start) {
        if (sbuf_append_mem(name_buf, p->src + id_start,
                            p->pos - id_start) != 0) {
            sbuf_kill(name_buf);
            sbuf_kill(prelude_buf);
            css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col, "out of memory");
            return CSS_ERR_NOMEM;
        }
    }

    if (sbuf_len(name_buf) == 0) {
        sbuf_kill(name_buf);
        sbuf_kill(prelude_buf);
        css_set_error(p->err, CSS_ERR_SYNTAX, start_line, start_col,
                      "expected identifier after '@'");
        return CSS_ERR_SYNTAX;
    }

    spec = css_lookup_at_rule_spec(sbuf_cstr(name_buf));

    term = '\0';
    rc = css_parse_header_text(p, prelude_buf, ';', '{', &term);
    if (rc != CSS_OK) {
        sbuf_kill(name_buf);
        sbuf_kill(prelude_buf);
        if (rc == CSS_ERR_NOMEM) {
            css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col, "out of memory");
        } else if (p->err != NULL && p->err->code == CSS_OK) {
            css_set_error(p->err, rc, p->line, p->col, "error parsing @rule");
        }
        return rc;
    }

    sbuf_trim(prelude_buf);

    if (term == ';') {
        css_advance(p);
        at_node = css_new_at_rule(sbuf_cstr(name_buf), sbuf_cstr(prelude_buf), 0);
        sbuf_kill(name_buf);
        sbuf_kill(prelude_buf);
        if (at_node == NULL) {
            css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col, "out of memory");
            return CSS_ERR_NOMEM;
        }
        if (dom_append_child(p->doc, container, at_node) == NULL) {
            css_freenode(at_node);
            css_set_error(p->err, CSS_ERR_INVALID, p->line, p->col,
                          "failed to attach @rule node");
            return CSS_ERR_INVALID;
        }
        return CSS_OK;
    }

    if (term == '{') {
        if (spec == CSS_AT_STMT) {
            sbuf_kill(name_buf);
            sbuf_kill(prelude_buf);
            css_set_error(p->err, CSS_ERR_SYNTAX, start_line, start_col,
                          "statement @rule cannot have a '{ ... }' block");
            return CSS_ERR_SYNTAX;
        }
        css_advance(p);
        at_node = css_new_at_rule(sbuf_cstr(name_buf), sbuf_cstr(prelude_buf), 1);
        sbuf_kill(name_buf);
        sbuf_kill(prelude_buf);
        if (at_node == NULL) {
            css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col, "out of memory");
            return CSS_ERR_NOMEM;
        }
        if (dom_append_child(p->doc, container, at_node) == NULL) {
            css_freenode(at_node);
            css_set_error(p->err, CSS_ERR_INVALID, p->line, p->col,
                          "failed to attach @rule node");
            return CSS_ERR_INVALID;
        }
        return css_parse_block_body(p, at_node, 0);
    }

    sbuf_kill(name_buf);
    sbuf_kill(prelude_buf);
    css_set_error(p->err, CSS_ERR_UNCLOSED, start_line, start_col,
                  "unterminated @rule (expected ';' or '{')");
    return CSS_ERR_UNCLOSED;
}

static int css_parse_rule(css_parser *p, css_node *container)
{
    size_t start_line;
    size_t start_col;
    sbuf *sel_buf;
    css_node *rule_node;
    char term;
    int rc;

    start_line = p->line;
    start_col = p->col;

    sel_buf = sbuf_init(0);
    if (sel_buf == NULL) {
        css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col, "out of memory");
        return CSS_ERR_NOMEM;
    }

    term = '\0';
    rc = css_parse_header_text(p, sel_buf, '{', '\0', &term);
    if (rc != CSS_OK) {
        sbuf_kill(sel_buf);
        if (rc == CSS_ERR_NOMEM) {
            css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col, "out of memory");
        } else if (p->err != NULL && p->err->code == CSS_OK) {
            css_set_error(p->err, rc, p->line, p->col, "error parsing selector");
        }
        return rc;
    }

    sbuf_trim(sel_buf);
    if (term != '{' || sbuf_len(sel_buf) == 0) {
        sbuf_kill(sel_buf);
        css_set_error(p->err, CSS_ERR_SYNTAX, start_line, start_col,
                      "invalid or empty rule selector");
        return CSS_ERR_SYNTAX;
    }

    /* consume '{' */
    css_advance(p);

    rule_node = css_new_rule(sbuf_cstr(sel_buf));
    sbuf_kill(sel_buf);
    if (rule_node == NULL) {
        css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col, "out of memory");
        return CSS_ERR_NOMEM;
    }

    if (dom_append_child(p->doc, container, rule_node) == NULL) {
        css_freenode(rule_node);
        css_set_error(p->err, CSS_ERR_INVALID, p->line, p->col,
                      "failed to attach rule node");
        return CSS_ERR_INVALID;
    }

    return css_parse_block_body(p, rule_node, 0);
}

static int css_parse_declaration(css_parser *p, css_node *container)
{
    size_t start_line;
    size_t start_col;
    size_t seg_start;
    sbuf *prop_buf;
    sbuf *val_buf;
    sbuf *inline_cmt;
    css_node *decl_node;
    int paren_depth;
    int bracket_depth;
    int important;
    int found_colon;
    int consumed_semi;
    char ch;
    int rc;

    start_line = p->line;
    start_col = p->col;

    prop_buf = sbuf_init(0);
    val_buf = sbuf_init(0);
    if (prop_buf == NULL || val_buf == NULL) {
        sbuf_kill(prop_buf);
        sbuf_kill(val_buf);
        css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col, "out of memory");
        return CSS_ERR_NOMEM;
    }

    /* 1. Read property name up to ':' */
    found_colon = 0;
    while (p->pos < p->len) {
        ch = p->src[p->pos];

        if (css_looking_at_comment(p)) {
            rc = css_parse_comment(p, NULL);
            if (rc != CSS_OK) {
                sbuf_kill(prop_buf);
                sbuf_kill(val_buf);
                return rc;
            }
            continue;
        }

        if (ch == ':') {
            css_advance(p);
            found_colon = 1;
            break;
        }

        if (ch == ';' || ch == '}' || ch == '{') {
            break;
        }

        seg_start = p->pos;
        while (p->pos < p->len) {
            ch = p->src[p->pos];
            if (ch == '\\') {
                css_advance(p);
                if (p->pos < p->len) {
                    css_advance(p);
                }
                continue;
            }
            if (ch == ':' || ch == ';' || ch == '}' || ch == '{' ||
                css_looking_at_comment(p)) {
                break;
            }
            css_advance(p);
        }

        if (p->pos > seg_start) {
            if (sbuf_append_mem(prop_buf, p->src + seg_start,
                                p->pos - seg_start) != 0) {
                sbuf_kill(prop_buf);
                sbuf_kill(val_buf);
                css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col,
                              "out of memory");
                return CSS_ERR_NOMEM;
            }
        }
    }

    sbuf_trim(prop_buf);
    if (!found_colon || sbuf_len(prop_buf) == 0) {
        sbuf_kill(prop_buf);
        sbuf_kill(val_buf);
        css_set_error(p->err, CSS_ERR_SYNTAX, start_line, start_col,
                      "malformed declaration (expected 'property: value;')");
        return CSS_ERR_SYNTAX;
    }

    /* 2. Read property value up to ';' or '}' at depth 0 */
    paren_depth = 0;
    bracket_depth = 0;
    consumed_semi = 0;

    while (p->pos < p->len) {
        ch = p->src[p->pos];

        if (css_looking_at_comment(p)) {
            rc = css_parse_comment(p, NULL);
            if (rc != CSS_OK) {
                sbuf_kill(prop_buf);
                sbuf_kill(val_buf);
                return rc;
            }
            if (sbuf_len(val_buf) > 0) {
                if (sbuf_append_char(val_buf, ' ') != 0) {
                    sbuf_kill(prop_buf);
                    sbuf_kill(val_buf);
                    css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col,
                                  "out of memory");
                    return CSS_ERR_NOMEM;
                }
            }
            continue;
        }

        if (ch == '"' || ch == '\'') {
            rc = css_parse_quoted(p, val_buf);
            if (rc != CSS_OK) {
                sbuf_kill(prop_buf);
                sbuf_kill(val_buf);
                if (rc == CSS_ERR_NOMEM) {
                    css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col,
                                  "out of memory");
                } else if (p->err != NULL && p->err->code == CSS_OK) {
                    css_set_error(p->err, rc, p->line, p->col,
                                  "unterminated string");
                }
                return rc;
            }
            continue;
        }

        if (paren_depth == 0 && bracket_depth == 0) {
            if (ch == ';') {
                css_advance(p);
                consumed_semi = 1;
                break;
            }
            if (ch == '}') {
                /* leave '}' in stream so enclosing block closes cleanly */
                break;
            }
        }

        seg_start = p->pos;
        while (p->pos < p->len) {
            ch = p->src[p->pos];
            if (ch == '\\') {
                css_advance(p);
                if (p->pos < p->len) {
                    css_advance(p);
                }
                continue;
            }
            if (ch == '"' || ch == '\'' || css_looking_at_comment(p)) {
                break;
            }
            if (paren_depth == 0 && bracket_depth == 0 &&
                (ch == ';' || ch == '}')) {
                break;
            }
            if (ch == '(') {
                paren_depth++;
            } else if (ch == ')' && paren_depth > 0) {
                paren_depth--;
            } else if (ch == '[') {
                bracket_depth++;
            } else if (ch == ']' && bracket_depth > 0) {
                bracket_depth--;
            }
            css_advance(p);
        }

        if (p->pos > seg_start) {
            if (sbuf_append_mem(val_buf, p->src + seg_start,
                                p->pos - seg_start) != 0) {
                sbuf_kill(prop_buf);
                sbuf_kill(val_buf);
                css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col,
                              "out of memory");
                return CSS_ERR_NOMEM;
            }
        }
    }

    if (paren_depth != 0 || bracket_depth != 0) {
        sbuf_kill(prop_buf);
        sbuf_kill(val_buf);
        css_set_error(p->err, CSS_ERR_UNCLOSED, start_line, start_col,
                      "unterminated '(' or '[' in property value");
        return CSS_ERR_UNCLOSED;
    }

    css_extract_important(val_buf, &important);

    /* 3. Capture optional same-line trailing comment after ';' */
    inline_cmt = NULL;
    if (consumed_semi) {
        css_skip_horiz_ws(p);
        if (css_looking_at_comment(p)) {
            if (!(p->options & CSS_OPT_STRIP_COMMENTS)) {
                inline_cmt = sbuf_init(0);
                if (inline_cmt == NULL) {
                    sbuf_kill(prop_buf);
                    sbuf_kill(val_buf);
                    css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col,
                                  "out of memory");
                    return CSS_ERR_NOMEM;
                }
            }
            rc = css_parse_comment(p, inline_cmt);
            if (rc != CSS_OK) {
                sbuf_kill(inline_cmt);
                sbuf_kill(prop_buf);
                sbuf_kill(val_buf);
                return rc;
            }
        }
    }

    decl_node = css_new_declaration(sbuf_cstr(prop_buf), sbuf_cstr(val_buf),
                                    important);
    sbuf_kill(prop_buf);
    sbuf_kill(val_buf);

    if (decl_node == NULL) {
        sbuf_kill(inline_cmt);
        css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col, "out of memory");
        return CSS_ERR_NOMEM;
    }

    decl_node->inline_comment = inline_cmt;
    if (dom_append_child(p->doc, container, decl_node) == NULL) {
        css_freenode(decl_node);
        css_set_error(p->err, CSS_ERR_INVALID, p->line, p->col,
                      "failed to attach declaration node");
        return CSS_ERR_INVALID;
    }

    return CSS_OK;
}

static int css_parse_block_body(css_parser *p, css_node *container, int is_root)
{
    sbuf *cmt_buf;
    css_node *cmt_node;
    char kind;
    int rc;

    while (p->pos < p->len) {
        css_skip_ws(p);
        if (p->pos >= p->len) {
            break;
        }

        if (p->src[p->pos] == '}') {
            if (is_root) {
                css_set_error(p->err, CSS_ERR_SYNTAX, p->line, p->col,
                              "unexpected '}' at stylesheet top level");
                return CSS_ERR_SYNTAX;
            }
            css_advance(p);
            return CSS_OK;
        }

        if (p->src[p->pos] == ';') {
            css_advance(p);
            continue;
        }

        if (css_looking_at_comment(p)) {
            cmt_buf = NULL;
            if (!(p->options & CSS_OPT_STRIP_COMMENTS)) {
                cmt_buf = sbuf_init(0);
                if (cmt_buf == NULL) {
                    css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col,
                                  "out of memory");
                    return CSS_ERR_NOMEM;
                }
            }
            rc = css_parse_comment(p, cmt_buf);
            if (rc != CSS_OK) {
                sbuf_kill(cmt_buf);
                return rc;
            }
            if (cmt_buf != NULL) {
                cmt_node = css_new_comment(sbuf_cstr(cmt_buf));
                sbuf_kill(cmt_buf);
                if (cmt_node == NULL) {
                    css_set_error(p->err, CSS_ERR_NOMEM, p->line, p->col,
                                  "out of memory");
                    return CSS_ERR_NOMEM;
                }
                if (dom_append_child(p->doc, container, cmt_node) == NULL) {
                    css_freenode(cmt_node);
                    css_set_error(p->err, CSS_ERR_INVALID, p->line, p->col,
                                  "failed to attach comment node");
                    return CSS_ERR_INVALID;
                }
            }
            continue;
        }

        if (p->src[p->pos] == '@') {
            rc = css_parse_at_rule(p, container);
            if (rc != CSS_OK) {
                return rc;
            }
            continue;
        }

        kind = css_classify_statement(p);
        if (kind == '{') {
            rc = css_parse_rule(p, container);
            if (rc != CSS_OK) {
                return rc;
            }
        } else if (kind == ';' || kind == '}') {
            if (is_root) {
                css_set_error(p->err, CSS_ERR_SYNTAX, p->line, p->col,
                              "property declaration outside rule block");
                return CSS_ERR_SYNTAX;
            }
            rc = css_parse_declaration(p, container);
            if (rc != CSS_OK) {
                return rc;
            }
        } else {
            css_set_error(p->err, CSS_ERR_UNCLOSED, p->line, p->col,
                          "unexpected end of stylesheet");
            return CSS_ERR_UNCLOSED;
        }
    }

    if (!is_root) {
        css_set_error(p->err, CSS_ERR_UNCLOSED, p->line, p->col,
                      "unclosed '{' block before end of stylesheet");
        return CSS_ERR_UNCLOSED;
    }

    return CSS_OK;
}

/****************************************************************************
 * public parsing entry points
 ****************************************************************************/

/**
 * @brief Parse an in-memory CSS buffer into a hierarchical @c dom_tree.
 */
dom_tree *css_parse_str(const char *src, size_t len, int options, css_error *err)
{
    css_parser p;
    css_node *root;
    int rc;

    if (err != NULL) {
        css_set_error(err, CSS_OK, 1, 1, "");
    }

    if (src == NULL && len > 0) {
        css_set_error(err, CSS_ERR_INVALID, 1, 1, "NULL CSS source buffer");
        return NULL;
    }

    memset(&p, 0, sizeof(p));
    p.src = (src != NULL) ? src : "";
    p.len = len;
    p.pos = 0;
    p.line = 1;
    p.col = 1;
    p.options = options;
    p.err = err;

    /* skip optional UTF-8 BOM */
    if (p.len >= 3 &&
        (unsigned char)p.src[0] == 0xEF &&
        (unsigned char)p.src[1] == 0xBB &&
        (unsigned char)p.src[2] == 0xBF) {
        p.pos = 3;
    }

    p.doc = dom_init();
    if (p.doc == NULL) {
        css_set_error(err, CSS_ERR_NOMEM, 1, 1, "out of memory");
        return NULL;
    }

    root = css_new_stylesheet();
    if (root == NULL) {
        dom_kill(p.doc, NULL, NULL);
        css_set_error(err, CSS_ERR_NOMEM, 1, 1, "out of memory");
        return NULL;
    }

    if (dom_set_root(p.doc, root) == NULL) {
        css_freenode(root);
        dom_kill(p.doc, NULL, NULL);
        css_set_error(err, CSS_ERR_INVALID, 1, 1, "failed to set stylesheet root");
        return NULL;
    }

    rc = css_parse_block_body(&p, root, 1);
    if (rc != CSS_OK) {
        css_kill(p.doc);
        return NULL;
    }

    return p.doc;
}

/**
 * @brief Read an open @c FILE stream to EOF and parse its contents as CSS.
 */
dom_tree *css_parse_stream(FILE *fp, int options, css_error *err)
{
    sbuf *buf;
    char chunk[CSS_READ_CHUNK];
    size_t nread;
    dom_tree *doc;

    if (err != NULL) {
        css_set_error(err, CSS_OK, 1, 1, "");
    }

    if (fp == NULL) {
        css_set_error(err, CSS_ERR_INVALID, 1, 1, "NULL FILE stream");
        return NULL;
    }

    buf = sbuf_init(CSS_READ_CHUNK);
    if (buf == NULL) {
        css_set_error(err, CSS_ERR_NOMEM, 1, 1, "out of memory");
        return NULL;
    }

    while ((nread = fread(chunk, 1, sizeof(chunk), fp)) > 0) {
        if (sbuf_append_mem(buf, chunk, nread) != 0) {
            sbuf_kill(buf);
            css_set_error(err, CSS_ERR_NOMEM, 1, 1, "out of memory");
            return NULL;
        }
    }

    if (ferror(fp)) {
        sbuf_kill(buf);
        css_set_error(err, CSS_ERR_IO, 1, 1, "I/O error reading CSS stream");
        return NULL;
    }

    doc = css_parse_str(sbuf_cstr(buf), sbuf_len(buf), options, err);
    sbuf_kill(buf);
    return doc;
}

/**
 * @brief Open a CSS file by narrow or wide path and parse it into a @c dom_tree.
 */
dom_tree *css_parse_file(const char *filename, const wchar_t *wfilename,
                         int options, css_error *err)
{
    FILE *fp;
    dom_tree *doc;

    if (err != NULL) {
        css_set_error(err, CSS_OK, 1, 1, "");
    }

    if (filename == NULL && wfilename == NULL) {
        css_set_error(err, CSS_ERR_INVALID, 1, 1, "NULL filename");
        return NULL;
    }

    fp = css_fopen(filename, wfilename, "rb", L"rb");
    if (fp == NULL) {
        css_set_error(err, CSS_ERR_IO, 1, 1, "failed to open CSS file");
        return NULL;
    }

    doc = css_parse_stream(fp, options, err);
    fclose(fp);
    return doc;
}

/****************************************************************************
 * navigation, selector matching, and property query/mutation helpers
 ****************************************************************************/

/**
 * @brief Retrieve the root @ref CSS_STYLESHEET node of @p doc.
 */
css_node *css_root(const dom_tree *doc)
{
    return (doc != NULL) ? (css_node *)dom_root(doc) : NULL;
}

/**
 * @brief Test whether a comma-separated selector list contains @p single_selector.
 */
int css_selector_list_match(const char *selector_list, const char *single_selector)
{
    const char *p;
    const char *seg_start;
    const char *seg_end;
    const char *target_start;
    const char *target_end;
    size_t target_len;
    int paren_depth;
    int bracket_depth;
    char quote;

    if (selector_list == NULL || single_selector == NULL) {
        return 0;
    }

    target_start = single_selector;
    while (*target_start != '\0' && CSS_IS_WS(*target_start)) {
        target_start++;
    }
    target_end = target_start + strlen(target_start);
    while (target_end > target_start && CSS_IS_WS(*(target_end - 1))) {
        target_end--;
    }
    target_len = (size_t)(target_end - target_start);
    if (target_len == 0) {
        return 0;
    }

    p = selector_list;
    seg_start = p;
    paren_depth = 0;
    bracket_depth = 0;
    quote = '\0';

    for (;;) {
        if (*p != '\0') {
            if (quote != '\0') {
                if (*p == '\\' && *(p + 1) != '\0') {
                    p += 2;
                    continue;
                }
                if (*p == quote) {
                    quote = '\0';
                }
                p++;
                continue;
            }
            if (*p == '\\' && *(p + 1) != '\0') {
                p += 2;
                continue;
            }
            if (*p == '"' || *p == '\'') {
                quote = *p;
                p++;
                continue;
            }
            if (*p == '(') {
                paren_depth++;
                p++;
                continue;
            }
            if (*p == ')' && paren_depth > 0) {
                paren_depth--;
                p++;
                continue;
            }
            if (*p == '[') {
                bracket_depth++;
                p++;
                continue;
            }
            if (*p == ']' && bracket_depth > 0) {
                bracket_depth--;
                p++;
                continue;
            }
        }

        if (*p == '\0' || (*p == ',' && paren_depth == 0 && bracket_depth == 0)) {
            while (seg_start < p && CSS_IS_WS(*seg_start)) {
                seg_start++;
            }
            seg_end = p;
            while (seg_end > seg_start && CSS_IS_WS(*(seg_end - 1))) {
                seg_end--;
            }

            if ((size_t)(seg_end - seg_start) == target_len &&
                strncmp(seg_start, target_start, target_len) == 0) {
                return 1;
            }

            if (*p == '\0') {
                break;
            }
            p++;
            seg_start = p;
        } else {
            p++;
        }
    }

    return 0;
}

/**
 * @brief Find the first direct child @ref CSS_RULE under @p scope matching @p selector.
 */
css_node *css_find_rule(const css_node *scope, const char *selector)
{
    css_node *child;

    if (scope == NULL || selector == NULL || selector[0] == '\0') {
        return NULL;
    }

    for (child = (css_node *)dom_first_child(scope);
         child != NULL;
         child = (css_node *)dom_next_sibling(child)) {
        if (child->type == CSS_RULE && child->name != NULL) {
            if (sbuf_cmp_cstr(child->name, selector) == 0 ||
                css_selector_list_match(sbuf_cstr(child->name), selector)) {
                return child;
            }
        }
    }

    return NULL;
}

/**
 * @brief Find the first direct child @ref CSS_AT_RULE under @p scope matching @p name.
 */
css_node *css_find_at_rule(const css_node *scope, const char *name,
                           const char *prelude_substr)
{
    css_node *child;

    if (scope == NULL || name == NULL || name[0] == '\0') {
        return NULL;
    }

    for (child = (css_node *)dom_first_child(scope);
         child != NULL;
         child = (css_node *)dom_next_sibling(child)) {
        if (child->type == CSS_AT_RULE && child->name != NULL &&
            css_str_ieq(sbuf_cstr(child->name), name)) {
            if (prelude_substr == NULL || prelude_substr[0] == '\0') {
                return child;
            }
            if (child->value != NULL &&
                strstr(sbuf_cstr(child->value), prelude_substr) != NULL) {
                return child;
            }
        }
    }

    return NULL;
}

/**
 * @brief Retrieve the effective @ref CSS_DECLARATION node for @p prop inside @p rule_or_at.
 */
css_node *css_get_decl(const css_node *rule_or_at, const char *prop)
{
    css_node *child;
    css_node *found;

    if (rule_or_at == NULL || prop == NULL || prop[0] == '\0') {
        return NULL;
    }

    /* return last matching declaration in block (CSS cascade override) */
    found = NULL;
    for (child = (css_node *)dom_first_child(rule_or_at);
         child != NULL;
         child = (css_node *)dom_next_sibling(child)) {
        if (child->type == CSS_DECLARATION && child->name != NULL &&
            css_str_ieq(sbuf_cstr(child->name), prop)) {
            found = child;
        }
    }

    return found;
}

/**
 * @brief Retrieve the value string of @p prop inside @p rule_or_at, or @p fallback.
 */
const char *css_get_prop(const css_node *rule_or_at, const char *prop,
                         const char *fallback)
{
    css_node *decl;

    decl = css_get_decl(rule_or_at, prop);
    if (decl != NULL && decl->value != NULL) {
        return sbuf_cstr(decl->value);
    }
    return fallback;
}

/**
 * @brief Set or update property @p prop on @p rule_or_at inside @p doc.
 */
css_node *css_set_prop(dom_tree *doc, css_node *rule_or_at,
                       const char *prop, const char *value, int important)
{
    css_node *decl;
    size_t val_len;

    if (doc == NULL || rule_or_at == NULL || prop == NULL || value == NULL) {
        return NULL;
    }

    decl = css_get_decl(rule_or_at, prop);
    if (decl != NULL) {
        /* reserve before clear so existing value stays intact on OOM */
        val_len = strlen(value);
        if (sbuf_reserve(decl->value, val_len) != 0) {
            return NULL;
        }
        sbuf_clear(decl->value);
        if (sbuf_append_mem(decl->value, value, val_len) != 0) {
            return NULL;
        }
        decl->important = important ? 1 : 0;
        return decl;
    }

    decl = css_new_declaration(prop, value, important);
    if (decl == NULL) {
        return NULL;
    }

    if (dom_append_child(doc, rule_or_at, decl) == NULL) {
        css_freenode(decl);
        return NULL;
    }

    return decl;
}

/**
 * @brief Remove all declarations matching @p prop from @p rule_or_at.
 */
int css_remove_prop(dom_tree *doc, css_node *rule_or_at, const char *prop)
{
    css_node *child;
    css_node *next;
    int removed;

    if (doc == NULL || rule_or_at == NULL || prop == NULL || prop[0] == '\0') {
        return -1;
    }

    removed = 0;
    child = (css_node *)dom_first_child(rule_or_at);
    while (child != NULL) {
        next = (css_node *)dom_next_sibling(child);
        if (child->type == CSS_DECLARATION && child->name != NULL &&
            css_str_ieq(sbuf_cstr(child->name), prop)) {
            if (dom_delete(doc, child, css_freenode_cb, NULL) == 0) {
                removed++;
            }
        }
        child = next;
    }

    return (removed > 0) ? 0 : -1;
}

/****************************************************************************
 * serialization (pretty / minified) and directory-style tree dump
 ****************************************************************************/
static int css_write_indent(sbuf *out, int depth)
{
    int i;

    if (depth < 0) {
        depth = 0;
    }
    for (i = 0; i < depth; i++) {
        if (sbuf_append_mem(out, "  ", 2) != 0) {
            return -1;
        }
    }
    return 0;
}

static int css_serialize_node(const css_node *node, sbuf *out, int pretty, int depth)
{
    const css_node *child;
    int rc;

    if (node == NULL) {
        return CSS_OK;
    }

    switch (node->type) {
        case CSS_STYLESHEET:
            for (child = (const css_node *)dom_first_child(node);
                 child != NULL;
                 child = (const css_node *)dom_next_sibling(child)) {
                rc = css_serialize_node(child, out, pretty, depth);
                if (rc != CSS_OK) {
                    return rc;
                }
                if (pretty && dom_next_sibling(child) != NULL &&
                    (child->type == CSS_RULE || child->type == CSS_AT_RULE)) {
                    if (sbuf_append_char(out, '\n') != 0) {
                        return CSS_ERR_NOMEM;
                    }
                }
            }
            return CSS_OK;

        case CSS_COMMENT:
            if (pretty && css_write_indent(out, depth) != 0) {
                return CSS_ERR_NOMEM;
            }
            if (sbuf_append_mem(out, "/*", 2) != 0 ||
                (node->value != NULL && sbuf_append_sbuf(out, node->value) != 0) ||
                sbuf_append_mem(out, "*/", 2) != 0) {
                return CSS_ERR_NOMEM;
            }
            if (pretty && sbuf_append_char(out, '\n') != 0) {
                return CSS_ERR_NOMEM;
            }
            return CSS_OK;

        case CSS_RULE:
            if (pretty && css_write_indent(out, depth) != 0) {
                return CSS_ERR_NOMEM;
            }
            if ((node->name != NULL && sbuf_append_sbuf(out, node->name) != 0) ||
                sbuf_append_mem(out, pretty ? " {\n" : "{", pretty ? 3 : 1) != 0) {
                return CSS_ERR_NOMEM;
            }
            for (child = (const css_node *)dom_first_child(node);
                 child != NULL;
                 child = (const css_node *)dom_next_sibling(child)) {
                rc = css_serialize_node(child, out, pretty, depth + 1);
                if (rc != CSS_OK) {
                    return rc;
                }
            }
            if (pretty && css_write_indent(out, depth) != 0) {
                return CSS_ERR_NOMEM;
            }
            if (sbuf_append_mem(out, pretty ? "}\n" : "}", pretty ? 2 : 1) != 0) {
                return CSS_ERR_NOMEM;
            }
            return CSS_OK;

        case CSS_AT_RULE:
            if (pretty && css_write_indent(out, depth) != 0) {
                return CSS_ERR_NOMEM;
            }
            if (sbuf_append_char(out, '@') != 0 ||
                (node->name != NULL && sbuf_append_sbuf(out, node->name) != 0)) {
                return CSS_ERR_NOMEM;
            }
            if (node->value != NULL && sbuf_len(node->value) > 0) {
                if (sbuf_append_char(out, ' ') != 0 ||
                    sbuf_append_sbuf(out, node->value) != 0) {
                    return CSS_ERR_NOMEM;
                }
            }
            if (!node->is_block) {
                if (sbuf_append_mem(out, pretty ? ";\n" : ";", pretty ? 2 : 1) != 0) {
                    return CSS_ERR_NOMEM;
                }
                return CSS_OK;
            }
            if (sbuf_append_mem(out, pretty ? " {\n" : "{", pretty ? 3 : 1) != 0) {
                return CSS_ERR_NOMEM;
            }
            for (child = (const css_node *)dom_first_child(node);
                 child != NULL;
                 child = (const css_node *)dom_next_sibling(child)) {
                rc = css_serialize_node(child, out, pretty, depth + 1);
                if (rc != CSS_OK) {
                    return rc;
                }
            }
            if (pretty && css_write_indent(out, depth) != 0) {
                return CSS_ERR_NOMEM;
            }
            if (sbuf_append_mem(out, pretty ? "}\n" : "}", pretty ? 2 : 1) != 0) {
                return CSS_ERR_NOMEM;
            }
            return CSS_OK;

        case CSS_DECLARATION:
            if (pretty && css_write_indent(out, depth) != 0) {
                return CSS_ERR_NOMEM;
            }
            if ((node->name != NULL && sbuf_append_sbuf(out, node->name) != 0) ||
                sbuf_append_mem(out, pretty ? ": " : ":", pretty ? 2 : 1) != 0 ||
                (node->value != NULL && sbuf_append_sbuf(out, node->value) != 0)) {
                return CSS_ERR_NOMEM;
            }
            if (node->important) {
                if (sbuf_append_mem(out, pretty ? " !important" : "!important",
                                    pretty ? 11 : 10) != 0) {
                    return CSS_ERR_NOMEM;
                }
            }
            if (sbuf_append_char(out, ';') != 0) {
                return CSS_ERR_NOMEM;
            }
            if (node->inline_comment != NULL) {
                if (sbuf_append_mem(out, pretty ? " /*" : "/*", pretty ? 3 : 2) != 0 ||
                    sbuf_append_sbuf(out, node->inline_comment) != 0 ||
                    sbuf_append_mem(out, "*/", 2) != 0) {
                    return CSS_ERR_NOMEM;
                }
            }
            if (pretty && sbuf_append_char(out, '\n') != 0) {
                return CSS_ERR_NOMEM;
            }
            return CSS_OK;

        default:
            return CSS_ERR_INVALID;
    }
}

/**
 * @brief Serialize the CSS DOM tree @p doc into @p out.
 */
int css_to_sbuf(const dom_tree *doc, sbuf *out, int pretty)
{
    if (doc == NULL || out == NULL) {
        return CSS_ERR_INVALID;
    }

    return css_serialize_node((const css_node *)dom_root(doc), out, pretty, 0);
}

/**
 * @brief Serialize @p doc and write the resulting CSS text to @p fp.
 */
int css_save_stream(const dom_tree *doc, FILE *fp, int pretty)
{
    sbuf *out;
    size_t len;
    int rc;

    if (doc == NULL || fp == NULL) {
        return CSS_ERR_INVALID;
    }

    out = sbuf_init(1024);
    if (out == NULL) {
        return CSS_ERR_NOMEM;
    }

    rc = css_to_sbuf(doc, out, pretty);
    if (rc == CSS_OK) {
        len = sbuf_len(out);
        if (len > 0 && fwrite(sbuf_cstr(out), 1, len, fp) != len) {
            rc = CSS_ERR_IO;
        } else if (fflush(fp) != 0) {
            rc = CSS_ERR_IO;
        }
    }

    sbuf_kill(out);
    return rc;
}

/**
 * @brief Serialize @p doc and save it to a file specified by narrow or wide path.
 */
int css_save_file(const dom_tree *doc, const char *filename,
                  const wchar_t *wfilename, int pretty)
{
    FILE *fp;
    int rc;

    if (doc == NULL || (filename == NULL && wfilename == NULL)) {
        return CSS_ERR_INVALID;
    }

    fp = css_fopen(filename, wfilename, "wb", L"wb");
    if (fp == NULL) {
        return CSS_ERR_IO;
    }

    rc = css_save_stream(doc, fp, pretty);
    if (fclose(fp) != 0 && rc == CSS_OK) {
        rc = CSS_ERR_IO;
    }

    return rc;
}

static void css_print_dom_node(FILE *fp, const void *ptr, void *user_ctx)
{
    const css_node *n;

    (void)user_ctx;
    n = (const css_node *)ptr;
    if (n == NULL) {
        return;
    }

    switch (n->type) {
        case CSS_STYLESHEET:
            fprintf(fp, "[STYLESHEET]");
            break;
        case CSS_RULE:
            fprintf(fp, "[RULE] %s", n->name != NULL ? sbuf_cstr(n->name) : "");
            break;
        case CSS_DECLARATION:
            fprintf(fp, "[DECL] %s: %s%s",
                    n->name != NULL ? sbuf_cstr(n->name) : "",
                    n->value != NULL ? sbuf_cstr(n->value) : "",
                    n->important ? " !important" : "");
            if (n->inline_comment != NULL) {
                fprintf(fp, " /*%s*/", sbuf_cstr(n->inline_comment));
            }
            break;
        case CSS_AT_RULE:
            fprintf(fp, "[AT_RULE] @%s %s%s",
                    n->name != NULL ? sbuf_cstr(n->name) : "",
                    n->value != NULL ? sbuf_cstr(n->value) : "",
                    n->is_block ? " { ... }" : ";");
            break;
        case CSS_COMMENT:
            fprintf(fp, "[COMMENT] /*%s*/", n->value != NULL ? sbuf_cstr(n->value) : "");
            break;
        default:
            fprintf(fp, "[UNKNOWN]");
            break;
    }
}

/**
 * @brief Render an ASCII directory-style diagnostic dump of @p doc to @p fp.
 */
void css_dump_tree(const dom_tree *doc, FILE *fp)
{
    if (doc != NULL && fp != NULL) {
        dom_dump(doc, fp, css_print_dom_node, NULL);
    }
}