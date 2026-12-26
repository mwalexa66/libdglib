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
 * @file ini.c
 * @brief Comment-aware Windows-style INI parser and serializer implementation.
 */

#include "libdglib.h"
#include "ini.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static const char g_b64_enc_table[65] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/****************************************************************************
 * internal helpers (C89 case-insensitive compare, hex/base64 codecs, nodes)
 ****************************************************************************/
static int ini_strcasecmp(const char *a, const char *b)
{
    unsigned char ca;
    unsigned char cb;

    if (a == b) {
        return 0;
    }
    if (a == NULL) {
        return -1;
    }
    if (b == NULL) {
        return 1;
    }

    while (*a != '\0' && *b != '\0') {
        ca = (unsigned char)tolower((unsigned char)*a);
        cb = (unsigned char)tolower((unsigned char)*b);
        if (ca != cb) {
            return (int)ca - (int)cb;
        }
        a++;
        b++;
    }

    ca = (unsigned char)tolower((unsigned char)*a);
    cb = (unsigned char)tolower((unsigned char)*b);
    return (int)ca - (int)cb;
}

static int ini_hex_nibble(int ch)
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

static int ini_b64_val(int ch)
{
    if (ch >= 'A' && ch <= 'Z') {
        return ch - 'A';
    }
    if (ch >= 'a' && ch <= 'z') {
        return 26 + (ch - 'a');
    }
    if (ch >= '0' && ch <= '9') {
        return 52 + (ch - '0');
    }
    if (ch == '+') {
        return 62;
    }
    if (ch == '/') {
        return 63;
    }
    return -1;
}

static FILE *ini_open_file(const char *filename, const wchar_t *wfilename,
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

static void ini_set_error(ini_error *err, int code, size_t line, const char *msg)
{
    if (err == NULL) {
        return;
    }
    err->code = code;
    err->line = line;
    if (msg != NULL) {
        strncpy(err->msg, msg, sizeof(err->msg) - 1);
        err->msg[sizeof(err->msg) - 1] = '\0';
    } else {
        err->msg[0] = '\0';
    }
}

static ini_node *ini_alloc_node(ini_node_type type)
{
    ini_node *node;

    node = (ini_node *)dom_newnode(sizeof(ini_node));
    if (node != NULL) {
        node->type = type;
        node->name = NULL;
        node->value = NULL;
        node->inline_comment = NULL;
        node->comment_char = ';';
    }
    return node;
}

/**
 * @brief Destroy a single @c ini_node payload and any owned @c sbuf strings.
 *
 * @param ptr Pointer to an @c ini_node instance (NULL-safe).
 */
void ini_freenode(void *ptr)
{
    ini_node *node = (ini_node *)ptr;

    if (node != NULL) {
        if (node->name != NULL) {
            sbuf_kill(node->name);
            node->name = NULL;
        }
        if (node->value != NULL) {
            sbuf_kill(node->value);
            node->value = NULL;
        }
        if (node->inline_comment != NULL) {
            sbuf_kill(node->inline_comment);
            node->inline_comment = NULL;
        }
        dom_freenode(node);
    }
}

void ini_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    ini_freenode(ptr);
}

/**
 * @brief Destroy an entire INI @c dom_tree and all contained @c ini_node payloads.
 *
 * @param doc Target INI DOM tree to destroy (NULL-safe).
 */
void ini_kill(dom_tree *doc)
{
    if (doc != NULL) {
        dom_kill(doc, ini_freenode_cb, NULL);
    }
}

/**
 * @brief Create a new empty INI document containing an initialized `INI_ROOT` node.
 *
 * @return Newly allocated @c dom_tree on success, or NULL on allocation failure.
 */
dom_tree *ini_create(void)
{
    dom_tree *doc;
    ini_node *root;

    doc = dom_init();
    if (doc == NULL) {
        return NULL;
    }

    root = ini_alloc_node(INI_ROOT);
    if (root == NULL) {
        dom_kill(doc, NULL, NULL);
        return NULL;
    }

    if (dom_set_root(doc, root) == NULL) {
        ini_freenode(root);
        dom_kill(doc, NULL, NULL);
        return NULL;
    }

    return doc;
}

/****************************************************************************
 * line parsing helpers (sections, key=value, quoted strings, comments)
 ****************************************************************************/
static int ini_read_line(FILE *fp, sbuf *line_buf, int *out_had_eol)
{
    int ch;
    int got_any;

    sbuf_clear(line_buf);
    got_any = 0;
    *out_had_eol = 0;

    while ((ch = fgetc(fp)) != EOF) {
        got_any = 1;
        if (ch == '\n') {
            *out_had_eol = 1;
            break;
        }
        if (ch == '\r') {
            int next_ch = fgetc(fp);
            *out_had_eol = 1;
            if (next_ch != '\n' && next_ch != EOF) {
                ungetc(next_ch, fp);
            }
            break;
        }
        if (sbuf_append_char(line_buf, (char)ch) != 0) {
            return -1;
        }
    }

    if (!got_any && ch == EOF) {
        return ferror(fp) ? -1 : 0;
    }
    return 1;
}

static int ini_unescape_quoted(const char *src, size_t len, char quote, sbuf *out)
{
    size_t i;

    sbuf_clear(out);
    for (i = 0; i < len; i++) {
        if (quote == '"' && src[i] == '\\' && i + 1 < len) {
            i++;
            switch (src[i]) {
                case 'n':  if (sbuf_append_char(out, '\n') != 0) return -1; break;
                case 'r':  if (sbuf_append_char(out, '\r') != 0) return -1; break;
                case 't':  if (sbuf_append_char(out, '\t') != 0) return -1; break;
                case '\\': if (sbuf_append_char(out, '\\') != 0) return -1; break;
                case '"':  if (sbuf_append_char(out, '"') != 0)  return -1; break;
                case ';':  if (sbuf_append_char(out, ';') != 0)  return -1; break;
                case '#':  if (sbuf_append_char(out, '#') != 0)  return -1; break;
                default:
                    if (sbuf_append_char(out, '\\') != 0 ||
                        sbuf_append_char(out, src[i]) != 0) {
                        return -1;
                    }
                    break;
            }
        } else {
            if (sbuf_append_char(out, src[i]) != 0) {
                return -1;
            }
        }
    }
    return 0;
}

/*
 * parses the raw right-hand side after '=' into `out_val` and optional
 * `out_comment` / `out_cchar`. Respects single and double quotes so
 * ';' or '#' inside quotes are treated as data rather than comments.
 */
