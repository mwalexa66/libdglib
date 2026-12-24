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
 * @file csv.c
 * @brief RFC-4180 streaming (SAX) and tabular (DOM) CSV/TSV parser & serializer.
 */

#include "libdglib.h"
#include "csv.h"
#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

static void csv_set_err(csv_error *err, const csv_sax_callbacks *cb, void *ctx,
                        int code, size_t line, size_t col, const char *msg)
{
    if (err != NULL) {
        size_t n;
        err->code = code;
        err->line = line;
        err->col  = col;
        n = (msg != NULL) ? strlen(msg) : 0;
        if (n >= sizeof(err->message)) {
            n = sizeof(err->message) - 1;
        }
        if (n > 0) {
            memcpy(err->message, msg, n);
        }
        err->message[n] = '\0';
    }
    if (cb != NULL && cb->on_error != NULL) {
        cb->on_error(ctx, code, line, col, (msg != NULL) ? msg : "");
    }
}

void EXPORT csv_options_default(csv_options *opts)
{
    if (opts == NULL) {
        return;
    }
    opts->delimiter        = ',';
    opts->quote            = '"';
    opts->comment          = '\0';
    opts->has_header       = 0;
    opts->trim_unquoted    = 0;
    opts->skip_empty_lines = 1;
    opts->strict_quotes    = 0;
    opts->skip_bom         = 1;
}

static char *csv_strndup(const char *s, size_t len)
{
    char *out = (char *)g_dg_alloc.malloc_fn(len + 1);
    if (out != NULL) {
        if (len > 0 && s != NULL) {
            memcpy(out, s, len);
        }
        out[len] = '\0';
    }
    return out;
}

/* =========================================================================
 * Unified Byte-Source Streaming SAX Engine (works over memory OR FILE*)
 * ========================================================================= */
typedef struct csv_src {
    const unsigned char *mem;
    size_t               mem_len;
    size_t               mem_pos;
    FILE                *fp;
    unsigned char        io_buf[8192];
    size_t               io_pos;
    size_t               io_len;
    int                  has_pushback;
    int                  pushback_ch;
} csv_src;

static void csv_src_init_mem(csv_src *src, const char *data, size_t len)
{
    src->mem          = (const unsigned char *)data;
    src->mem_len      = (data != NULL) ? len : 0;
    src->mem_pos      = 0;
    src->fp           = NULL;
    src->io_pos       = 0;
    src->io_len       = 0;
    src->has_pushback = 0;
    src->pushback_ch  = EOF;
}

static void csv_src_init_fp(csv_src *src, FILE *fp)
{
    src->mem          = NULL;
    src->mem_len      = 0;
    src->mem_pos      = 0;
    src->fp           = fp;
    src->io_pos       = 0;
    src->io_len       = 0;
    src->has_pushback = 0;
    src->pushback_ch  = EOF;
}

static int csv_src_getc(csv_src *src)
{
    if (src->has_pushback) {
        src->has_pushback = 0;
        return src->pushback_ch;
    }
    if (src->fp != NULL) {
        if (src->io_pos >= src->io_len) {
            src->io_len = fread(src->io_buf, 1, sizeof(src->io_buf), src->fp);
            src->io_pos = 0;
            if (src->io_len == 0) {
                return EOF;
            }
        }
        return (int)src->io_buf[src->io_pos++];
    }
    if (src->mem_pos >= src->mem_len) {
        return EOF;
    }
    return (int)src->mem[src->mem_pos++];
}

static void csv_src_ungetc(csv_src *src, int ch)
{
    if (ch != EOF) {
        src->has_pushback = 1;
        src->pushback_ch  = ch;
    }
}

static void csv_trim_field_span(const char *data, size_t len,
                                const char **out_ptr, size_t *out_len)
{
    size_t start = 0;
    size_t end   = len;

    while (start < end && (data[start] == ' ' || data[start] == '\t')) {
        start++;
    }
    while (end > start && (data[end - 1] == ' ' || data[end - 1] == '\t')) {
        end--;
    }
    *out_ptr = data + start;
    *out_len = end - start;
}

