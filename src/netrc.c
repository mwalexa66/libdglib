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
 * comment-aware .netrc parser & serializer implementation
 * strict ANSI C (C89/C90), backed by dom.h and sbuf.h
 ******************************************************************************/

#include "libdglib.h"
#include "netrc.h"
#define NETRC_READ_CHUNK 4096

typedef struct netrc_parser {
    const char *src;
    size_t len;
    size_t pos;
    size_t line;
    size_t col;
    int options;
    dom_tree *doc;
    netrc_error *err;
} netrc_parser;

/****************************************************************************
 * internal error, file-open, secure wipe, and character scanning helpers
 ****************************************************************************/
static void netrc_set_error(netrc_error *err, int code, size_t line, size_t col,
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

static FILE *netrc_fopen(const char *filename, const wchar_t *wfilename,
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

static void netrc_wipe_sbuf(sbuf *sb)
{
    volatile char *vp;
    size_t len;
    size_t i;

    if (sb == NULL) {
        return;
    }
    vp = (volatile char *)sbuf_data(sb);
    len = sbuf_len(sb);
    if (vp != NULL) {
        for (i = 0; i < len; i++) {
            vp[i] = '\0';
        }
    }
}

static void netrc_advance(netrc_parser *p)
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

static void netrc_skip_horiz_ws(netrc_parser *p)
{
    while (p->pos < p->len &&
           (p->src[p->pos] == ' ' || p->src[p->pos] == '\t')) {
        netrc_advance(p);
    }
}

static int netrc_at_eol(const netrc_parser *p)
{
    if (p->pos >= p->len) {
        return 1;
    }
    return (p->src[p->pos] == '\n' || p->src[p->pos] == '\r') ? 1 : 0;
}

/*
 * consumes a '#' comment up to (but not including) the line ending.
 * if out_text != NULL, appends the comment text after '#' (stripping one
 * optional leading space for clean round-trip formatting).
 */
static int netrc_read_comment_text(netrc_parser *p, sbuf *out_text)
{
    char ch;

    /* consume '#' */
    netrc_advance(p);

    if (p->pos < p->len && p->src[p->pos] == ' ') {
        netrc_advance(p);
    }

    while (p->pos < p->len && !netrc_at_eol(p)) {
        ch = p->src[p->pos];
        if (out_text != NULL) {
            if (sbuf_append_char(out_text, ch) != 0) {
                netrc_set_error(p->err, NETRC_ERR_NOMEM, p->line, p->col,
                                "out of memory reading comment");
                return NETRC_ERR_NOMEM;
            }
        }
        netrc_advance(p);
    }

    return NETRC_OK;
}

/*
 * reads the next whitespace-delimited (or quoted) token across lines,
 * skipping any '#' comments and blank lines encountered before the token.
 * returns:
 *   1 if a token was read into `out_tok` (with start position in out_line/out_col)
 *   0 on clean EOF
 *  <0 on error
 */
static int netrc_next_token(netrc_parser *p, sbuf *out_tok,
                            size_t *out_line, size_t *out_col)
{
    char ch;
    char quote;
    size_t q_line;
    size_t q_col;

    sbuf_clear(out_tok);

    while (p->pos < p->len) {
        ch = p->src[p->pos];
        if (isspace((unsigned char)ch)) {
            netrc_advance(p);
            continue;
        }
        if (ch == '#') {
            while (p->pos < p->len && !netrc_at_eol(p)) {
                netrc_advance(p);
            }
            continue;
        }
        break;
    }

    if (p->pos >= p->len) {
        return 0;
    }

    if (out_line != NULL) {
        *out_line = p->line;
    }
    if (out_col != NULL) {
        *out_col = p->col;
    }

    while (p->pos < p->len) {
        ch = p->src[p->pos];

        if (isspace((unsigned char)ch) || ch == '#') {
            break;
        }

        if (ch == '"' || ch == '\'') {
            quote = ch;
            q_line = p->line;
            q_col = p->col;
            netrc_advance(p);

            while (p->pos < p->len) {
                ch = p->src[p->pos];
                if (ch == '\\') {
                    netrc_advance(p);
                    if (p->pos < p->len) {
                        if (sbuf_append_char(out_tok, p->src[p->pos]) != 0) {
                            netrc_set_error(p->err, NETRC_ERR_NOMEM, p->line, p->col,
                                            "out of memory");
                            return NETRC_ERR_NOMEM;
                        }
                        netrc_advance(p);
                    }
                    continue;
                }
                if (ch == quote) {
                    netrc_advance(p);
                    quote = '\0';
                    break;
                }
                if (sbuf_append_char(out_tok, ch) != 0) {
                    netrc_set_error(p->err, NETRC_ERR_NOMEM, p->line, p->col,
                                    "out of memory");
                    return NETRC_ERR_NOMEM;
                }
                netrc_advance(p);
            }

            if (quote != '\0') {
                netrc_set_error(p->err, NETRC_ERR_UNCLOSED, q_line, q_col,
                                "unterminated quoted string in .netrc");
                return NETRC_ERR_UNCLOSED;
            }
            continue;
        }

        if (ch == '\\') {
            netrc_advance(p);
            if (p->pos < p->len && !netrc_at_eol(p)) {
                if (sbuf_append_char(out_tok, p->src[p->pos]) != 0) {
                    netrc_set_error(p->err, NETRC_ERR_NOMEM, p->line, p->col,
                                    "out of memory");
                    return NETRC_ERR_NOMEM;
                }
                netrc_advance(p);
            }
            continue;
        }

        if (sbuf_append_char(out_tok, ch) != 0) {
            netrc_set_error(p->err, NETRC_ERR_NOMEM, p->line, p->col,
                            "out of memory");
            return NETRC_ERR_NOMEM;
        }
        netrc_advance(p);
    }

    return 1;
}

/*
 * captures an optional trailing '# ...' comment on the current line after a
 * completed directive (e.g. `password secret # prod token`)
 */
static int netrc_attach_trailing_comment(netrc_parser *p, netrc_node *node)
{
    sbuf *cmt;
    int rc;

    netrc_skip_horiz_ws(p);
    if (p->pos < p->len && p->src[p->pos] == '#') {
        if (p->options & NETRC_OPT_STRIP_COMMENTS) {
            return netrc_read_comment_text(p, NULL);
        }
        cmt = sbuf_init(0);
        if (cmt == NULL) {
            netrc_set_error(p->err, NETRC_ERR_NOMEM, p->line, p->col,
                            "out of memory");
            return NETRC_ERR_NOMEM;
        }
        rc = netrc_read_comment_text(p, cmt);
        if (rc != NETRC_OK) {
            sbuf_kill(cmt);
            return rc;
        }
        node->inline_comment = cmt;
    }
    return NETRC_OK;
}

/*
 * parses the body of a `macdef <name>` block starting immediately after the
 * newline that terminates the `macdef <name>` line, up to an empty line or EOF.
 */
static int netrc_parse_macdef_body(netrc_parser *p, sbuf *out_body)
{
    size_t line_start_pos;
    char ch;

    /* advance past the rest of the `macdef <name>` header line */
    while (p->pos < p->len && !netrc_at_eol(p)) {
        netrc_advance(p);
    }
    if (p->pos < p->len && netrc_at_eol(p)) {
        netrc_advance(p);
    }

    while (p->pos < p->len) {
        line_start_pos = p->pos;

        /* empty line terminates the macdef definition */
        if (netrc_at_eol(p)) {
            netrc_advance(p);
            break;
        }

        if (sbuf_len(out_body) > 0) {
            if (sbuf_append_char(out_body, '\n') != 0) {
                netrc_set_error(p->err, NETRC_ERR_NOMEM, p->line, p->col,
                                "out of memory reading macdef body");
                return NETRC_ERR_NOMEM;
            }
        }

        while (p->pos < p->len && !netrc_at_eol(p)) {
            ch = p->src[p->pos];
            if (sbuf_append_char(out_body, ch) != 0) {
                netrc_set_error(p->err, NETRC_ERR_NOMEM, p->line, p->col,
                                "out of memory reading macdef body");
                return NETRC_ERR_NOMEM;
            }
            netrc_advance(p);
        }

        if (p->pos < p->len && netrc_at_eol(p)) {
            netrc_advance(p);
        }

        (void)line_start_pos;
    }

    return NETRC_OK;
}

/****************************************************************************
 * DOM node constructors, secure destructor, and tree cleanup
 ****************************************************************************/
netrc_node *netrc_new_root(void)
{
    netrc_node *node;

    node = (netrc_node *)dom_newnode(sizeof(netrc_node));
    if (node != NULL) {
        node->type = NETRC_ROOT;
        node->name = NULL;
        node->value = NULL;
        node->inline_comment = NULL;
        node->is_default = 0;
    }
    return node;
}

netrc_node *netrc_new_machine(const char *hostname)
{
    netrc_node *node;

    if (hostname == NULL || hostname[0] == '\0') {
        return NULL;
    }

    node = (netrc_node *)dom_newnode(sizeof(netrc_node));
    if (node != NULL) {
        node->type = NETRC_MACHINE;
        node->name = sbuf_from_cstr(hostname);
        node->value = NULL;
        node->inline_comment = NULL;
        node->is_default = 0;
        if (node->name == NULL) {
            dom_freenode(node);
            return NULL;
        }
    }
    return node;
}

netrc_node *netrc_new_default(void)
{
    netrc_node *node;

    node = (netrc_node *)dom_newnode(sizeof(netrc_node));
    if (node != NULL) {
        node->type = NETRC_MACHINE;
        node->name = sbuf_from_cstr("default");
        node->value = NULL;
        node->inline_comment = NULL;
        node->is_default = 1;
        if (node->name == NULL) {
            dom_freenode(node);
            return NULL;
        }
    }
    return node;
}

netrc_node *netrc_new_field(netrc_type type, const char *value)
{
    netrc_node *node;

    if (value == NULL ||
        (type != NETRC_LOGIN && type != NETRC_PASSWORD && type != NETRC_ACCOUNT)) {
        return NULL;
    }

    node = (netrc_node *)dom_newnode(sizeof(netrc_node));
    if (node != NULL) {
        node->type = type;
        node->name = NULL;
        node->value = sbuf_from_cstr(value);
        node->inline_comment = NULL;
        node->is_default = 0;
        if (node->value == NULL) {
            dom_freenode(node);
            return NULL;
        }
    }
    return node;
}

netrc_node *netrc_new_macdef(const char *name, const char *body)
{
    netrc_node *node;

    if (name == NULL || name[0] == '\0') {
        return NULL;
    }

    node = (netrc_node *)dom_newnode(sizeof(netrc_node));
    if (node != NULL) {
        node->type = NETRC_MACDEF;
        node->name = sbuf_from_cstr(name);
        node->value = sbuf_from_cstr((body != NULL) ? body : "");
        node->inline_comment = NULL;
        node->is_default = 0;
        if (node->name == NULL || node->value == NULL) {
            netrc_freenode(node);
            return NULL;
        }
    }
    return node;
}

netrc_node *netrc_new_comment(const char *text)
{
    netrc_node *node;

    node = (netrc_node *)dom_newnode(sizeof(netrc_node));
    if (node != NULL) {
        node->type = NETRC_COMMENT;
        node->name = NULL;
        node->value = sbuf_from_cstr((text != NULL) ? text : "");
        node->inline_comment = NULL;
        node->is_default = 0;
        if (node->value == NULL) {
            dom_freenode(node);
            return NULL;
        }
    }
    return node;
}

netrc_node *netrc_new_blank(void)
{
    netrc_node *node;

    node = (netrc_node *)dom_newnode(sizeof(netrc_node));
    if (node != NULL) {
        node->type = NETRC_BLANK;
        node->name = NULL;
        node->value = NULL;
        node->inline_comment = NULL;
        node->is_default = 0;
    }
    return node;
}

void netrc_freenode(void *ptr)
{
    netrc_node *node;

    node = (netrc_node *)ptr;
    if (node != NULL) {
        if (node->type == NETRC_PASSWORD || node->type == NETRC_ACCOUNT) {
            netrc_wipe_sbuf(node->value);
        }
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

void netrc_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    netrc_freenode(ptr);
}

void netrc_kill(dom_tree *doc)
{
    if (doc != NULL) {
        dom_kill(doc, netrc_freenode_cb);
    }
}

/****************************************************************************
 * main .netrc parser implementation
 ****************************************************************************/
static int netrc_parse_document(netrc_parser *p, netrc_node *root)
{
    netrc_node *curr_machine;
    netrc_node *container;
    netrc_node *node;
    sbuf *tok;
    sbuf *arg;
    size_t kw_line;
    size_t kw_col;
    const char *kw;
    netrc_type ftype;
    int rc;

    tok = sbuf_init(0);
    arg = sbuf_init(0);
    if (tok == NULL || arg == NULL) {
        sbuf_kill(tok);
        sbuf_kill(arg);
        netrc_set_error(p->err, NETRC_ERR_NOMEM, 1, 1, "out of memory");
        return NETRC_ERR_NOMEM;
    }

    curr_machine = NULL;
    rc = NETRC_OK;

    while (p->pos < p->len) {
        netrc_skip_horiz_ws(p);
        if (p->pos >= p->len) {
            break;
        }

        /* blank line */
        if (netrc_at_eol(p)) {
            netrc_advance(p);
            if (!(p->options & NETRC_OPT_STRIP_COMMENTS)) {
                node = netrc_new_blank();
                if (node == NULL) {
                    rc = NETRC_ERR_NOMEM;
                    netrc_set_error(p->err, rc, p->line, p->col, "out of memory");
                    goto cleanup;
                }
                container = (curr_machine != NULL) ? curr_machine : root;
                dom_append_child(p->doc, container, node);
            }
            continue;
        }

        /* standalone full-line '#' comment */
        if (p->src[p->pos] == '#') {
            if (p->options & NETRC_OPT_STRIP_COMMENTS) {
                rc = netrc_read_comment_text(p, NULL);
                if (rc != NETRC_OK) {
                    goto cleanup;
                }
            } else {
                sbuf_clear(arg);
                rc = netrc_read_comment_text(p, arg);
                if (rc != NETRC_OK) {
                    goto cleanup;
                }
                node = netrc_new_comment(sbuf_cstr(arg));
                if (node == NULL) {
                    rc = NETRC_ERR_NOMEM;
                    netrc_set_error(p->err, rc, p->line, p->col, "out of memory");
                    goto cleanup;
                }
                container = (curr_machine != NULL) ? curr_machine : root;
                dom_append_child(p->doc, container, node);
            }
            if (p->pos < p->len && netrc_at_eol(p)) {
                netrc_advance(p);
            }
            continue;
        }

        /* keyword token */
        rc = netrc_next_token(p, tok, &kw_line, &kw_col);
        if (rc <= 0) {
            goto cleanup;
        }

        kw = sbuf_cstr(tok);

        if (strcmp(kw, "machine") == 0) {
            rc = netrc_next_token(p, arg, NULL, NULL);
            if (rc < 0) {
                goto cleanup;
            }
            if (rc == 0 || sbuf_len(arg) == 0) {
                rc = NETRC_ERR_SYNTAX;
                netrc_set_error(p->err, rc, kw_line, kw_col,
                                "missing hostname after 'machine'");
                goto cleanup;
            }
            node = netrc_new_machine(sbuf_cstr(arg));
            if (node == NULL) {
                rc = NETRC_ERR_NOMEM;
                netrc_set_error(p->err, rc, p->line, p->col, "out of memory");
                goto cleanup;
            }
            dom_append_child(p->doc, root, node);
            curr_machine = node;

            rc = netrc_attach_trailing_comment(p, node);
            if (rc != NETRC_OK) {
                goto cleanup;
            }
        } else if (strcmp(kw, "default") == 0) {
            node = netrc_new_default();
            if (node == NULL) {
                rc = NETRC_ERR_NOMEM;
                netrc_set_error(p->err, rc, p->line, p->col, "out of memory");
                goto cleanup;
            }
            dom_append_child(p->doc, root, node);
            curr_machine = node;

            rc = netrc_attach_trailing_comment(p, node);
            if (rc != NETRC_OK) {
                goto cleanup;
            }
        } else if (strcmp(kw, "login") == 0 ||
                   strcmp(kw, "password") == 0 ||
                   strcmp(kw, "account") == 0) {
            if (curr_machine == NULL) {
                rc = NETRC_ERR_SYNTAX;
                netrc_set_error(p->err, rc, kw_line, kw_col,
                                "credential keyword before 'machine' or 'default'");
                goto cleanup;
            }

            if (kw[0] == 'l') {
                ftype = NETRC_LOGIN;
            } else if (kw[0] == 'p') {
                ftype = NETRC_PASSWORD;
            } else {
                ftype = NETRC_ACCOUNT;
            }

            rc = netrc_next_token(p, arg, NULL, NULL);
            if (rc < 0) {
                goto cleanup;
            }
            if (rc == 0) {
                rc = NETRC_ERR_SYNTAX;
                netrc_set_error(p->err, rc, kw_line, kw_col,
                                "missing value after credential keyword");
                goto cleanup;
            }

            node = netrc_new_field(ftype, sbuf_cstr(arg));
            if (ftype == NETRC_PASSWORD || ftype == NETRC_ACCOUNT) {
                netrc_wipe_sbuf(arg);
            }
            if (node == NULL) {
                rc = NETRC_ERR_NOMEM;
                netrc_set_error(p->err, rc, p->line, p->col, "out of memory");
                goto cleanup;
            }
            dom_append_child(p->doc, curr_machine, node);

            rc = netrc_attach_trailing_comment(p, node);
            if (rc != NETRC_OK) {
                goto cleanup;
            }
        } else if (strcmp(kw, "macdef") == 0) {
            rc = netrc_next_token(p, tok, NULL, NULL);
            if (rc < 0) {
                goto cleanup;
            }
            if (rc == 0 || sbuf_len(tok) == 0) {
                rc = NETRC_ERR_SYNTAX;
                netrc_set_error(p->err, rc, kw_line, kw_col,
                                "missing macro name after 'macdef'");
                goto cleanup;
            }

            sbuf_clear(arg);
            rc = netrc_parse_macdef_body(p, arg);
            if (rc != NETRC_OK) {
                goto cleanup;
            }

            node = netrc_new_macdef(sbuf_cstr(tok), sbuf_cstr(arg));
            if (node == NULL) {
                rc = NETRC_ERR_NOMEM;
                netrc_set_error(p->err, rc, p->line, p->col, "out of memory");
                goto cleanup;
            }
            container = (curr_machine != NULL) ? curr_machine : root;
            dom_append_child(p->doc, container, node);
        } else {
            rc = NETRC_ERR_SYNTAX;
            netrc_set_error(p->err, rc, kw_line, kw_col,
                            "unknown .netrc keyword");
            goto cleanup;
        }
    }

    rc = NETRC_OK;

cleanup:
    netrc_wipe_sbuf(arg);
    sbuf_kill(tok);
    sbuf_kill(arg);
    return rc;
}

dom_tree *netrc_parse_str(const char *src, size_t len, int options, netrc_error *err)
{
    netrc_parser p;
    netrc_node *root;
    int rc;

    if (err != NULL) {
        netrc_set_error(err, NETRC_OK, 1, 1, "");
    }

    if (src == NULL && len > 0) {
        netrc_set_error(err, NETRC_ERR_INVALID, 1, 1, "NULL .netrc source buffer");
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
        netrc_set_error(err, NETRC_ERR_NOMEM, 1, 1, "out of memory");
        return NULL;
    }

    root = netrc_new_root();
    if (root == NULL) {
        dom_kill(p.doc, NULL);
        netrc_set_error(err, NETRC_ERR_NOMEM, 1, 1, "out of memory");
        return NULL;
    }
    dom_set_root(p.doc, root);

    rc = netrc_parse_document(&p, root);
    if (rc != NETRC_OK) {
        netrc_kill(p.doc);
        return NULL;
    }

    return p.doc;
}

dom_tree *netrc_parse_stream(FILE *fp, int options, netrc_error *err)
{
    sbuf *buf;
    char chunk[NETRC_READ_CHUNK];
    size_t nread;
    dom_tree *doc;

    if (err != NULL) {
        netrc_set_error(err, NETRC_OK, 1, 1, "");
    }

    if (fp == NULL) {
        netrc_set_error(err, NETRC_ERR_INVALID, 1, 1, "NULL FILE stream");
        return NULL;
    }

    buf = sbuf_init(NETRC_READ_CHUNK);
    if (buf == NULL) {
        netrc_set_error(err, NETRC_ERR_NOMEM, 1, 1, "out of memory");
        return NULL;
    }

    while ((nread = fread(chunk, 1, sizeof(chunk), fp)) > 0) {
        if (sbuf_append_mem(buf, chunk, nread) != 0) {
            netrc_wipe_sbuf(buf);
            sbuf_kill(buf);
            netrc_set_error(err, NETRC_ERR_NOMEM, 1, 1, "out of memory");
            return NULL;
        }
    }

    if (ferror(fp)) {
        netrc_wipe_sbuf(buf);
        sbuf_kill(buf);
        netrc_set_error(err, NETRC_ERR_IO, 1, 1, "I/O error reading .netrc stream");
        return NULL;
    }

    doc = netrc_parse_str(sbuf_cstr(buf), sbuf_len(buf), options, err);
    netrc_wipe_sbuf(buf);
    sbuf_kill(buf);
    return doc;
}

dom_tree *netrc_parse_file(const char *filename, const wchar_t *wfilename,
                           int options, netrc_error *err)
{
    FILE *fp;
    dom_tree *doc;

    if (err != NULL) {
        netrc_set_error(err, NETRC_OK, 1, 1, "");
    }

    if (filename == NULL && wfilename == NULL) {
        netrc_set_error(err, NETRC_ERR_INVALID, 1, 1, "NULL filename");
        return NULL;
    }

    fp = netrc_fopen(filename, wfilename, "rb", L"rb");
    if (fp == NULL) {
        netrc_set_error(err, NETRC_ERR_IO, 1, 1, "failed to open .netrc file");
        return NULL;
    }

    doc = netrc_parse_stream(fp, options, err);
    fclose(fp);
    return doc;
}

/****************************************************************************
 * machine lookup, credential query, and mutation helpers
 ****************************************************************************/
netrc_node *netrc_root(const dom_tree *doc)
{
    return (doc != NULL) ? (netrc_node *)dom_root(doc) : NULL;
}

netrc_node *netrc_find_machine(const dom_tree *doc, const char *hostname)
{
    netrc_node *root;
    netrc_node *child;

    root = netrc_root(doc);
    if (root == NULL || hostname == NULL || hostname[0] == '\0') {
        return NULL;
    }

    for (child = (netrc_node *)dom_first_child(root);
         child != NULL;
         child = (netrc_node *)dom_next_sibling(child)) {
        if (child->type == NETRC_MACHINE && !child->is_default &&
            child->name != NULL && sbuf_cmp_cstr(child->name, hostname) == 0) {
            return child;
        }
    }

    return NULL;
}

netrc_node *netrc_find_default(const dom_tree *doc)
{
    netrc_node *root;
    netrc_node *child;

    root = netrc_root(doc);
    if (root == NULL) {
        return NULL;
    }

    for (child = (netrc_node *)dom_first_child(root);
         child != NULL;
         child = (netrc_node *)dom_next_sibling(child)) {
        if (child->type == NETRC_MACHINE && child->is_default) {
            return child;
        }
    }

    return NULL;
}

netrc_node *netrc_lookup(const dom_tree *doc, const char *hostname)
{
    netrc_node *m;

    m = netrc_find_machine(doc, hostname);
    if (m != NULL) {
        return m;
    }
    return netrc_find_default(doc);
}

static const char *netrc_get_field_cstr(const netrc_node *machine, netrc_type type)
{
    const netrc_node *child;
    const char *found;

    if (machine == NULL || machine->type != NETRC_MACHINE) {
        return NULL;
    }

    found = NULL;
    for (child = (const netrc_node *)dom_first_child(machine);
         child != NULL;
         child = (const netrc_node *)dom_next_sibling(child)) {
        if (child->type == type && child->value != NULL) {
            found = sbuf_cstr(child->value);
        }
    }

    return found;
}

const char *netrc_get_login(const netrc_node *machine)
{
    return netrc_get_field_cstr(machine, NETRC_LOGIN);
}

const char *netrc_get_password(const netrc_node *machine)
{
    return netrc_get_field_cstr(machine, NETRC_PASSWORD);
}

const char *netrc_get_account(const netrc_node *machine)
{
    return netrc_get_field_cstr(machine, NETRC_ACCOUNT);
}

const char *netrc_get_macdef(const netrc_node *machine, const char *macro_name)
{
    const netrc_node *child;

    if (machine == NULL || macro_name == NULL) {
        return NULL;
    }

    for (child = (const netrc_node *)dom_first_child(machine);
         child != NULL;
         child = (const netrc_node *)dom_next_sibling(child)) {
        if (child->type == NETRC_MACDEF && child->name != NULL &&
            sbuf_cmp_cstr(child->name, macro_name) == 0) {
            return (child->value != NULL) ? sbuf_cstr(child->value) : "";
        }
    }

    return NULL;
}

int netrc_get_credentials(const dom_tree *doc, const char *hostname,
                          const char **out_login,
                          const char **out_password,
                          const char **out_account)
{
    netrc_node *m;

    if (out_login != NULL) {
        *out_login = NULL;
    }
    if (out_password != NULL) {
        *out_password = NULL;
    }
    if (out_account != NULL) {
        *out_account = NULL;
    }

    m = netrc_lookup(doc, hostname);
    if (m == NULL) {
        return -1;
    }

    if (out_login != NULL) {
        *out_login = netrc_get_login(m);
    }
    if (out_password != NULL) {
        *out_password = netrc_get_password(m);
    }
    if (out_account != NULL) {
        *out_account = netrc_get_account(m);
    }

    return 0;
}

int netrc_set_field(dom_tree *doc, netrc_node *machine,
                    netrc_type type, const char *value)
{
    netrc_node *child;
    netrc_node *found;

    if (doc == NULL || machine == NULL || machine->type != NETRC_MACHINE ||
        value == NULL) {
        return NETRC_ERR_INVALID;
    }
    if (type != NETRC_LOGIN && type != NETRC_PASSWORD && type != NETRC_ACCOUNT) {
        return NETRC_ERR_INVALID;
    }

    found = NULL;
    for (child = (netrc_node *)dom_first_child(machine);
         child != NULL;
         child = (netrc_node *)dom_next_sibling(child)) {
        if (child->type == type) {
            found = child;
        }
    }

    if (found != NULL) {
        if (type == NETRC_PASSWORD || type == NETRC_ACCOUNT) {
            netrc_wipe_sbuf(found->value);
        }
        sbuf_clear(found->value);
        if (sbuf_append_cstr(found->value, value) != 0) {
            return NETRC_ERR_NOMEM;
        }
        return NETRC_OK;
    }

    found = netrc_new_field(type, value);
    if (found == NULL) {
        return NETRC_ERR_NOMEM;
    }

    dom_append_child(doc, machine, found);
    return NETRC_OK;
}

static int netrc_apply_machine_fields(dom_tree *doc, netrc_node *m,
                                      const char *login, const char *password,
                                      const char *account)
{
    if (login != NULL && netrc_set_field(doc, m, NETRC_LOGIN, login) != NETRC_OK) {
        return -1;
    }
    if (password != NULL && netrc_set_field(doc, m, NETRC_PASSWORD, password) != NETRC_OK) {
        return -1;
    }
    if (account != NULL && netrc_set_field(doc, m, NETRC_ACCOUNT, account) != NETRC_OK) {
        return -1;
    }
    return 0;
}

netrc_node *netrc_set_machine(dom_tree *doc, const char *hostname,
                              const char *login, const char *password,
                              const char *account)
{
    netrc_node *root;
    netrc_node *m;
    netrc_node *def;

    root = netrc_root(doc);
    if (root == NULL || hostname == NULL || hostname[0] == '\0') {
        return NULL;
    }

    m = netrc_find_machine(doc, hostname);
    if (m == NULL) {
        m = netrc_new_machine(hostname);
        if (m == NULL) {
            return NULL;
        }
        /* insert before 'default' if one exists so 'default' remains last */
        def = netrc_find_default(doc);
        if (def != NULL) {
            dom_insert_before(doc, def, m);
        } else {
            dom_append_child(doc, root, m);
        }
    }

    if (netrc_apply_machine_fields(doc, m, login, password, account) != 0) {
        return NULL;
    }

    return m;
}

netrc_node *netrc_set_default(dom_tree *doc, const char *login,
                              const char *password, const char *account)
{
    netrc_node *root;
    netrc_node *def;

    root = netrc_root(doc);
    if (root == NULL) {
        return NULL;
    }

    def = netrc_find_default(doc);
    if (def == NULL) {
        def = netrc_new_default();
        if (def == NULL) {
            return NULL;
        }
        dom_append_child(doc, root, def);
    }

    if (netrc_apply_machine_fields(doc, def, login, password, account) != 0) {
        return NULL;
    }

    return def;
}

int netrc_remove_machine(dom_tree *doc, const char *hostname)
{
    netrc_node *m;

    if (doc == NULL || hostname == NULL) {
        return -1;
    }

    if (strcmp(hostname, "default") == 0) {
        m = netrc_find_default(doc);
    } else {
        m = netrc_find_machine(doc, hostname);
    }

    if (m == NULL) {
        return -1;
    }

    return dom_delete(doc, m, netrc_freenode_cb);
}

/****************************************************************************
 * serialization & directory-style AST dump
 ****************************************************************************/
static int netrc_token_needs_quotes(const sbuf *sb)
{
    const char *p;
    size_t len;
    size_t i;

    if (sb == NULL) {
        return 1;
    }
    p = sbuf_cstr(sb);
    len = sbuf_len(sb);
    if (len == 0) {
        return 1;
    }

    for (i = 0; i < len; i++) {
        if (isspace((unsigned char)p[i]) ||
            p[i] == '#' || p[i] == '"' || p[i] == '\'' || p[i] == '\\') {
            return 1;
        }
    }

    return 0;
}

static int netrc_append_token(sbuf *out, const sbuf *tok)
{
    const char *p;
    size_t len;
    size_t i;

    if (!netrc_token_needs_quotes(tok)) {
        return sbuf_append_sbuf(out, tok);
    }

    if (sbuf_append_char(out, '"') != 0) {
        return -1;
    }

    if (tok != NULL) {
        p = sbuf_cstr(tok);
        len = sbuf_len(tok);
        for (i = 0; i < len; i++) {
            if (p[i] == '"' || p[i] == '\\') {
                if (sbuf_append_char(out, '\\') != 0) {
                    return -1;
                }
            }
            if (sbuf_append_char(out, p[i]) != 0) {
                return -1;
            }
        }
    }

    return sbuf_append_char(out, '"');
}

static int netrc_append_inline_comment(sbuf *out, const netrc_node *node)
{
    if (node->inline_comment == NULL) {
        return 0;
    }
    if (sbuf_append_cstr(out, " #") != 0) {
        return -1;
    }
    if (sbuf_len(node->inline_comment) > 0) {
        if (sbuf_append_char(out, ' ') != 0 ||
            sbuf_append_sbuf(out, node->inline_comment) != 0) {
            return -1;
        }
    }
    return 0;
}

static int netrc_serialize_node(const netrc_node *node, sbuf *out, int indent)
{
    const netrc_node *child;

    if (node == NULL) {
        return 0;
    }

    switch (node->type) {
        case NETRC_ROOT:
            for (child = (const netrc_node *)dom_first_child(node);
                 child != NULL;
                 child = (const netrc_node *)dom_next_sibling(child)) {
                if (netrc_serialize_node(child, out, 0) != 0) {
                    return -1;
                }
            }
            return 0;

        case NETRC_MACHINE:
            if (node->is_default) {
                if (sbuf_append_cstr(out, "default") != 0) {
                    return -1;
                }
            } else {
                if (sbuf_append_cstr(out, "machine ") != 0 ||
                    netrc_append_token(out, node->name) != 0) {
                    return -1;
                }
            }
            if (netrc_append_inline_comment(out, node) != 0 ||
                sbuf_append_char(out, '\n') != 0) {
                return -1;
            }
            for (child = (const netrc_node *)dom_first_child(node);
                 child != NULL;
                 child = (const netrc_node *)dom_next_sibling(child)) {
                if (netrc_serialize_node(child, out, 1) != 0) {
                    return -1;
                }
            }
            return 0;

        case NETRC_LOGIN:
        case NETRC_PASSWORD:
        case NETRC_ACCOUNT:
            if (indent && sbuf_append_cstr(out, "  ") != 0) {
                return -1;
            }
            if (node->type == NETRC_LOGIN) {
                if (sbuf_append_cstr(out, "login ") != 0) return -1;
            } else if (node->type == NETRC_PASSWORD) {
                if (sbuf_append_cstr(out, "password ") != 0) return -1;
            } else {
                if (sbuf_append_cstr(out, "account ") != 0) return -1;
            }
            if (netrc_append_token(out, node->value) != 0 ||
                netrc_append_inline_comment(out, node) != 0 ||
                sbuf_append_char(out, '\n') != 0) {
                return -1;
            }
            return 0;

        case NETRC_MACDEF:
            if (indent && sbuf_append_cstr(out, "  ") != 0) {
                return -1;
            }
            if (sbuf_append_cstr(out, "macdef ") != 0 ||
                netrc_append_token(out, node->name) != 0 ||
                sbuf_append_char(out, '\n') != 0) {
                return -1;
            }
            if (node->value != NULL && sbuf_len(node->value) > 0) {
                if (sbuf_append_sbuf(out, node->value) != 0 ||
                    sbuf_append_char(out, '\n') != 0) {
                    return -1;
                }
            }
            /* blank line required by .netrc grammar to terminate macdef */
            return sbuf_append_char(out, '\n');

        case NETRC_COMMENT:
            if (indent && sbuf_append_cstr(out, "  ") != 0) {
                return -1;
            }
            if (sbuf_append_char(out, '#') != 0) {
                return -1;
            }
            if (node->value != NULL && sbuf_len(node->value) > 0) {
                if (sbuf_append_char(out, ' ') != 0 ||
                    sbuf_append_sbuf(out, node->value) != 0) {
                    return -1;
                }
            }
            return sbuf_append_char(out, '\n');

        case NETRC_BLANK:
            return sbuf_append_char(out, '\n');
    }

    return -1;
}

int netrc_to_sbuf(const dom_tree *doc, sbuf *out)
{
    if (doc == NULL || out == NULL) {
        return NETRC_ERR_INVALID;
    }

    if (netrc_serialize_node((const netrc_node *)dom_root(doc), out, 0) != 0) {
        return NETRC_ERR_NOMEM;
    }

    return NETRC_OK;
}

int netrc_save_stream(const dom_tree *doc, FILE *fp)
{
    sbuf *out;
    size_t len;
    int rc;

    if (doc == NULL || fp == NULL) {
        return NETRC_ERR_INVALID;
    }

    out = sbuf_init(512);
    if (out == NULL) {
        return NETRC_ERR_NOMEM;
    }

    rc = netrc_to_sbuf(doc, out);
    if (rc == NETRC_OK) {
        len = sbuf_len(out);
        if (len > 0 && fwrite(sbuf_cstr(out), 1, len, fp) != len) {
            rc = NETRC_ERR_IO;
        } else if (fflush(fp) != 0) {
            rc = NETRC_ERR_IO;
        }
    }

    netrc_wipe_sbuf(out);
    sbuf_kill(out);
    return rc;
}

int netrc_save_file(const dom_tree *doc, const char *filename,
                    const wchar_t *wfilename)
{
    FILE *fp;
    int rc;

    if (doc == NULL || (filename == NULL && wfilename == NULL)) {
        return NETRC_ERR_INVALID;
    }

    fp = netrc_fopen(filename, wfilename, "wb", L"wb");
    if (fp == NULL) {
        return NETRC_ERR_IO;
    }

    rc = netrc_save_stream(doc, fp);
    if (fclose(fp) != 0 && rc == NETRC_OK) {
        rc = NETRC_ERR_IO;
    }

    return rc;
}

static int g_dump_mask_secrets = 1;

static void netrc_print_dom_node(FILE *fp, const void *ptr, void *user_ctx)
{
    const netrc_node *n = (const netrc_node *)ptr;

    (void)user_ctx;

    switch (n->type) {
        case NETRC_ROOT:
            fprintf(fp, "[NETRC_ROOT]");
            break;
        case NETRC_MACHINE:
            if (n->is_default) {
                fprintf(fp, "[DEFAULT]");
            } else {
                fprintf(fp, "[MACHINE] %s", n->name ? sbuf_cstr(n->name) : "");
            }
            if (n->inline_comment != NULL) {
                fprintf(fp, " #%s", sbuf_cstr(n->inline_comment));
            }
            break;
        case NETRC_LOGIN:
            fprintf(fp, "[LOGIN] %s", n->value ? sbuf_cstr(n->value) : "");
            if (n->inline_comment != NULL) {
                fprintf(fp, " #%s", sbuf_cstr(n->inline_comment));
            }
            break;
        case NETRC_PASSWORD:
            fprintf(fp, "[PASSWORD] %s",
                    g_dump_mask_secrets ? "********" : (n->value ? sbuf_cstr(n->value) : ""));
            if (n->inline_comment != NULL) {
                fprintf(fp, " #%s", sbuf_cstr(n->inline_comment));
            }
            break;
        case NETRC_ACCOUNT:
            fprintf(fp, "[ACCOUNT] %s",
                    g_dump_mask_secrets ? "********" : (n->value ? sbuf_cstr(n->value) : ""));
            if (n->inline_comment != NULL) {
                fprintf(fp, " #%s", sbuf_cstr(n->inline_comment));
            }
            break;
        case NETRC_MACDEF:
            fprintf(fp, "[MACDEF] %s (%lu bytes)",
                    n->name ? sbuf_cstr(n->name) : "",
                    (unsigned long)(n->value ? sbuf_len(n->value) : 0));
            break;
        case NETRC_COMMENT:
            fprintf(fp, "[COMMENT] #%s", n->value ? sbuf_cstr(n->value) : "");
            break;
        case NETRC_BLANK:
            fprintf(fp, "[BLANK]");
            break;
    }
}

void netrc_dump_tree(const dom_tree *doc, FILE *fp, int mask_secrets)
{
    int prev_mask;

    if (doc == NULL || fp == NULL) {
        return;
    }

    prev_mask = g_dump_mask_secrets;
    g_dump_mask_secrets = mask_secrets ? 1 : 0;
    dom_dump(doc, fp, netrc_print_dom_node);
    g_dump_mask_secrets = prev_mask;
}