static int ini_parse_rhs(const char *rhs, size_t rhs_len,
                         sbuf *out_val, sbuf **out_comment, char *out_cchar)
{
    size_t i;
    size_t val_end;
    char quote;
    const char *comment_ptr;
    size_t comment_len;
    char cchar;
    sbuf *raw_val;
    int rc;

    *out_comment = NULL;
    *out_cchar = ';';
    quote = 0;
    comment_ptr = NULL;
    comment_len = 0;
    cchar = ';';
    val_end = rhs_len;

    for (i = 0; i < rhs_len; i++) {
        char ch = rhs[i];
        if (quote != 0) {
            if (quote == '"' && ch == '\\' && i + 1 < rhs_len) {
                i++;
                continue;
            }
            if (ch == quote) {
                quote = 0;
            }
        } else {
            if (ch == '"' || ch == '\'') {
                quote = ch;
            } else if (ch == ';' || ch == '#') {
                val_end = i;
                cchar = ch;
                comment_ptr = rhs + i + 1;
                comment_len = rhs_len - (i + 1);
                break;
            }
        }
    }

    raw_val = sbuf_from_mem(rhs, val_end);
    if (raw_val == NULL) {
        return -1;
    }
    sbuf_trim(raw_val);

    rc = 0;
    if (sbuf_len(raw_val) >= 2) {
        const char *p = sbuf_cstr(raw_val);
        size_t n = sbuf_len(raw_val);
        if ((p[0] == '"' && p[n - 1] == '"') ||
            (p[0] == '\'' && p[n - 1] == '\'')) {
            rc = ini_unescape_quoted(p + 1, n - 2, p[0], out_val);
        } else {
            sbuf_clear(out_val);
            rc = sbuf_append_sbuf(out_val, raw_val);
        }
    } else {
        sbuf_clear(out_val);
        rc = sbuf_append_sbuf(out_val, raw_val);
    }
    sbuf_kill(raw_val);

    if (rc != 0) {
        return -1;
    }

    if (comment_ptr != NULL) {
        /* strip at most one single space immediately after ';' or '#' */
        if (comment_len > 0 && comment_ptr[0] == ' ') {
            comment_ptr++;
            comment_len--;
        }
        *out_comment = sbuf_from_mem(comment_ptr, comment_len);
        if (*out_comment == NULL) {
            return -1;
        }
        *out_cchar = cchar;
    }

    return 0;
}

static int ini_parse_line_into(dom_tree *doc, ini_node **curr_section,
                               const char *line, size_t line_len,
                               size_t line_no, ini_error *err)
{
    size_t pos;
    ini_node *root;
    ini_node *parent;

    root = (ini_node *)dom_root(doc);
    parent = (*curr_section != NULL) ? *curr_section : root;

    pos = 0;
    while (pos < line_len && isspace((unsigned char)line[pos])) {
        pos++;
    }

    /* 1. Blank line */
    if (pos == line_len) {
        ini_node *blank = ini_alloc_node(INI_BLANK);
        if (blank == NULL || dom_append_child(doc, parent, blank) == NULL) {
            ini_freenode(blank);
            ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
            return INI_ERR_NOMEM;
        }
        return INI_OK;
    }

    /* 2. Full-line comment (; ... or # ...) */
    if (line[pos] == ';' || line[pos] == '#') {
        ini_node *cnode;
        const char *ctext;
        size_t clen;

        cnode = ini_alloc_node(INI_COMMENT);
        if (cnode == NULL) {
            ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
            return INI_ERR_NOMEM;
        }
        cnode->comment_char = line[pos];
        ctext = line + pos + 1;
        clen = line_len - (pos + 1);
        if (clen > 0 && ctext[0] == ' ') {
            ctext++;
            clen--;
        }
        cnode->value = sbuf_from_mem(ctext, clen);
        if (cnode->value == NULL || dom_append_child(doc, parent, cnode) == NULL) {
            ini_freenode(cnode);
            ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
            return INI_ERR_NOMEM;
        }
        return INI_OK;
    }

    /* 3. Section header: [SectionName] ; optional inline comment */
    if (line[pos] == '[') {
        size_t close_idx;
        size_t after;
        ini_node *sec;

        close_idx = pos + 1;
        while (close_idx < line_len && line[close_idx] != ']') {
            close_idx++;
        }
        if (close_idx >= line_len) {
            ini_set_error(err, INI_ERR_SYNTAX, line_no, "unterminated '[' section header");
            return INI_ERR_SYNTAX;
        }

        sec = ini_alloc_node(INI_SECTION);
        if (sec == NULL) {
            ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
            return INI_ERR_NOMEM;
        }

        sec->name = sbuf_from_mem(line + pos + 1, close_idx - (pos + 1));
        if (sec->name == NULL) {
            ini_freenode(sec);
            ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
            return INI_ERR_NOMEM;
        }
        sbuf_trim(sec->name);

        after = close_idx + 1;
        while (after < line_len && isspace((unsigned char)line[after])) {
            after++;
        }
        if (after < line_len) {
            if (line[after] == ';' || line[after] == '#') {
                const char *ctext = line + after + 1;
                size_t clen = line_len - (after + 1);
                sec->comment_char = line[after];
                if (clen > 0 && ctext[0] == ' ') {
                    ctext++;
                    clen--;
                }
                sec->inline_comment = sbuf_from_mem(ctext, clen);
                if (sec->inline_comment == NULL) {
                    ini_freenode(sec);
                    ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
                    return INI_ERR_NOMEM;
                }
            } else {
                ini_freenode(sec);
                ini_set_error(err, INI_ERR_SYNTAX, line_no, "unexpected trailing tokens after ']'");
                return INI_ERR_SYNTAX;
            }
        }

        if (dom_append_child(doc, root, sec) == NULL) {
            ini_freenode(sec);
            ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
            return INI_ERR_NOMEM;
        }

        *curr_section = sec;
        return INI_OK;
    }

    /* 4. Key = Value ; optional inline comment */
    {
        size_t eq_idx;
        ini_node *entry;

        eq_idx = pos;
        while (eq_idx < line_len && line[eq_idx] != '=') {
            eq_idx++;
        }
        if (eq_idx >= line_len) {
            ini_set_error(err, INI_ERR_SYNTAX, line_no, "expected '=' in key-value entry");
            return INI_ERR_SYNTAX;
        }

        entry = ini_alloc_node(INI_ENTRY);
        if (entry == NULL) {
            ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
            return INI_ERR_NOMEM;
        }

        entry->name = sbuf_from_mem(line + pos, eq_idx - pos);
        entry->value = sbuf_init(0);
        if (entry->name == NULL || entry->value == NULL) {
            ini_freenode(entry);
            ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
            return INI_ERR_NOMEM;
        }
        sbuf_trim(entry->name);

        if (sbuf_len(entry->name) == 0) {
            ini_freenode(entry);
            ini_set_error(err, INI_ERR_SYNTAX, line_no, "empty key name before '='");
            return INI_ERR_SYNTAX;
        }

        if (ini_parse_rhs(line + eq_idx + 1, line_len - (eq_idx + 1),
                          entry->value, &entry->inline_comment,
                          &entry->comment_char) != 0) {
            ini_freenode(entry);
            ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
            return INI_ERR_NOMEM;
        }

        if (dom_append_child(doc, parent, entry) == NULL) {
            ini_freenode(entry);
            ini_set_error(err, INI_ERR_NOMEM, line_no, "out of memory");
            return INI_ERR_NOMEM;
        }
    }

    return INI_OK;
}

/****************************************************************************
 * public parsing entry points
 ****************************************************************************/