static int csv_emit_field(const csv_sax_callbacks *cb, void *ctx,
                          size_t row_idx, size_t col_idx,
                          sbuf *field, int was_quoted, int trim_unquoted)
{
    const char *ptr;
    size_t len;

    if (cb->on_field == NULL) {
        return 0;
    }
    ptr = (field->data != NULL) ? field->data : "";
    len = field->len;
    if (!was_quoted && trim_unquoted) {
        csv_trim_field_span(ptr, len, &ptr, &len);
    }
    return cb->on_field(ctx, row_idx, col_idx, ptr, len, was_quoted);
}

static int csv_sax_run(csv_src *src, const csv_options *user_opts,
                       const csv_sax_callbacks *cb, void *ctx,
                       csv_error *err_out)
{
    csv_options opts;
    sbuf *field;
    size_t line = 1;
    size_t col  = 1;
    size_t row_idx = 0;
    int ch;

    if (cb == NULL) {
        csv_set_err(err_out, NULL, ctx, CSV_ERR_INVALID, 1, 1, "NULL callback table");
        return CSV_ERR_INVALID;
    }

    if (user_opts != NULL) {
        opts = *user_opts;
        if (opts.delimiter == '\0') {
            opts.delimiter = ',';
        }
    } else {
        csv_options_default(&opts);
    }

    if (err_out != NULL) {
        memset(err_out, 0, sizeof(*err_out));
        err_out->code = CSV_OK;
    }

    /* Skip optional UTF-8 BOM (EF BB BF) */
    if (opts.skip_bom) {
        int b0 = csv_src_getc(src);
        if (b0 == 0xEF) {
            int b1 = csv_src_getc(src);
            if (b1 == 0xBB) {
                int b2 = csv_src_getc(src);
                if (b2 != 0xBF) {
                    /* Not a BOM: unlikely raw 0xEF 0xBB start; push back b2 */
                    csv_src_ungetc(src, b2);
                }
            } else {
                csv_src_ungetc(src, b1);
            }
        } else {
            csv_src_ungetc(src, b0);
        }
    }

    field = sbuf_init(0);
    if (field == NULL) {
        csv_set_err(err_out, cb, ctx, CSV_ERR_NOMEM, line, col, "out of memory");
        return CSV_ERR_NOMEM;
    }

    for (;;) {
        size_t col_idx = 0;
        int row_started = 0;

        /* Peek first byte of potential row */
        ch = csv_src_getc(src);
        if (ch == EOF) {
            break;
        }

        /* Handle blank lines */
        if (ch == '\r' || ch == '\n') {
            if (ch == '\r') {
                int nxt = csv_src_getc(src);
                if (nxt != '\n') {
                    csv_src_ungetc(src, nxt);
                }
            }
            if (!opts.skip_empty_lines) {
                if (cb->on_row_start != NULL && cb->on_row_start(ctx, row_idx) != 0) {
                    sbuf_kill(field);
                    csv_set_err(err_out, cb, ctx, CSV_ERR_ABORTED, line, col, "aborted by callback");
                    return CSV_ERR_ABORTED;
                }
                if (cb->on_row_end != NULL && cb->on_row_end(ctx, row_idx, 0) != 0) {
                    sbuf_kill(field);
                    csv_set_err(err_out, cb, ctx, CSV_ERR_ABORTED, line, col, "aborted by callback");
                    return CSV_ERR_ABORTED;
                }
                row_idx++;
            }
            line++;
            col = 1;
            continue;
        }

        /* Handle optional comment lines */
        if (opts.comment != '\0' && (char)ch == opts.comment) {
            while (ch != EOF && ch != '\n' && ch != '\r') {
                ch = csv_src_getc(src);
            }
            if (ch == '\r') {
                int nxt = csv_src_getc(src);
                if (nxt != '\n') {
                    csv_src_ungetc(src, nxt);
                }
            }
            line++;
            col = 1;
            continue;
        }

        csv_src_ungetc(src, ch);

        if (cb->on_row_start != NULL && cb->on_row_start(ctx, row_idx) != 0) {
            sbuf_kill(field);
            csv_set_err(err_out, cb, ctx, CSV_ERR_ABORTED, line, col, "aborted by callback");
            return CSV_ERR_ABORTED;
        }
        row_started = 1;

        /* Parse fields in this row */
        for (;;) {
            int was_quoted = 0;
            int ended_row  = 0;

            sbuf_clear(field);
            ch = csv_src_getc(src);

            /* Optional leading space skip before quote when trim_unquoted is active */
            if (opts.trim_unquoted && opts.quote != '\0') {
                while (ch == ' ' || ch == '\t') {
                    if (sbuf_append_char(field, (char)ch) != 0) {
                        sbuf_kill(field);
                        csv_set_err(err_out, cb, ctx, CSV_ERR_NOMEM, line, col, "out of memory");
                        return CSV_ERR_NOMEM;
                    }
                    col++;
                    ch = csv_src_getc(src);
                }
                if (ch != EOF && (char)ch == opts.quote) {
                    sbuf_clear(field);
                }
            }

            if (ch != EOF && opts.quote != '\0' && (char)ch == opts.quote) {
                /* Quoted field */
                size_t q_line = line;
                size_t q_col  = col;
                int closed = 0;
                was_quoted = 1;
                col++;

                while ((ch = csv_src_getc(src)) != EOF) {
                    if ((char)ch == opts.quote) {
                        int nxt = csv_src_getc(src);
                        col++;
                        if (nxt != EOF && (char)nxt == opts.quote) {
                            /* Escaped quote ("") -> literal quote */
                            if (sbuf_append_char(field, opts.quote) != 0) {
                                sbuf_kill(field);
                                csv_set_err(err_out, cb, ctx, CSV_ERR_NOMEM, line, col, "out of memory");
                                return CSV_ERR_NOMEM;
                            }
                            col++;
                        } else {
                            closed = 1;
                            ch = nxt;
                            break;
                        }
                    } else {
                        if (ch == '\r') {
                            int nxt = csv_src_getc(src);
                            if (nxt == '\n') {
                                if (sbuf_append_mem(field, "\r\n", 2) != 0) {
                                    sbuf_kill(field);
                                    csv_set_err(err_out, cb, ctx, CSV_ERR_NOMEM, line, col, "out of memory");
                                    return CSV_ERR_NOMEM;
                                }
                            } else {
                                csv_src_ungetc(src, nxt);
                                if (sbuf_append_char(field, '\r') != 0) {
                                    sbuf_kill(field);
                                    csv_set_err(err_out, cb, ctx, CSV_ERR_NOMEM, line, col, "out of memory");
                                    return CSV_ERR_NOMEM;
                                }
                            }
                            line++;
                            col = 1;
                        } else {
                            if (sbuf_append_char(field, (char)ch) != 0) {
                                sbuf_kill(field);
                                csv_set_err(err_out, cb, ctx, CSV_ERR_NOMEM, line, col, "out of memory");
                                return CSV_ERR_NOMEM;
                            }
                            if (ch == '\n') {
                                line++;
                                col = 1;
                            } else {
                                col++;
                            }
                        }
                    }
                }

                if (!closed) {
                    sbuf_kill(field);
                    csv_set_err(err_out, cb, ctx, CSV_ERR_SYNTAX, q_line, q_col,
                                "unterminated quoted CSV field");
                    return CSV_ERR_SYNTAX;
                }

                /* Consume post-quote whitespace or check strict trailing chars */
                while (ch != EOF && (char)ch != opts.delimiter && ch != '\r' && ch != '\n') {
                    if (ch != ' ' && ch != '\t') {
                        if (opts.strict_quotes) {
                            sbuf_kill(field);
                            csv_set_err(err_out, cb, ctx, CSV_ERR_SYNTAX, line, col,
                                        "unexpected character after closing quote");
                            return CSV_ERR_SYNTAX;
                        }
                        if (sbuf_append_char(field, (char)ch) != 0) {
                            sbuf_kill(field);
                            csv_set_err(err_out, cb, ctx, CSV_ERR_NOMEM, line, col, "out of memory");
                            return CSV_ERR_NOMEM;
                        }
                    }
                    col++;
                    ch = csv_src_getc(src);
                }
            } else {
                /* Unquoted field */
                while (ch != EOF && (char)ch != opts.delimiter && ch != '\r' && ch != '\n') {
                    if (opts.strict_quotes && opts.quote != '\0' && (char)ch == opts.quote) {
                        sbuf_kill(field);
                        csv_set_err(err_out, cb, ctx, CSV_ERR_SYNTAX, line, col,
                                    "unescaped quote inside unquoted field");
                        return CSV_ERR_SYNTAX;
                    }
                    if (sbuf_append_char(field, (char)ch) != 0) {
                        sbuf_kill(field);
                        csv_set_err(err_out, cb, ctx, CSV_ERR_NOMEM, line, col, "out of memory");
                        return CSV_ERR_NOMEM;
                    }
                    col++;
                    ch = csv_src_getc(src);
                }
            }

            /* Emit completed field */
            if (csv_emit_field(cb, ctx, row_idx, col_idx, field,
                               was_quoted, opts.trim_unquoted) != 0) {
                sbuf_kill(field);
                csv_set_err(err_out, cb, ctx, CSV_ERR_ABORTED, line, col, "aborted by callback");
                return CSV_ERR_ABORTED;
            }
            col_idx++;

            if (ch != EOF && (char)ch == opts.delimiter) {
                col++;
                continue; /* Next field on same row (even if empty before EOL/EOF) */
            }

            if (ch == '\r') {
                int nxt = csv_src_getc(src);
                if (nxt != '\n') {
                    csv_src_ungetc(src, nxt);
                }
                line++;
                col = 1;
                ended_row = 1;
            } else if (ch == '\n') {
                line++;
                col = 1;
                ended_row = 1;
            } else {
                /* EOF */
                ended_row = 1;
            }

            if (ended_row) {
                break;
            }
        }

        if (row_started) {
            if (cb->on_row_end != NULL && cb->on_row_end(ctx, row_idx, col_idx) != 0) {
                sbuf_kill(field);
                csv_set_err(err_out, cb, ctx, CSV_ERR_ABORTED, line, col, "aborted by callback");
                return CSV_ERR_ABORTED;
            }
            row_idx++;
        }

        if (ch == EOF) {
            break;
        }
    }

    sbuf_kill(field);

    if (src->fp != NULL && ferror(src->fp)) {
        csv_set_err(err_out, cb, ctx, CSV_ERR_IO, line, col, "stream read I/O error");
        return CSV_ERR_IO;
    }
    return CSV_OK;
}