/**
 * @brief Parse a NUL-terminated or length-bounded INI string into a DOM tree.
 *
 * @param src Pointer to the INI text buffer.
 * @param len Length of @p src in bytes.
 * @param err Optional diagnostic output structure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree *ini_parse_str(const char *src, size_t len, ini_error *err)
{
    dom_tree *doc;
    ini_node *curr_section;
    size_t pos;
    size_t line_start;
    size_t line_end;
    size_t line_no;
    int rc;

    if (src == NULL) {
        ini_set_error(err, INI_ERR_INVALID, 0, "NULL input buffer");
        return NULL;
    }

    doc = ini_create();
    if (doc == NULL) {
        ini_set_error(err, INI_ERR_NOMEM, 0, "out of memory");
        return NULL;
    }

    curr_section = NULL;
    pos = 0;
    line_no = 1;

    /* skip optional UTF-8 BOM (EF BB BF) */
    if (len >= 3 &&
        (unsigned char)src[0] == 0xEF &&
        (unsigned char)src[1] == 0xBB &&
        (unsigned char)src[2] == 0xBF) {
        pos = 3;
    }

    while (pos < len) {
        line_start = pos;
        while (pos < len && src[pos] != '\n' && src[pos] != '\r') {
            pos++;
        }
        line_end = pos;

        if (pos < len) {
            if (src[pos] == '\r' && pos + 1 < len && src[pos + 1] == '\n') {
                pos += 2;
            } else {
                pos += 1;
            }
        }

        rc = ini_parse_line_into(doc, &curr_section,
                                 src + line_start, line_end - line_start,
                                 line_no, err);
        if (rc != INI_OK) {
            ini_kill(doc);
            return NULL;
        }
        line_no++;
    }

    ini_set_error(err, INI_OK, 0, "");
    return doc;
}

/**
 * @brief Parse an INI document from an open `FILE *` stream.
 *
 * @param fp  Open readable stream positioned at the start of INI content.
 * @param err Optional diagnostic output structure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree *ini_parse_stream(FILE *fp, ini_error *err)
{
    dom_tree *doc;
    ini_node *curr_section;
    sbuf *line_buf;
    size_t line_no;
    int rc;
    int read_rc;
    int had_eol;

    if (fp == NULL) {
        ini_set_error(err, INI_ERR_INVALID, 0, "NULL stream");
        return NULL;
    }

    doc = ini_create();
    if (doc == NULL) {
        ini_set_error(err, INI_ERR_NOMEM, 0, "out of memory");
        return NULL;
    }

    line_buf = sbuf_init(0);
    if (line_buf == NULL) {
        ini_kill(doc);
        ini_set_error(err, INI_ERR_NOMEM, 0, "out of memory");
        return NULL;
    }

    curr_section = NULL;
    line_no = 1;

    while ((read_rc = ini_read_line(fp, line_buf, &had_eol)) == 1) {
        const char *p = sbuf_cstr(line_buf);
        size_t n = sbuf_len(line_buf);

        /* skip optional UTF-8 BOM on line 1 */
        if (line_no == 1 && n >= 3 &&
            (unsigned char)p[0] == 0xEF &&
            (unsigned char)p[1] == 0xBB &&
            (unsigned char)p[2] == 0xBF) {
            p += 3;
            n -= 3;
            if (n == 0 && !had_eol) {
                break;
            }
        }

        rc = ini_parse_line_into(doc, &curr_section, p, n, line_no, err);
        if (rc != INI_OK) {
            sbuf_kill(line_buf);
            ini_kill(doc);
            return NULL;
        }
        line_no++;
    }

    sbuf_kill(line_buf);

    if (read_rc < 0) {
        ini_kill(doc);
        ini_set_error(err, INI_ERR_IO, line_no, "I/O error reading INI stream");
        return NULL;
    }

    ini_set_error(err, INI_OK, 0, "");
    return doc;
}

/**
 * @brief Open and parse an INI file on disk.
 *
 * @param filename  Narrow multibyte file path (checked first if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param err       Optional diagnostic output structure.
 * @return Newly allocated @c dom_tree on success, or NULL on error.
 */
dom_tree *ini_parse_file(const char *filename, const wchar_t *wfilename,
                         ini_error *err)
{
    FILE *fp;
    dom_tree *doc;

    if (filename == NULL && wfilename == NULL) {
        ini_set_error(err, INI_ERR_INVALID, 0, "NULL filename");
        return NULL;
    }

    fp = ini_open_file(filename, wfilename, "rb", L"rb");
    if (fp == NULL) {
        ini_set_error(err, INI_ERR_IO, 0, "failed to open INI file");
        return NULL;
    }

    doc = ini_parse_stream(fp, err);
    fclose(fp);
    return doc;
}

/****************************************************************************
 * serialization (preserving structure, full-line comments, inline comments)
 ****************************************************************************/
static int ini_value_needs_quotes(const sbuf *val)
{
    const char *p;
    size_t len;
    size_t i;

    if (val == NULL) {
        return 0;
    }

    p = sbuf_cstr(val);
    len = sbuf_len(val);
    if (len == 0) {
        return 0;
    }

    if (isspace((unsigned char)p[0]) || isspace((unsigned char)p[len - 1])) {
        return 1;
    }
    if (p[0] == '"' || p[0] == '\'') {
        return 1;
    }

    for (i = 0; i < len; i++) {
        if (p[i] == ';' || p[i] == '#' || p[i] == '\n' || p[i] == '\r') {
            return 1;
        }
    }

    return 0;
}

static int ini_append_escaped_value(sbuf *out, const sbuf *val)
{
    const char *p;
    size_t len;
    size_t i;

    if (!ini_value_needs_quotes(val)) {
        return (val != NULL) ? sbuf_append_sbuf(out, val) : 0;
    }

    if (sbuf_append_char(out, '"') != 0) {
        return -1;
    }

    p = sbuf_cstr(val);
    len = sbuf_len(val);
    for (i = 0; i < len; i++) {
        switch (p[i]) {
            case '"':  if (sbuf_append_cstr(out, "\\\"") != 0) return -1; break;
            case '\\': if (sbuf_append_cstr(out, "\\\\") != 0) return -1; break;
            case '\n': if (sbuf_append_cstr(out, "\\n") != 0) return -1; break;
            case '\r': if (sbuf_append_cstr(out, "\\r") != 0) return -1; break;
            case '\t': if (sbuf_append_cstr(out, "\\t") != 0) return -1; break;
            default:
                if (sbuf_append_char(out, p[i]) != 0) {
                    return -1;
                }
                break;
        }
    }

    return sbuf_append_char(out, '"');
}

static int ini_append_eol(sbuf *out, int crlf)
{
    return sbuf_append_cstr(out, crlf ? "\r\n" : "\n");
}

static int ini_serialize_node(const ini_node *node, sbuf *out, int crlf)
{
    const ini_node *child;
    char cchar;

    if (node == NULL) {
        return 0;
    }

    switch (node->type) {
        case INI_ROOT:
            for (child = (const ini_node *)dom_first_child(node);
                 child != NULL;
                 child = (const ini_node *)dom_next_sibling(child)) {
                if (ini_serialize_node(child, out, crlf) != 0) {
                    return -1;
                }
            }
            return 0;

        case INI_SECTION:
            if (sbuf_append_char(out, '[') != 0 ||
                (node->name != NULL && sbuf_append_sbuf(out, node->name) != 0) ||
                sbuf_append_char(out, ']') != 0) {
                return -1;
            }
            if (node->inline_comment != NULL) {
                cchar = (node->comment_char == '#') ? '#' : ';';
                if (sbuf_append_cstr(out, " ") != 0 ||
                    sbuf_append_char(out, cchar) != 0) {
                    return -1;
                }
                if (sbuf_len(node->inline_comment) > 0) {
                    if (sbuf_append_char(out, ' ') != 0 ||
                        sbuf_append_sbuf(out, node->inline_comment) != 0) {
                        return -1;
                    }
                }
            }
            if (ini_append_eol(out, crlf) != 0) {
                return -1;
            }
            for (child = (const ini_node *)dom_first_child(node);
                 child != NULL;
                 child = (const ini_node *)dom_next_sibling(child)) {
                if (ini_serialize_node(child, out, crlf) != 0) {
                    return -1;
                }
            }
            return 0;

        case INI_ENTRY:
            if ((node->name != NULL && sbuf_append_sbuf(out, node->name) != 0) ||
                sbuf_append_char(out, '=') != 0 ||
                ini_append_escaped_value(out, node->value) != 0) {
                return -1;
            }
            if (node->inline_comment != NULL) {
                cchar = (node->comment_char == '#') ? '#' : ';';
                if (sbuf_append_cstr(out, " ") != 0 ||
                    sbuf_append_char(out, cchar) != 0) {
                    return -1;
                }
                if (sbuf_len(node->inline_comment) > 0) {
                    if (sbuf_append_char(out, ' ') != 0 ||
                        sbuf_append_sbuf(out, node->inline_comment) != 0) {
                        return -1;
                    }
                }
            }
            return ini_append_eol(out, crlf);

        case INI_COMMENT:
            cchar = (node->comment_char == '#') ? '#' : ';';
            if (sbuf_append_char(out, cchar) != 0) {
                return -1;
            }
            if (node->value != NULL && sbuf_len(node->value) > 0) {
                if (sbuf_append_char(out, ' ') != 0 ||
                    sbuf_append_sbuf(out, node->value) != 0) {
                    return -1;
                }
            }
            return ini_append_eol(out, crlf);

        case INI_BLANK:
            return ini_append_eol(out, crlf);
    }

    return -1;
}

/**
 * @brief Serialize an INI DOM tree into an @c sbuf string buffer.
 *
 * @param doc  Source INI DOM tree.
 * @param out  Destination @c sbuf buffer (appended to).
 * @param crlf Non-zero to emit `\r\n` line endings, zero for `\n`.
 * @return `INI_OK` on success, `INI_ERR_INVALID` on NULL arguments, or `INI_ERR_NOMEM`.
 */
int ini_to_sbuf(const dom_tree *doc, sbuf *out, int crlf)
{
    if (doc == NULL || out == NULL) {
        return INI_ERR_INVALID;
    }

    if (ini_serialize_node((const ini_node *)dom_root(doc), out, crlf) != 0) {
        return INI_ERR_NOMEM;
    }

    return INI_OK;
}

/**
 * @brief Serialize an INI DOM tree and write it to an open `FILE *` stream.
 *
 * @param doc  Source INI DOM tree.
 * @param fp   Open writable stream.
 * @param crlf Non-zero to emit `\r\n` line endings, zero for `\n`.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int ini_save_stream(const dom_tree *doc, FILE *fp, int crlf)
{
    sbuf *tmp;
    size_t len;
    size_t written;

    if (doc == NULL || fp == NULL) {
        return INI_ERR_INVALID;
    }

    tmp = sbuf_init(256);
    if (tmp == NULL) {
        return INI_ERR_NOMEM;
    }

    if (ini_to_sbuf(doc, tmp, crlf) != INI_OK) {
        sbuf_kill(tmp);
        return INI_ERR_NOMEM;
    }

    len = sbuf_len(tmp);
    written = fwrite(sbuf_cstr(tmp), 1, len, fp);
    sbuf_kill(tmp);

    return (written == len) ? INI_OK : INI_ERR_IO;
}

/**
 * @brief Serialize an INI DOM tree and save it to a file on disk.
 *
 * @param doc       Source INI DOM tree.
 * @param filename  Narrow multibyte destination path (checked first if non-NULL).
 * @param wfilename Wide-character destination path used on Windows when @p filename is NULL.
 * @param crlf      Non-zero to emit `\r\n` line endings, zero for `\n`.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int ini_save_file(const dom_tree *doc, const char *filename,
                  const wchar_t *wfilename, int crlf)
{
    FILE *fp;
    int rc;

    if (doc == NULL || (filename == NULL && wfilename == NULL)) {
        return INI_ERR_INVALID;
    }

    fp = ini_open_file(filename, wfilename, "wb", L"wb");
    if (fp == NULL) {
        return INI_ERR_IO;
    }

    rc = ini_save_stream(doc, fp, crlf);
    if (fclose(fp) != 0 && rc == INI_OK) {
        rc = INI_ERR_IO;
    }
    return rc;
}

static void ini_print_dom_node(FILE *fp, const void *ptr, void *user_ctx)
{
    const ini_node *n = (const ini_node *)ptr;

    (void)user_ctx;

    if (n == NULL) {
        return;
    }

    switch (n->type) {
        case INI_ROOT:
            fprintf(fp, "INI_DOCUMENT");
            break;
        case INI_SECTION:
            fprintf(fp, "[%s]", n->name != NULL ? sbuf_cstr(n->name) : "");
            if (n->inline_comment != NULL) {
                fprintf(fp, " %c %s", n->comment_char, sbuf_cstr(n->inline_comment));
            }
            break;
        case INI_ENTRY:
            fprintf(fp, "%s = \"%s\"",
                    n->name != NULL ? sbuf_cstr(n->name) : "",
                    n->value != NULL ? sbuf_cstr(n->value) : "");
            if (n->inline_comment != NULL) {
                fprintf(fp, "  %c %s", n->comment_char, sbuf_cstr(n->inline_comment));
            }
            break;
        case INI_COMMENT:
            fprintf(fp, "%c %s", n->comment_char,
                    n->value != NULL ? sbuf_cstr(n->value) : "");
            break;
        case INI_BLANK:
            fprintf(fp, "(blank line)");
            break;
    }
}

/**
 * @brief Print a human-readable hierarchical dump of an INI DOM tree.
 *
 * @param doc Source INI DOM tree (NULL-safe).
 * @param fp  Open writable stream (NULL-safe).
 */
void ini_dump_tree(const dom_tree *doc, FILE *fp)
{
    if (doc != NULL && fp != NULL) {
        dom_dump(doc, fp, ini_print_dom_node, NULL);
    }
}

/****************************************************************************
 * section, entry, and comment lookup / mutation
 ****************************************************************************/

/**
 * @brief Find a section node by case-insensitive name.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name (case-insensitive), or NULL/`""` for global scope.
 * @return Matching @c ini_node (`INI_SECTION` or `INI_ROOT`), or NULL if not found.
 */
ini_node *ini_find_section(const dom_tree *doc, const char *section)
{
    ini_node *root;
    ini_node *child;

    if (doc == NULL) {
        return NULL;
    }

    root = (ini_node *)dom_root(doc);
    if (section == NULL || *section == '\0') {
        return root;
    }

    for (child = (ini_node *)dom_first_child(root);
         child != NULL;
         child = (ini_node *)dom_next_sibling(child)) {
        if (child->type == INI_SECTION && child->name != NULL &&
            ini_strcasecmp(sbuf_cstr(child->name), section) == 0) {
            return child;
        }
    }

    return NULL;
}

/**
 * @brief Find an existing section by name or create and append it if absent.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name (case-insensitive), or NULL/`""` for global scope.
 * @return Existing or newly created @c ini_node, or NULL on error.
 */