int EXPORT csv_sax_parse_str(const char *data, size_t len,
                             const csv_options *opts,
                             const csv_sax_callbacks *cb,
                             void *user_ctx,
                             csv_error *err_out)
{
    csv_src src;
    csv_src_init_mem(&src, data, len);
    return csv_sax_run(&src, opts, cb, user_ctx, err_out);
}

int EXPORT csv_sax_parse_stream(FILE *fp,
                                const csv_options *opts,
                                const csv_sax_callbacks *cb,
                                void *user_ctx,
                                csv_error *err_out)
{
    csv_src src;
    if (fp == NULL) {
        csv_set_err(err_out, cb, user_ctx, CSV_ERR_INVALID, 1, 1, "NULL FILE stream");
        return CSV_ERR_INVALID;
    }
    csv_src_init_fp(&src, fp);
    return csv_sax_run(&src, opts, cb, user_ctx, err_out);
}

int EXPORT csv_sax_parse_file(const char *path,
                              const csv_options *opts,
                              const csv_sax_callbacks *cb,
                              void *user_ctx,
                              csv_error *err_out)
{
    FILE *fp;
    int rc;

    if (path == NULL || path[0] == '\0') {
        csv_set_err(err_out, cb, user_ctx, CSV_ERR_INVALID, 1, 1, "empty file path");
        return CSV_ERR_INVALID;
    }
    fp = fopen(path, "rb");
    if (fp == NULL) {
        csv_set_err(err_out, cb, user_ctx, CSV_ERR_IO, 1, 1, "cannot open input file");
        return CSV_ERR_IO;
    }
    rc = csv_sax_parse_stream(fp, opts, cb, user_ctx, err_out);
    fclose(fp);
    return rc;
}

/* =========================================================================
 * Tabular DOM Helpers & SAX-to-DOM Builder
 * ========================================================================= */
static void csv_row_free(csv_row *r)
{
    size_t i;
    if (r == NULL) {
        return;
    }
    for (i = 0; i < r->count; i++) {
        g_dg_alloc.free_fn(r->fields[i]);
    }
    g_dg_alloc.free_fn(r->fields);
    r->fields = NULL;
    r->count  = 0;
    r->cap    = 0;
}

static int csv_row_push_str(csv_row *r, const char *val, size_t len)
{
    char *dup;

    if (r->count >= r->cap) {
        size_t new_cap = (r->cap == 0) ? 8 : (r->cap * 2);
        char **tmp = (char **)g_dg_alloc.realloc_fn(r->fields, new_cap * sizeof(char *));
        if (tmp == NULL) {
            return CSV_ERR_NOMEM;
        }
        r->fields = tmp;
        r->cap    = new_cap;
    }
    dup = csv_strndup(val, len);
    if (dup == NULL) {
        return CSV_ERR_NOMEM;
    }
    r->fields[r->count++] = dup;
    return CSV_OK;
}

static csv_row *csv_doc_append_empty_row(csv_doc *doc)
{
    csv_row *r;

    if (doc->row_count >= doc->row_cap) {
        size_t new_cap = (doc->row_cap == 0) ? 16 : (doc->row_cap * 2);
        csv_row *tmp = (csv_row *)g_dg_alloc.realloc_fn(doc->rows, new_cap * sizeof(csv_row));
        if (tmp == NULL) {
            return NULL;
        }
        doc->rows    = tmp;
        doc->row_cap = new_cap;
    }
    r = &doc->rows[doc->row_count++];
    r->fields = NULL;
    r->count  = 0;
    r->cap    = 0;
    return r;
}