ini_node *ini_ensure_section(dom_tree *doc, const char *section)
{
    ini_node *sec;
    ini_node *root;
    ini_node *last;

    if (doc == NULL) {
        return NULL;
    }

    sec = ini_find_section(doc, section);
    if (sec != NULL) {
        return sec;
    }

    sec = ini_alloc_node(INI_SECTION);
    if (sec == NULL) {
        return NULL;
    }

    sec->name = sbuf_from_cstr(section);
    if (sec->name == NULL) {
        ini_freenode(sec);
        return NULL;
    }
    sbuf_trim(sec->name);

    if (sbuf_len(sec->name) == 0) {
        ini_freenode(sec);
        return NULL;
    }

    /* re-check after trimming in case caller passed padded section name */
    {
        ini_node *existing = ini_find_section(doc, sbuf_cstr(sec->name));
        if (existing != NULL) {
            ini_freenode(sec);
            return existing;
        }
    }

    root = (ini_node *)dom_root(doc);
    last = (ini_node *)dom_last_child(root);

    /* insert a visual blank separator before appending a new section */
    if (last != NULL && last->type != INI_BLANK) {
        ini_node *blank = ini_alloc_node(INI_BLANK);
        if (blank != NULL) {
            if (dom_append_child(doc, root, blank) == NULL) {
                ini_freenode(blank);
            }
        }
    }

    if (dom_append_child(doc, root, sec) == NULL) {
        ini_freenode(sec);
        return NULL;
    }

    return sec;
}

/**
 * @brief Find an entry (`INI_ENTRY`) by case-insensitive section and key names.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name (case-insensitive).
 * @return Matching `INI_ENTRY` node, or NULL if not found.
 */
ini_node *ini_find_entry(const dom_tree *doc, const char *section, const char *key)
{
    ini_node *sec;
    ini_node *child;

    if (doc == NULL || key == NULL || *key == '\0') {
        return NULL;
    }

    sec = ini_find_section(doc, section);
    if (sec == NULL) {
        return NULL;
    }

    for (child = (ini_node *)dom_first_child(sec);
         child != NULL;
         child = (ini_node *)dom_next_sibling(child)) {
        if (child->type == INI_ENTRY && child->name != NULL &&
            ini_strcasecmp(sbuf_cstr(child->name), key) == 0) {
            return child;
        }
    }

    return NULL;
}

/**
 * @brief Delete a single key-value entry from a section (or global scope).
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name to delete (case-insensitive).
 * @return `INI_OK` on deletion, `INI_ERR_NOTFOUND` if absent, or `INI_ERR_INVALID`.
 */
int ini_delete_key(dom_tree *doc, const char *section, const char *key)
{
    ini_node *entry;

    entry = ini_find_entry(doc, section, key);
    if (entry == NULL) {
        return INI_ERR_NOTFOUND;
    }

    return (dom_delete(doc, entry, ini_freenode_cb, NULL) == 0) ? INI_OK : INI_ERR_INVALID;
}

/**
 * @brief Delete an entire section and all of its child entries and comments.
 *
 * @param doc     Target INI DOM tree.
 * @param section Non-empty section name to delete (case-insensitive).
 * @return `INI_OK` on deletion, `INI_ERR_NOTFOUND` if absent, or `INI_ERR_INVALID`.
 */
int ini_delete_section(dom_tree *doc, const char *section)
{
    ini_node *sec;

    if (section == NULL || *section == '\0') {
        return INI_ERR_INVALID;
    }

    sec = ini_find_section(doc, section);
    if (sec == NULL) {
        return INI_ERR_NOTFOUND;
    }

    return (dom_delete(doc, sec, ini_freenode_cb, NULL) == 0) ? INI_OK : INI_ERR_INVALID;
}

/**
 * @brief Append a standalone full-line comment to a section (or global scope).
 *
 * @param doc          Target INI DOM tree.
 * @param section      Section name, or NULL/`""` for global scope.
 * @param comment      Comment text (without leading delimiter).
 * @param comment_char Delimiter character (`';'` or `'#'`; defaults to `';'`).
 * @return Newly created `INI_COMMENT` node, or NULL on failure.
 */
ini_node *ini_add_comment(dom_tree *doc, const char *section,
                          const char *comment, char comment_char)
{
    ini_node *parent;
    ini_node *cnode;

    if (doc == NULL) {
        return NULL;
    }

    parent = ini_ensure_section(doc, section);
    if (parent == NULL) {
        return NULL;
    }

    cnode = ini_alloc_node(INI_COMMENT);
    if (cnode == NULL) {
        return NULL;
    }

    cnode->comment_char = (comment_char == '#') ? '#' : ';';
    cnode->value = sbuf_from_cstr((comment != NULL) ? comment : "");
    if (cnode->value == NULL || dom_append_child(doc, parent, cnode) == NULL) {
        ini_freenode(cnode);
        return NULL;
    }

    return cnode;
}

/**
 * @brief Insert a standalone full-line comment immediately before @p target.
 *
 * @param doc          Target INI DOM tree.
 * @param target       Existing child node (must not be `INI_ROOT`).
 * @param comment      Comment text (without leading delimiter).
 * @param comment_char Delimiter character (`';'` or `'#'`; defaults to `';'`).
 * @return Newly created `INI_COMMENT` node, or NULL on failure.
 */
ini_node *ini_insert_comment_before(dom_tree *doc, ini_node *target,
                                    const char *comment, char comment_char)
{
    ini_node *cnode;

    if (doc == NULL || target == NULL || target->type == INI_ROOT) {
        return NULL;
    }

    cnode = ini_alloc_node(INI_COMMENT);
    if (cnode == NULL) {
        return NULL;
    }

    cnode->comment_char = (comment_char == '#') ? '#' : ';';
    cnode->value = sbuf_from_cstr((comment != NULL) ? comment : "");
    if (cnode->value == NULL || dom_insert_before(doc, target, cnode) == NULL) {
        ini_freenode(cnode);
        return NULL;
    }

    return cnode;
}

/**
 * @brief Set, replace, or clear the end-of-line inline comment on a node.
 *
 * @param node         Target `INI_ENTRY` or `INI_SECTION` node.
 * @param comment      Comment text (without leading delimiter), or NULL to remove.
 * @param comment_char Delimiter character (`';'` or `'#'`; defaults to `';'`).
 * @return `INI_OK` on success, `INI_ERR_INVALID` on invalid node, or `INI_ERR_NOMEM`.
 */
int ini_set_inline_comment(ini_node *node, const char *comment, char comment_char)
{
    sbuf *new_comment;

    if (node == NULL || (node->type != INI_ENTRY && node->type != INI_SECTION)) {
        return INI_ERR_INVALID;
    }

    if (comment == NULL) {
        if (node->inline_comment != NULL) {
            sbuf_kill(node->inline_comment);
            node->inline_comment = NULL;
        }
        return INI_OK;
    }

    new_comment = sbuf_from_cstr(comment);
    if (new_comment == NULL) {
        return INI_ERR_NOMEM;
    }

    if (node->inline_comment != NULL) {
        sbuf_kill(node->inline_comment);
    }
    node->inline_comment = new_comment;
    node->comment_char = (comment_char == '#') ? '#' : ';';
    return INI_OK;
}

/****************************************************************************
 * typed getters and setters
 ****************************************************************************/

/**
 * @brief Retrieve a string value by section and key.
 *
 * @param doc      Source INI DOM tree.
 * @param section  Section name, or NULL/`""` for global scope.
 * @param key      Key name (case-insensitive).
 * @param fallback Value returned if the section or key does not exist.
 * @return NUL-terminated string value, or @p fallback.
 */
const char *ini_get_str(const dom_tree *doc, const char *section,
                        const char *key, const char *fallback)
{
    ini_node *entry = ini_find_entry(doc, section, key);
    if (entry == NULL || entry->value == NULL) {
        return fallback;
    }
    return sbuf_cstr(entry->value);
}

/**
 * @brief Retrieve and parse a signed `long` integer value.
 *
 * @param doc      Source INI DOM tree.
 * @param section  Section name, or NULL/`""` for global scope.
 * @param key      Key name (case-insensitive).
 * @param fallback Value returned if missing or not a valid integer.
 * @return Parsed @c long integer, or @p fallback.
 */
long ini_get_int(const dom_tree *doc, const char *section,
                 const char *key, long fallback)
{
    const char *s;
    char *endptr;
    long val;

    s = ini_get_str(doc, section, key, NULL);
    if (s == NULL || *s == '\0') {
        return fallback;
    }

    errno = 0;
    val = strtol(s, &endptr, 0); /* supports decimal, 0x hex, and 0 octal */
    if (errno == ERANGE || endptr == s) {
        return fallback;
    }
    while (*endptr != '\0') {
        if (!isspace((unsigned char)*endptr)) {
            return fallback;
        }
        endptr++;
    }
    return val;
}

/**
 * @brief Retrieve and parse a floating-point `double` value.
 *
 * @param doc      Source INI DOM tree.
 * @param section  Section name, or NULL/`""` for global scope.
 * @param key      Key name (case-insensitive).
 * @param fallback Value returned if missing or not a valid floating-point number.
 * @return Parsed @c double value, or @p fallback.
 */
double ini_get_double(const dom_tree *doc, const char *section,
                      const char *key, double fallback)
{
    const char *s;
    char *endptr;
    double val;

    s = ini_get_str(doc, section, key, NULL);
    if (s == NULL || *s == '\0') {
        return fallback;
    }

    errno = 0;
    val = strtod(s, &endptr);
    if (errno == ERANGE || endptr == s) {
        return fallback;
    }
    while (*endptr != '\0') {
        if (!isspace((unsigned char)*endptr)) {
            return fallback;
        }
        endptr++;
    }
    return val;
}

/**
 * @brief Retrieve and parse a boolean value (`1`/`true`/`yes`/`on` vs `0`/`false`/`no`/`off`).
 *
 * @param doc      Source INI DOM tree.
 * @param section  Section name, or NULL/`""` for global scope.
 * @param key      Key name (case-insensitive).
 * @param fallback Value returned if missing or unrecognized.
 * @return `1` for true, `0` for false, or @p fallback.
 */
int ini_get_bool(const dom_tree *doc, const char *section,
                 const char *key, int fallback)
{
    const char *s;

    s = ini_get_str(doc, section, key, NULL);
    if (s == NULL || *s == '\0') {
        return fallback;
    }

    if (ini_strcasecmp(s, "1") == 0 ||
        ini_strcasecmp(s, "true") == 0 ||
        ini_strcasecmp(s, "yes") == 0 ||
        ini_strcasecmp(s, "on") == 0) {
        return 1;
    }

    if (ini_strcasecmp(s, "0") == 0 ||
        ini_strcasecmp(s, "false") == 0 ||
        ini_strcasecmp(s, "no") == 0 ||
        ini_strcasecmp(s, "off") == 0) {
        return 0;
    }

    return fallback;
}

/**
 * @brief Create or update a string key-value entry, preserving any existing inline comment.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Non-empty key name.
 * @param value   String value to store (NULL treated as empty string `""`).
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node *ini_set_str(dom_tree *doc, const char *section,
                      const char *key, const char *value)
{
    ini_node *entry;
    ini_node *sec;
    ini_node *last_child;
    sbuf *trimmed_key;
    sbuf *new_val;

    if (doc == NULL || key == NULL || *key == '\0') {
        return NULL;
    }

    trimmed_key = sbuf_from_cstr(key);
    if (trimmed_key == NULL) {
        return NULL;
    }
    sbuf_trim(trimmed_key);
    if (sbuf_len(trimmed_key) == 0) {
        sbuf_kill(trimmed_key);
        return NULL;
    }

    entry = ini_find_entry(doc, section, sbuf_cstr(trimmed_key));
    if (entry != NULL) {
        sbuf_kill(trimmed_key);
        new_val = sbuf_from_cstr((value != NULL) ? value : "");
        if (new_val == NULL) {
            return NULL;
        }
        if (entry->value != NULL) {
            sbuf_kill(entry->value);
        }
        entry->value = new_val;
        return entry;
    }

    sec = ini_ensure_section(doc, section);
    if (sec == NULL) {
        sbuf_kill(trimmed_key);
        return NULL;
    }

    entry = ini_alloc_node(INI_ENTRY);
    if (entry == NULL) {
        sbuf_kill(trimmed_key);
        return NULL;
    }

    entry->name = trimmed_key;
    entry->value = sbuf_from_cstr((value != NULL) ? value : "");
    if (entry->value == NULL) {
        ini_freenode(entry);
        return NULL;
    }

    /* insert before trailing blank lines at the end of a section */
    last_child = (ini_node *)dom_last_child(sec);
    if (last_child != NULL && last_child->type == INI_BLANK) {
        while (last_child != NULL && last_child->type == INI_BLANK) {
            ini_node *prev = (ini_node *)dom_prev_sibling(last_child);
            if (prev == NULL || prev->type != INI_BLANK) {
                break;
            }
            last_child = prev;
        }
        if (dom_insert_before(doc, last_child, entry) == NULL) {
            ini_freenode(entry);
            return NULL;
        }
    } else {
        if (dom_append_child(doc, sec, entry) == NULL) {
            ini_freenode(entry);
            return NULL;
        }
    }

    return entry;
}

/**
 * @brief Create or update a signed `long` integer entry, preserving any existing inline comment.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Non-empty key name.
 * @param value   Integer value to format and store.
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node *ini_set_int(dom_tree *doc, const char *section,
                      const char *key, long value)
{
    sbuf *tmp;
    ini_node *res;

    tmp = sbuf_init(32);
    if (tmp == NULL) {
        return NULL;
    }

    if (sbuf_append_int(tmp, value) != 0) {
        sbuf_kill(tmp);
        return NULL;
    }

    res = ini_set_str(doc, section, key, sbuf_cstr(tmp));
    sbuf_kill(tmp);
    return res;
}

/**
 * @brief Create or update a `double` floating-point entry, preserving any existing inline comment.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Non-empty key name.
 * @param value   Floating-point value to format and store.
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node *ini_set_double(dom_tree *doc, const char *section,
                         const char *key, double value)
{
    char buf[64];
    sprintf(buf, "%.15g", value);
    return ini_set_str(doc, section, key, buf);
}

/**
 * @brief Create or update a boolean entry (`"true"` or `"false"`), preserving any inline comment.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Non-empty key name.
 * @param value   Non-zero for `"true"`, zero for `"false"`.
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node *ini_set_bool(dom_tree *doc, const char *section,
                       const char *key, int value)
{
    return ini_set_str(doc, section, key, value ? "true" : "false");
}

/****************************************************************************
 * Hex and MIME Base64 binary codecs and INI accessors
 ****************************************************************************/