typedef struct csv_dom_builder {
    csv_doc *doc;
    csv_row *active_row;
    int      oom;
} csv_dom_builder;

static int csv_dom_on_row_start(void *ctx, size_t row_idx)
{
    csv_dom_builder *b = (csv_dom_builder *)ctx;

    if (row_idx == 0 && b->doc->opts.has_header) {
        b->active_row = &b->doc->headers;
        return 0;
    }
    b->active_row = csv_doc_append_empty_row(b->doc);
    if (b->active_row == NULL) {
        b->oom = 1;
        return 1;
    }
    return 0;
}

static int csv_dom_on_field(void *ctx, size_t row_idx, size_t col_idx,
                            const char *val, size_t len, int was_quoted)
{
    csv_dom_builder *b = (csv_dom_builder *)ctx;
    (void)row_idx;
    (void)col_idx;
    (void)was_quoted;

    if (b->active_row == NULL) {
        return 1;
    }
    if (csv_row_push_str(b->active_row, val, len) != CSV_OK) {
        b->oom = 1;
        return 1;
    }
    return 0;
}

csv_doc EXPORT *csv_doc_create(const csv_options *opts)
{
    csv_doc *doc = (csv_doc *)g_dg_alloc.calloc_fn(1, sizeof(csv_doc));
    if (doc == NULL) {
        return NULL;
    }
    if (opts != NULL) {
        doc->opts = *opts;
        if (doc->opts.delimiter == '\0') {
            doc->opts.delimiter = ',';
        }
    } else {
        csv_options_default(&doc->opts);
    }
    return doc;
}

static csv_doc *csv_dom_parse_common(csv_src *src, const csv_options *opts,
                                     csv_error *err_out)
{
    csv_doc *doc;
    csv_dom_builder b;
    csv_sax_callbacks cb;
    int rc;

    doc = csv_doc_create(opts);
    if (doc == NULL) {
        csv_set_err(err_out, NULL, NULL, CSV_ERR_NOMEM, 1, 1, "out of memory");
        return NULL;
    }

    b.doc        = doc;
    b.active_row = NULL;
    b.oom        = 0;

    memset(&cb, 0, sizeof(cb));
    cb.on_row_start = csv_dom_on_row_start;
    cb.on_field     = csv_dom_on_field;

    rc = csv_sax_run(src, &doc->opts, &cb, &b, &doc->last_err);
    if (b.oom) {
        rc = CSV_ERR_NOMEM;
        csv_set_err(&doc->last_err, NULL, NULL, CSV_ERR_NOMEM, 1, 1, "out of memory");
    }
    if (err_out != NULL) {
        *err_out = doc->last_err;
    }
    if (rc != CSV_OK) {
        csv_doc_destroy(doc);
        return NULL;
    }
    return doc;
}

csv_doc EXPORT *csv_parse_str(const char *data, size_t len,
                              const csv_options *opts,
                              csv_error *err_out)
{
    csv_src src;
    csv_src_init_mem(&src, data, len);
    return csv_dom_parse_common(&src, opts, err_out);
}

csv_doc EXPORT *csv_parse_stream(FILE *fp,
                                 const csv_options *opts,
                                 csv_error *err_out)
{
    csv_src src;
    if (fp == NULL) {
        csv_set_err(err_out, NULL, NULL, CSV_ERR_INVALID, 1, 1, "NULL FILE stream");
        return NULL;
    }
    csv_src_init_fp(&src, fp);
    return csv_dom_parse_common(&src, opts, err_out);
}

csv_doc EXPORT *csv_parse_file(const char *path,
                               const csv_options *opts,
                               csv_error *err_out)
{
    FILE *fp;
    csv_doc *doc;

    if (path == NULL || path[0] == '\0') {
        csv_set_err(err_out, NULL, NULL, CSV_ERR_INVALID, 1, 1, "empty file path");
        return NULL;
    }
    fp = fopen(path, "rb");
    if (fp == NULL) {
        csv_set_err(err_out, NULL, NULL, CSV_ERR_IO, 1, 1, "cannot open input file");
        return NULL;
    }
    doc = csv_parse_stream(fp, opts, err_out);
    fclose(fp);
    return doc;
}

void EXPORT csv_doc_destroy(csv_doc *doc)
{
    size_t i;

    if (doc == NULL) {
        return;
    }
    csv_row_free(&doc->headers);
    for (i = 0; i < doc->row_count; i++) {
        csv_row_free(&doc->rows[i]);
    }
    g_dg_alloc.free_fn(doc->rows);
    g_dg_alloc.free_fn(doc);
}

/* =========================================================================
 * DOM Inspection & Typed Accessors
 * ========================================================================= */
size_t EXPORT csv_doc_row_count(const csv_doc *doc)
{
    return (doc != NULL) ? doc->row_count : 0;
}

size_t EXPORT csv_doc_col_count(const csv_doc *doc, size_t row_idx)
{
    if (doc == NULL || row_idx >= doc->row_count) {
        return 0;
    }
    return doc->rows[row_idx].count;
}

size_t EXPORT csv_doc_header_count(const csv_doc *doc)
{
    return (doc != NULL) ? doc->headers.count : 0;
}

const char EXPORT *csv_doc_header(const csv_doc *doc, size_t col_idx)
{
    if (doc == NULL || col_idx >= doc->headers.count) {
        return NULL;
    }
    return doc->headers.fields[col_idx];
}

int EXPORT csv_doc_col_index(const csv_doc *doc, const char *col_name)
{
    size_t i;

    if (doc == NULL || col_name == NULL) {
        return -1;
    }
    for (i = 0; i < doc->headers.count; i++) {
        if (strcmp(doc->headers.fields[i], col_name) == 0) {
            return (int)i;
        }
    }
    return -1;
}

const char EXPORT *csv_doc_get(const csv_doc *doc, size_t row_idx, size_t col_idx)
{
    if (doc == NULL || row_idx >= doc->row_count || col_idx >= doc->rows[row_idx].count) {
        return NULL;
    }
    return doc->rows[row_idx].fields[col_idx];
}

const char EXPORT *csv_doc_get_by_name(const csv_doc *doc, size_t row_idx,
                                       const char *col_name)
{
    int idx = csv_doc_col_index(doc, col_name);
    if (idx < 0) {
        return NULL;
    }
    return csv_doc_get(doc, row_idx, (size_t)idx);
}