/**
 * @brief Encode raw binary bytes as hexadecimal text into an @c sbuf.
 *
 * @param data      Pointer to binary source bytes.
 * @param len       Length of @p data in bytes.
 * @param uppercase Non-zero for uppercase hex digits (`0-9A-F`), zero for lowercase.
 * @param out       Destination @c sbuf buffer (appended to).
 * @return `INI_OK` on success, `INI_ERR_INVALID` on bad inputs, or `INI_ERR_NOMEM`.
 */
int ini_encode_hex(const void *data, size_t len, int uppercase, sbuf *out)
{
    const unsigned char *bytes;
    const char *digits;
    size_t i;
    char pair[2];

    if (out == NULL || (data == NULL && len > 0) || len > ((size_t)-1) / 2) {
        return INI_ERR_INVALID;
    }

    if (len == 0) {
        return INI_OK;
    }

    if (sbuf_reserve(out, len * 2) != 0) {
        return INI_ERR_NOMEM;
    }

    bytes = (const unsigned char *)data;
    digits = uppercase ? "0123456789ABCDEF" : "0123456789abcdef";

    for (i = 0; i < len; i++) {
        pair[0] = digits[(bytes[i] >> 4) & 0x0F];
        pair[1] = digits[bytes[i] & 0x0F];
        if (sbuf_append_mem(out, pair, 2) != 0) {
            return INI_ERR_NOMEM;
        }
    }

    return INI_OK;
}

/**
 * @brief Decode hexadecimal text (with optional whitespace or `:` separators) into binary bytes.
 *
 * @param hex_str Pointer to hexadecimal text.
 * @param hex_len Length of @p hex_str in bytes.
 * @param out_bin Destination @c sbuf buffer (appended to).
 * @return `INI_OK` on success, `INI_ERR_DECODE` on malformed hex, or `INI_ERR_NOMEM`.
 */
int ini_decode_hex(const char *hex_str, size_t hex_len, sbuf *out_bin)
{
    size_t i;
    int hi;
    int lo;

    if (hex_str == NULL || out_bin == NULL) {
        return INI_ERR_INVALID;
    }

    hi = -1;
    for (i = 0; i < hex_len; i++) {
        unsigned char ch = (unsigned char)hex_str[i];
        int nib;

        /* allow optional whitespace or ':' separators in hex strings */
        if (isspace(ch) || ch == ':') {
            continue;
        }

        nib = ini_hex_nibble(ch);
        if (nib < 0) {
            return INI_ERR_DECODE;
        }

        if (hi < 0) {
            hi = nib;
        } else {
            lo = nib;
            if (sbuf_append_char(out_bin, (char)((hi << 4) | lo)) != 0) {
                return INI_ERR_NOMEM;
            }
            hi = -1;
        }
    }

    if (hi >= 0) {
        return INI_ERR_DECODE; /* odd number of hex nibbles */
    }

    return INI_OK;
}

/**
 * @brief Encode raw binary bytes as MIME Base64 text into an @c sbuf.
 *
 * @param data Pointer to binary source bytes.
 * @param len  Length of @p data in bytes.
 * @param out  Destination @c sbuf buffer (appended to).
 * @return `INI_OK` on success, `INI_ERR_INVALID` on bad inputs, or `INI_ERR_NOMEM`.
 */
int ini_encode_base64(const void *data, size_t len, sbuf *out)
{
    const unsigned char *bytes;
    size_t i;
    char quad[4];
    unsigned long triple;

    if (out == NULL || (data == NULL && len > 0) ||
        len > (((size_t)-1) / 4) * 3) {
        return INI_ERR_INVALID;
    }

    if (len == 0) {
        return INI_OK;
    }

    if (sbuf_reserve(out, ((len + 2) / 3) * 4) != 0) {
        return INI_ERR_NOMEM;
    }

    bytes = (const unsigned char *)data;
    i = 0;

    while (i + 3 <= len) {
        triple = ((unsigned long)bytes[i] << 16) |
                 ((unsigned long)bytes[i + 1] << 8) |
                 ((unsigned long)bytes[i + 2]);
        quad[0] = g_b64_enc_table[(triple >> 18) & 0x3F];
        quad[1] = g_b64_enc_table[(triple >> 12) & 0x3F];
        quad[2] = g_b64_enc_table[(triple >> 6) & 0x3F];
        quad[3] = g_b64_enc_table[triple & 0x3F];
        if (sbuf_append_mem(out, quad, 4) != 0) {
            return INI_ERR_NOMEM;
        }
        i += 3;
    }

    if (i < len) {
        size_t rem = len - i;
        triple = ((unsigned long)bytes[i] << 16);
        if (rem == 2) {
            triple |= ((unsigned long)bytes[i + 1] << 8);
        }
        quad[0] = g_b64_enc_table[(triple >> 18) & 0x3F];
        quad[1] = g_b64_enc_table[(triple >> 12) & 0x3F];
        quad[2] = (rem == 2) ? g_b64_enc_table[(triple >> 6) & 0x3F] : '=';
        quad[3] = '=';
        if (sbuf_append_mem(out, quad, 4) != 0) {
            return INI_ERR_NOMEM;
        }
    }

    return INI_OK;
}

/**
 * @brief Decode MIME Base64 text (ignoring ASCII whitespace) into binary bytes.
 *
 * @param b64_str Pointer to Base64 text.
 * @param b64_len Length of @p b64_str in bytes.
 * @param out_bin Destination @c sbuf buffer (appended to).
 * @return `INI_OK` on success, `INI_ERR_DECODE` on malformed Base64, or `INI_ERR_NOMEM`.
 */
int ini_decode_base64(const char *b64_str, size_t b64_len, sbuf *out_bin)
{
    size_t i;
    int group[4];
    int gcount;
    int pad_seen;

    if (b64_str == NULL || out_bin == NULL) {
        return INI_ERR_INVALID;
    }

    gcount = 0;
    pad_seen = 0;

    for (i = 0; i < b64_len; i++) {
        unsigned char ch = (unsigned char)b64_str[i];

        if (isspace(ch)) {
            continue;
        }

        if (ch == '=') {
            if (gcount < 2) {
                return INI_ERR_DECODE;
            }
            group[gcount++] = -2;
            pad_seen = 1;
        } else {
            int val;
            if (pad_seen) {
                return INI_ERR_DECODE; /* non-padding after '=' */
            }
            val = ini_b64_val(ch);
            if (val < 0) {
                return INI_ERR_DECODE;
            }
            group[gcount++] = val;
        }

        if (gcount == 4) {
            unsigned long triple;
            if (group[0] < 0 || group[1] < 0) {
                return INI_ERR_DECODE;
            }
            if (group[2] == -2 && group[3] != -2) {
                return INI_ERR_DECODE;
            }

            triple = ((unsigned long)group[0] << 18) |
                     ((unsigned long)group[1] << 12) |
                     ((unsigned long)(group[2] >= 0 ? group[2] : 0) << 6) |
                     ((unsigned long)(group[3] >= 0 ? group[3] : 0));

            if (sbuf_append_char(out_bin, (char)((triple >> 16) & 0xFF)) != 0) {
                return INI_ERR_NOMEM;
            }
            if (group[2] >= 0) {
                if (sbuf_append_char(out_bin, (char)((triple >> 8) & 0xFF)) != 0) {
                    return INI_ERR_NOMEM;
                }
            }
            if (group[3] >= 0) {
                if (sbuf_append_char(out_bin, (char)(triple & 0xFF)) != 0) {
                    return INI_ERR_NOMEM;
                }
            }
            gcount = 0;
        }
    }

    if (gcount != 0) {
        return INI_ERR_DECODE;
    }

    return INI_OK;
}