int EXPORT csv_doc_get_long(const csv_doc *doc, size_t row_idx, size_t col_idx,
                            long *out_val)
{
    const char *s;
    char *endp;
    long v;

    if (out_val == NULL) {
        return 0;
    }
    s = csv_doc_get(doc, row_idx, col_idx);
    if (s == NULL || s[0] == '\0') {
        return 0;
    }
    errno = 0;
    v = strtol(s, &endp, 10);
    if (endp == s || errno == ERANGE) {
        return 0;
    }
    while (*endp == ' ' || *endp == '\t') {
        endp++;
    }
    if (*endp != '\0') {
        return 0;
    }
    *out_val = v;
    return 1;
}

int EXPORT csv_doc_get_double(const csv_doc *doc, size_t row_idx, size_t col_idx,
                              double *out_val)
{
    const char *s;
    char *endp;
    double v;

    if (out_val == NULL) {
        return 0;
    }
    s = csv_doc_get(doc, row_idx, col_idx);
    if (s == NULL || s[0] == '\0') {
        return 0;
    }
    errno = 0;
    v = strtod(s, &endp);
    if (endp == s || errno == ERANGE) {
        return 0;
    }
    while (*endp == ' ' || *endp == '\t') {
        endp++;
    }
    if (*endp != '\0') {
        return 0;
    }
    *out_val = v;
    return 1;
}

int EXPORT csv_doc_foreach_row(const csv_doc *doc, csv_row_visit visit, void *user_ctx)
{
    size_t i;

    if (doc == NULL || visit == NULL) {
        return CSV_ERR_INVALID;
    }
    for (i = 0; i < doc->row_count; i++) {
        int rc = visit(i, &doc->rows[i], user_ctx);
        if (rc != 0) {
            return rc;
        }
    }
    return 0;
}

/* =========================================================================
 * DOM Live Mutation & RFC-4180 Serialization
 * ========================================================================= */
int EXPORT csv_doc_set_headers(csv_doc *doc, const char *const *names, size_t count)
{
    csv_row next_hdr;
    size_t i;

    if (doc == NULL || (names == NULL && count > 0)) {
        return CSV_ERR_INVALID;
    }
    next_hdr.fields = NULL;
    next_hdr.count  = 0;
    next_hdr.cap    = 0;

    for (i = 0; i < count; i++) {
        const char *s = (names[i] != NULL) ? names[i] : "";
        if (csv_row_push_str(&next_hdr, s, strlen(s)) != CSV_OK) {
            csv_row_free(&next_hdr);
            return CSV_ERR_NOMEM;
        }
    }
    csv_row_free(&doc->headers);
    doc->headers         = next_hdr;
    doc->opts.has_header = (count > 0) ? 1 : 0;
    return CSV_OK;
}

int EXPORT csv_doc_add_row(csv_doc *doc, const char *const *fields, size_t count)
{
    csv_row *r;
    size_t i;

    if (doc == NULL || (fields == NULL && count > 0)) {
        return CSV_ERR_INVALID;
    }
    r = csv_doc_append_empty_row(doc);
    if (r == NULL) {
        return CSV_ERR_NOMEM;
    }
    for (i = 0; i < count; i++) {
        const char *s = (fields[i] != NULL) ? fields[i] : "";
        if (csv_row_push_str(r, s, strlen(s)) != CSV_OK) {
            csv_row_free(r);
            doc->row_count--;
            return CSV_ERR_NOMEM;
        }
    }
    return CSV_OK;
}

int EXPORT csv_doc_set_cell(csv_doc *doc, size_t row_idx, size_t col_idx,
                            const char *val)
{
    csv_row *r;
    char *dup;
    const char *s = (val != NULL) ? val : "";

    if (doc == NULL || row_idx >= doc->row_count) {
        return CSV_ERR_INVALID;
    }
    r = &doc->rows[row_idx];
    while (r->count <= col_idx) {
        if (csv_row_push_str(r, "", 0) != CSV_OK) {
            return CSV_ERR_NOMEM;
        }
    }
    dup = csv_strndup(s, strlen(s));
    if (dup == NULL) {
        return CSV_ERR_NOMEM;
    }
    g_dg_alloc.free_fn(r->fields[col_idx]);
    r->fields[col_idx] = dup;
    return CSV_OK;
}