/**
 * @brief Encode a binary buffer as hexadecimal and store it under @p section / @p key.
 *
 * @param doc       Target INI DOM tree.
 * @param section   Section name, or NULL/`""` for global scope.
 * @param key       Non-empty key name.
 * @param data      Pointer to binary source bytes.
 * @param len       Length of @p data in bytes.
 * @param uppercase Non-zero for uppercase hex digits (`0-9A-F`), zero for lowercase.
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node *ini_set_hex(dom_tree *doc, const char *section, const char *key,
                      const void *data, size_t len, int uppercase)
{
    sbuf *hex;
    ini_node *res;

    if (doc == NULL || key == NULL || *key == '\0' ||
        (data == NULL && len > 0) || len > ((size_t)-1) / 2) {
        return NULL;
    }

    hex = sbuf_init(len * 2);
    if (hex == NULL) {
        return NULL;
    }

    if (ini_encode_hex(data, len, uppercase, hex) != INI_OK) {
        sbuf_kill(hex);
        return NULL;
    }

    res = ini_set_str(doc, section, key, sbuf_cstr(hex));
    sbuf_kill(hex);
    return res;
}

/**
 * @brief Decode a hexadecimal-encoded entry into an @c sbuf binary buffer.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name (case-insensitive).
 * @param out_bin Destination @c sbuf cleared and populated with decoded bytes.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int ini_get_hex_sbuf(const dom_tree *doc, const char *section, const char *key,
                     sbuf *out_bin)
{
    ini_node *entry;

    if (doc == NULL || key == NULL || out_bin == NULL) {
        return INI_ERR_INVALID;
    }

    entry = ini_find_entry(doc, section, key);
    if (entry == NULL || entry->value == NULL) {
        return INI_ERR_NOTFOUND;
    }

    sbuf_clear(out_bin);
    return ini_decode_hex(sbuf_cstr(entry->value), sbuf_len(entry->value), out_bin);
}

/**
 * @brief Decode a hexadecimal-encoded entry into a caller-supplied byte buffer.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name (case-insensitive).
 * @param out_buf Destination buffer, or NULL to query required byte count.
 * @param max_len Capacity of @p out_buf in bytes.
 * @param out_len Optional output receiving the decoded byte count.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int ini_get_hex(const dom_tree *doc, const char *section, const char *key,
                void *out_buf, size_t max_len, size_t *out_len)
{
    sbuf *tmp;
    int rc;
    size_t decoded_len;

    tmp = sbuf_init(0);
    if (tmp == NULL) {
        return INI_ERR_NOMEM;
    }

    rc = ini_get_hex_sbuf(doc, section, key, tmp);
    if (rc != INI_OK) {
        sbuf_kill(tmp);
        return rc;
    }

    decoded_len = sbuf_len(tmp);
    if (out_len != NULL) {
        *out_len = decoded_len;
    }

    if (out_buf == NULL) {
        sbuf_kill(tmp);
        return INI_OK;
    }

    if (decoded_len > max_len) {
        sbuf_kill(tmp);
        return INI_ERR_BUFSIZE;
    }

    if (decoded_len > 0) {
        memcpy(out_buf, sbuf_cstr(tmp), decoded_len);
    }

    sbuf_kill(tmp);
    return INI_OK;
}

/**
 * @brief Encode a binary buffer as MIME Base64 and store it under @p section / @p key.
 *
 * @param doc     Target INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Non-empty key name.
 * @param data    Pointer to binary source bytes.
 * @param len     Length of @p data in bytes.
 * @return Created or updated `INI_ENTRY` node, or NULL on error.
 */
ini_node *ini_set_base64(dom_tree *doc, const char *section, const char *key,
                         const void *data, size_t len)
{
    sbuf *b64;
    ini_node *res;

    if (doc == NULL || key == NULL || *key == '\0' ||
        (data == NULL && len > 0) || len > (((size_t)-1) / 4) * 3) {
        return NULL;
    }

    b64 = sbuf_init(((len + 2) / 3) * 4);
    if (b64 == NULL) {
        return NULL;
    }

    if (ini_encode_base64(data, len, b64) != INI_OK) {
        sbuf_kill(b64);
        return NULL;
    }

    res = ini_set_str(doc, section, key, sbuf_cstr(b64));
    sbuf_kill(b64);
    return res;
}

/**
 * @brief Decode a MIME Base64-encoded entry into an @c sbuf binary buffer.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name (case-insensitive).
 * @param out_bin Destination @c sbuf cleared and populated with decoded bytes.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int ini_get_base64_sbuf(const dom_tree *doc, const char *section, const char *key,
                        sbuf *out_bin)
{
    ini_node *entry;

    if (doc == NULL || key == NULL || out_bin == NULL) {
        return INI_ERR_INVALID;
    }

    entry = ini_find_entry(doc, section, key);
    if (entry == NULL || entry->value == NULL) {
        return INI_ERR_NOTFOUND;
    }

    sbuf_clear(out_bin);
    return ini_decode_base64(sbuf_cstr(entry->value), sbuf_len(entry->value), out_bin);
}

/**
 * @brief Decode a MIME Base64-encoded entry into a caller-supplied byte buffer.
 *
 * @param doc     Source INI DOM tree.
 * @param section Section name, or NULL/`""` for global scope.
 * @param key     Key name (case-insensitive).
 * @param out_buf Destination buffer, or NULL to query required byte count.
 * @param max_len Capacity of @p out_buf in bytes.
 * @param out_len Optional output receiving the decoded byte count.
 * @return `INI_OK` on success, or a negative `INI_ERR_*` code on failure.
 */
int ini_get_base64(const dom_tree *doc, const char *section, const char *key,
                   void *out_buf, size_t max_len, size_t *out_len)
{
    sbuf *tmp;
    int rc;
    size_t decoded_len;

    tmp = sbuf_init(0);
    if (tmp == NULL) {
        return INI_ERR_NOMEM;
    }

    rc = ini_get_base64_sbuf(doc, section, key, tmp);
    if (rc != INI_OK) {
        sbuf_kill(tmp);
        return rc;
    }

    decoded_len = sbuf_len(tmp);
    if (out_len != NULL) {
        *out_len = decoded_len;
    }

    if (out_buf == NULL) {
        sbuf_kill(tmp);
        return INI_OK;
    }

    if (decoded_len > max_len) {
        sbuf_kill(tmp);
        return INI_ERR_BUFSIZE;
    }

    if (decoded_len > 0) {
        memcpy(out_buf, sbuf_cstr(tmp), decoded_len);
    }

    sbuf_kill(tmp);
    return INI_OK;
}