int EXPORT csv_doc_remove_row(csv_doc *doc, size_t row_idx)
{
    size_t i;

    if (doc == NULL || row_idx >= doc->row_count) {
        return CSV_ERR_INVALID;
    }
    csv_row_free(&doc->rows[row_idx]);
    for (i = row_idx + 1; i < doc->row_count; i++) {
        doc->rows[i - 1] = doc->rows[i];
    }
    doc->row_count--;
    return CSV_OK;
}

static int csv_serialize_row(const csv_row *r, char delim, char quote,
                             int quote_all, sbuf *out)
{
    size_t c;

    for (c = 0; c < r->count; c++) {
        const char *s = (r->fields[c] != NULL) ? r->fields[c] : "";
        size_t len = strlen(s);
        int need_q = (quote != '\0' && quote_all) ? 1 : 0;
        size_t i;

        if (c > 0 && sbuf_append_char(out, delim) != 0) {
            return CSV_ERR_NOMEM;
        }

        if (!need_q && quote != '\0') {
            for (i = 0; i < len; i++) {
                if (s[i] == delim || s[i] == quote || s[i] == '\r' || s[i] == '\n') {
                    need_q = 1;
                    break;
                }
            }
        }

        if (need_q) {
            if (sbuf_append_char(out, quote) != 0) {
                return CSV_ERR_NOMEM;
            }
            for (i = 0; i < len; i++) {
                if (s[i] == quote && sbuf_append_char(out, quote) != 0) {
                    return CSV_ERR_NOMEM;
                }
                if (sbuf_append_char(out, s[i]) != 0) {
                    return CSV_ERR_NOMEM;
                }
            }
            if (sbuf_append_char(out, quote) != 0) {
                return CSV_ERR_NOMEM;
            }
        } else if (len > 0) {
            if (sbuf_append_mem(out, s, len) != 0) {
                return CSV_ERR_NOMEM;
            }
        }
    }

    if (sbuf_append_mem(out, "\r\n", 2) != 0) {
        return CSV_ERR_NOMEM;
    }
    return CSV_OK;
}

int EXPORT csv_to_sbuf(const csv_doc *doc, sbuf *out, int quote_all)
{
    char delim;
    char quote;
    size_t i;

    if (doc == NULL || out == NULL) {
        return CSV_ERR_INVALID;
    }
    delim = (doc->opts.delimiter != '\0') ? doc->opts.delimiter : ',';
    quote = doc->opts.quote;

    sbuf_clear(out);
    if (doc->headers.count > 0) {
        if (csv_serialize_row(&doc->headers, delim, quote, quote_all, out) != CSV_OK) {
            return CSV_ERR_NOMEM;
        }
    }
    for (i = 0; i < doc->row_count; i++) {
        if (csv_serialize_row(&doc->rows[i], delim, quote, quote_all, out) != CSV_OK) {
            return CSV_ERR_NOMEM;
        }
    }
    return CSV_OK;
}

int EXPORT csv_save_file(const csv_doc *doc, const char *path, int quote_all)
{
    sbuf *sb;
    FILE *fp;
    int rc;

    if (doc == NULL || path == NULL || path[0] == '\0') {
        return CSV_ERR_INVALID;
    }
    sb = sbuf_init(256);
    if (sb == NULL) {
        return CSV_ERR_NOMEM;
    }
    rc = csv_to_sbuf(doc, sb, quote_all);
    if (rc != CSV_OK) {
        sbuf_kill(sb);
        return rc;
    }
    fp = fopen(path, "wb");
    if (fp == NULL) {
        sbuf_kill(sb);
        return CSV_ERR_IO;
    }
    if (sb->len > 0 && fwrite(sb->data, 1, sb->len, fp) != sb->len) {
        fclose(fp);
        sbuf_kill(sb);
        return CSV_ERR_IO;
    }
    if (fclose(fp) != 0) {
        sbuf_kill(sb);
        return CSV_ERR_IO;
    }
    sbuf_kill(sb);
    return CSV_OK;
}
