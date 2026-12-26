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
 * @file smbconf.c
 * @brief Recursive, comment-aware Samba @c smb.conf SAX and DOM parser implementation.
 *
 * Strictly compliant with ANSI C (C89/C90).
 */

#include "libdglib.h"
#include "smbconf.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SMB_MAX_INCLUDE_DEPTH 64
#define SMB_MAX_COPY_DEPTH    16
#define SMB_READ_CHUNK        4096

/* =========================================================================
 * Internal String, Path, File I/O, and Canonical Key Helpers
 * ========================================================================= */

static void smb_set_error(smb_error *err, int code, const char *file,
                          size_t line, const char *msg)
{
    if (err == NULL) {
        return;
    }
    err->code = code;
    err->line = line;
    if (file != NULL) {
        strncpy(err->file, file, sizeof(err->file) - 1);
        err->file[sizeof(err->file) - 1] = '\0';
    } else {
        err->file[0] = '\0';
    }
    if (msg != NULL) {
        strncpy(err->msg, msg, sizeof(err->msg) - 1);
        err->msg[sizeof(err->msg) - 1] = '\0';
    } else {
        err->msg[0] = '\0';
    }
}

static char *smb_strdup_lower_trim(const char *s)
{
    const char *start;
    const char *end;
    size_t len;
    size_t i;
    char *out;

    if (s == NULL) {
        return NULL;
    }
    start = s;
    while (*start != '\0' && isspace((unsigned char)*start)) {
        start++;
    }
    end = start + strlen(start);
    while (end > start && isspace((unsigned char)end[-1])) {
        end--;
    }
    len = (size_t)(end - start);
    out = (char *)g_dg_alloc.malloc_fn(len + 1);
    if (out == NULL) {
        return NULL;
    }
    for (i = 0; i < len; i++) {
        out[i] = (char)tolower((unsigned char)start[i]);
    }
    out[len] = '\0';
    return out;
}

/*
 * Samba canonical parameter name comparison:
 *  - ignores leading and trailing whitespace
 *  - collapses internal whitespace runs to a single space
 *  - compares ASCII letters case-insensitively
 */
static int smb_canon_key_eq(const char *a, const char *b)
{
    if (a == NULL || b == NULL) {
        return 0;
    }

    while (*a != '\0' && isspace((unsigned char)*a)) {
        a++;
    }
    while (*b != '\0' && isspace((unsigned char)*b)) {
        b++;
    }

    while (*a != '\0' && *b != '\0') {
        int sa = isspace((unsigned char)*a);
        int sb = isspace((unsigned char)*b);

        if (sa || sb) {
            while (*a != '\0' && isspace((unsigned char)*a)) {
                a++;
            }
            while (*b != '\0' && isspace((unsigned char)*b)) {
                b++;
            }
            if (*a == '\0' && *b == '\0') {
                return 1;
            }
            if (!sa || !sb) {
                return 0;
            }
            continue;
        }

        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }

    while (*a != '\0' && isspace((unsigned char)*a)) {
        a++;
    }
    while (*b != '\0' && isspace((unsigned char)*b)) {
        b++;
    }

    return (*a == '\0' && *b == '\0') ? 1 : 0;
}

static int smb_stricmp(const char *a, const char *b)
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
    return (int)(unsigned char)tolower((unsigned char)*a) -
           (int)(unsigned char)tolower((unsigned char)*b);
}

static FILE *smb_fopen_path(const char *filename, const wchar_t *wfilename,
                            const char *mode, const wchar_t *wmode)
{
    if (filename != NULL) {
        return fopen(filename, mode);
    }
#if defined(_WIN32) || defined(_WIN64)
    if (wfilename != NULL) {
        return _wfopen(wfilename, wmode);
    }
#else
    (void)wfilename;
    (void)wmode;
#endif
    return NULL;
}

static int smb_read_stream_all(FILE *fp, sbuf *out)
{
    char chunk[SMB_READ_CHUNK];
    size_t nread;

    while ((nread = fread(chunk, 1, sizeof(chunk), fp)) > 0) {
        if (sbuf_append_mem(out, chunk, nread) != 0) {
            return SMB_ERR_NOMEM;
        }
    }
    if (ferror(fp)) {
        return SMB_ERR_IO;
    }
    return SMB_OK;
}

static int smb_path_is_absolute(const char *p)
{
    if (p == NULL || p[0] == '\0') {
        return 0;
    }
    if (p[0] == '/' || p[0] == '\\') {
        return 1;
    }
    if (isalpha((unsigned char)p[0]) && p[1] == ':' &&
        (p[2] == '/' || p[2] == '\\')) {
        return 1;
    }
    return 0;
}

static int smb_dirname(const char *path, sbuf *out)
{
    const char *slash;
    const char *bslash;
    const char *sep;

    sbuf_clear(out);
    if (path == NULL || path[0] == '\0') {
        return sbuf_append_cstr(out, ".");
    }
    slash = strrchr(path, '/');
    bslash = strrchr(path, '\\');
    sep = slash;
    if (bslash != NULL && (sep == NULL || bslash > sep)) {
        sep = bslash;
    }
    if (sep == NULL) {
        return sbuf_append_cstr(out, ".");
    }
    if (sep == path) {
        return sbuf_append_char(out, *sep);
    }
    return sbuf_append_mem(out, path, (size_t)(sep - path));
}

static int smb_join_path(const char *base_dir, const char *rel_path, sbuf *out)
{
    size_t blen;

    sbuf_clear(out);
    if (rel_path == NULL) {
        return -1;
    }
    if (smb_path_is_absolute(rel_path) || base_dir == NULL ||
        base_dir[0] == '\0' || strcmp(base_dir, ".") == 0) {
        return sbuf_append_cstr(out, rel_path);
    }
    if (sbuf_append_cstr(out, base_dir) != 0) {
        return -1;
    }
    blen = sbuf_len(out);
    if (blen > 0) {
        char last = sbuf_cstr(out)[blen - 1];
        if (last != '/' && last != '\\') {
            if (sbuf_append_char(out, '/') != 0) {
                return -1;
            }
        }
    }
    return sbuf_append_cstr(out, rel_path);
}

/* =========================================================================
 * DOM Node Allocation, Teardown & File Table Management
 * ========================================================================= */

static smb_node *smb_alloc_node(smb_node_type type, size_t file_id, size_t line_no)
{
    smb_node *n;

    n = (smb_node *)dom_newnode(sizeof(smb_node));
    if (n == NULL) {
        return NULL;
    }
    memset(n, 0, sizeof(smb_node));
    n->type = type;
    n->file_id = file_id;
    n->line_no = line_no;
    return n;
}

void smb_freenode(void *ptr)
{
    smb_node *n = (smb_node *)ptr;

    if (n == NULL) {
        return;
    }
    if (n->name != NULL) {
        sbuf_kill(n->name);
        n->name = NULL;
    }
    if (n->value != NULL) {
        sbuf_kill(n->value);
        n->value = NULL;
    }
    dom_freenode(n);
}

void smb_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    smb_freenode(ptr);
}

static void smb_free_htab_key(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    g_dg_alloc.free_fn(ptr);
}

static smb_file *smb_register_file(smb_conf *conf, const char *path,
                                   size_t depth, smb_node *file_root)
{
    smb_file *f;
    smb_file **new_arr;
    size_t new_cap;

    if (conf->file_count == conf->file_cap) {
        new_cap = (conf->file_cap == 0) ? 8 : (conf->file_cap * 2);
        new_arr = (smb_file **)g_dg_alloc.realloc_fn(conf->files, new_cap * sizeof(smb_file *));
        if (new_arr == NULL) {
            return NULL;
        }
        conf->files = new_arr;
        conf->file_cap = new_cap;
    }

    f = (smb_file *)g_dg_alloc.calloc_fn(1, sizeof(smb_file));
    if (f == NULL) {
        return NULL;
    }
    f->file_id = conf->file_count;
    f->path = sbuf_from_cstr(path != NULL ? path : "<memory>");
    if (f->path == NULL) {
        g_dg_alloc.free_fn(f);
        return NULL;
    }
    f->include_depth = depth;
    f->dirty = 0;
    f->file_root = file_root;

    conf->files[conf->file_count] = f;
    conf->file_count++;
    return f;
}

static void smb_mark_dirty(smb_conf *conf, size_t file_id)
{
    if (conf != NULL && file_id < conf->file_count && conf->files[file_id] != NULL) {
        conf->files[file_id]->dirty = 1;
    }
}

static int smb_index_section(smb_conf *conf, smb_node *sec)
{
    char *lkey;
    int rc;

    if (conf == NULL || conf->sec_index == NULL || sec == NULL || sec->name == NULL) {
        return SMB_ERR_INVALID;
    }
    lkey = smb_strdup_lower_trim(sbuf_cstr(sec->name));
    if (lkey == NULL) {
        return SMB_ERR_NOMEM;
    }
    rc = htab_insert(conf->sec_index, lkey, sec, NULL);
    if (rc < 0) {
        g_dg_alloc.free_fn(lkey);
        return SMB_ERR_NOMEM;
    }
    if (rc == 1) {
        /* Existing key retained by htab; release duplicate key */
        g_dg_alloc.free_fn(lkey);
    }
    return SMB_OK;
}

smb_conf *smb_create(void)
{
    smb_conf *conf;
    smb_node *root;

    conf = (smb_conf *)g_dg_alloc.calloc_fn(1, sizeof(smb_conf));
    if (conf == NULL) {
        return NULL;
    }
    conf->tree = dom_init();
    if (conf->tree == NULL) {
        g_dg_alloc.free_fn(conf);
        return NULL;
    }
    conf->sec_index = htab_init(32, NULL, NULL);
    if (conf->sec_index == NULL) {
        dom_kill(conf->tree, smb_freenode_cb, NULL);
        g_dg_alloc.free_fn(conf);
        return NULL;
    }
    root = smb_alloc_node(SMB_ROOT, 0, 0);
    if (root == NULL) {
        htab_kill(conf->sec_index, smb_free_htab_key, NULL, NULL);
        dom_kill(conf->tree, smb_freenode_cb, NULL);
        g_dg_alloc.free_fn(conf);
        return NULL;
    }
    if (dom_set_root(conf->tree, root) == NULL) {
        smb_freenode(root);
        htab_kill(conf->sec_index, smb_free_htab_key, NULL, NULL);
        dom_kill(conf->tree, smb_freenode_cb, NULL);
        g_dg_alloc.free_fn(conf);
        return NULL;
    }
    if (smb_register_file(conf, "<memory>", 0, root) == NULL) {
        htab_kill(conf->sec_index, smb_free_htab_key, NULL, NULL);
        dom_kill(conf->tree, smb_freenode_cb, NULL);
        g_dg_alloc.free_fn(conf);
        return NULL;
    }
    return conf;
}

void smb_kill(smb_conf *conf)
{
    size_t i;

    if (conf == NULL) {
        return;
    }
    if (conf->sec_index != NULL) {
        htab_kill(conf->sec_index, smb_free_htab_key, NULL, NULL);
        conf->sec_index = NULL;
    }
    if (conf->tree != NULL) {
        dom_kill(conf->tree, smb_freenode_cb, NULL);
        conf->tree = NULL;
    }
    if (conf->files != NULL) {
        for (i = 0; i < conf->file_count; i++) {
            if (conf->files[i] != NULL) {
                sbuf_kill(conf->files[i]->path);
                g_dg_alloc.free_fn(conf->files[i]);
            }
        }
        g_dg_alloc.free_fn(conf->files);
        conf->files = NULL;
    }
    g_dg_alloc.free_fn(conf);
}

smb_node *smb_root(const smb_conf *conf)
{
    if (conf == NULL || conf->tree == NULL) {
        return NULL;
    }
    return (smb_node *)dom_root(conf->tree);
}

const smb_file *smb_node_file(const smb_conf *conf, const smb_node *node)
{
    if (conf == NULL || node == NULL || node->file_id >= conf->file_count) {
        return NULL;
    }
    return conf->files[node->file_id];
}

/* =========================================================================
 * Core Recursive SAX Parser Engine (also drives the DOM builder)
 * ========================================================================= */

typedef struct smb_sax_engine {
    const smb_sax_callbacks *cb;
    void *user_ctx;
    int options;
    smb_error *err;
    size_t next_file_id;
    sbuf *cur_section;
    const char *active_paths[SMB_MAX_INCLUDE_DEPTH];
    size_t active_depth;
} smb_sax_engine;

static int smb_raise_error(smb_sax_engine *eng, int code, const char *file,
                           size_t line, const char *msg)
{
    smb_error local_err;

    memset(&local_err, 0, sizeof(local_err));
    smb_set_error(&local_err, code, file, line, msg);
    if (eng->err != NULL) {
        *eng->err = local_err;
    }
    if (eng->cb != NULL && eng->cb->on_error != NULL) {
        eng->cb->on_error(eng->user_ctx, &local_err);
    }
    return code;
}

static int smb_is_active_include(const smb_sax_engine *eng, const char *path)
{
    size_t i;

    for (i = 0; i < eng->active_depth; i++) {
        if (eng->active_paths[i] != NULL && strcmp(eng->active_paths[i], path) == 0) {
            return 1;
        }
    }
    return 0;
}

/* Forward declaration for recursive include parsing */
static int smb_sax_parse_buf_rec(smb_sax_engine *eng,
                                 const char *src, size_t len,
                                 const char *file_label, const char *base_dir,
                                 size_t depth);

static int smb_sax_parse_buf_rec(smb_sax_engine *eng,
                                 const char *src, size_t len,
                                 const char *file_label, const char *base_dir,
                                 size_t depth)
{
    smb_file fmeta;
    sbuf *line_sb;
    sbuf *key_sb;
    sbuf *val_sb;
    size_t pos = 0;
    size_t cur_line = 1;
    int rc = SMB_OK;

    if (depth >= SMB_MAX_INCLUDE_DEPTH) {
        return smb_raise_error(eng, SMB_ERR_CIRCULAR_INCLUDE, file_label, 0,
                               "maximum Samba include nesting depth exceeded");
    }

    memset(&fmeta, 0, sizeof(fmeta));
    fmeta.file_id = eng->next_file_id++;
    fmeta.path = sbuf_from_cstr(file_label != NULL ? file_label : "<memory>");
    fmeta.include_depth = depth;
    if (fmeta.path == NULL) {
        return smb_raise_error(eng, SMB_ERR_NOMEM, file_label, 0, "out of memory");
    }

    line_sb = sbuf_init(256);
    key_sb  = sbuf_init(64);
    val_sb  = sbuf_init(128);
    if (line_sb == NULL || key_sb == NULL || val_sb == NULL) {
        sbuf_kill(line_sb);
        sbuf_kill(key_sb);
        sbuf_kill(val_sb);
        sbuf_kill(fmeta.path);
        return smb_raise_error(eng, SMB_ERR_NOMEM, file_label, 0, "out of memory");
    }

    if (file_label != NULL && strcmp(file_label, "<memory>") != 0) {
        eng->active_paths[eng->active_depth++] = file_label;
    }

    if (eng->cb != NULL && eng->cb->on_file_enter != NULL) {
        if (eng->cb->on_file_enter(eng->user_ctx, &fmeta) != 0) {
            rc = SMB_ERR_ABORTED;
            goto cleanup;
        }
    }

    /* Skip optional UTF-8 BOM */
    if (len >= 3 &&
        (unsigned char)src[0] == 0xEF &&
        (unsigned char)src[1] == 0xBB &&
        (unsigned char)src[2] == 0xBF) {
        pos = 3;
    }

    while (pos < len) {
        size_t start_line = cur_line;
        size_t line_start = pos;
        size_t line_end;
        const char *p;
        const char *end;
        const char *trimmed;

        /* Scan one physical line */
        while (pos < len && src[pos] != '\n' && src[pos] != '\r') {
            pos++;
        }
        line_end = pos;
        if (pos < len) {
            if (src[pos] == '\r' && (pos + 1) < len && src[pos + 1] == '\n') {
                pos += 2;
            } else {
                pos++;
            }
            cur_line++;
        }

        /* Inspect leading non-whitespace to classify blank / comment first */
        p = src + line_start;
        end = src + line_end;
        trimmed = p;
        while (trimmed < end && (*trimmed == ' ' || *trimmed == '\t')) {
            trimmed++;
        }

        /* 1. Blank line */
        if (trimmed == end) {
            if (eng->cb != NULL && eng->cb->on_blank != NULL) {
                if (eng->cb->on_blank(eng->user_ctx, &fmeta, start_line) != 0) {
                    rc = SMB_ERR_ABORTED;
                    goto cleanup;
                }
            }
            continue;
        }

        /* 2. Standalone '#' or ';' comment line (never line-continued) */
        if (*trimmed == '#' || *trimmed == ';') {
            char cchar = *trimmed;
            sbuf_clear(val_sb);
            if (sbuf_append_mem(val_sb, trimmed + 1, (size_t)(end - (trimmed + 1))) != 0) {
                rc = smb_raise_error(eng, SMB_ERR_NOMEM, file_label, start_line, "out of memory");
                goto cleanup;
            }
            if (eng->cb != NULL && eng->cb->on_comment != NULL) {
                if (eng->cb->on_comment(eng->user_ctx, &fmeta, start_line,
                                        sbuf_cstr(val_sb), cchar) != 0) {
                    rc = SMB_ERR_ABORTED;
                    goto cleanup;
                }
            }
            continue;
        }

        /* 3. Assemble logical line with Samba trailing-backslash continuations */
        sbuf_clear(line_sb);
        if (sbuf_append_mem(line_sb, trimmed, (size_t)(end - trimmed)) != 0) {
            rc = smb_raise_error(eng, SMB_ERR_NOMEM, file_label, start_line, "out of memory");
            goto cleanup;
        }
        while (sbuf_len(line_sb) > 0 && sbuf_cstr(line_sb)[sbuf_len(line_sb) - 1] == '\\') {
            size_t cont_start;
            size_t cont_end;

            sbuf_truncate(line_sb, sbuf_len(line_sb) - 1);
            if (pos >= len) {
                break;
            }
            cont_start = pos;
            while (pos < len && src[pos] != '\n' && src[pos] != '\r') {
                pos++;
            }
            cont_end = pos;
            if (pos < len) {
                if (src[pos] == '\r' && (pos + 1) < len && src[pos + 1] == '\n') {
                    pos += 2;
                } else {
                    pos++;
                }
                cur_line++;
            }
            if (cont_end > cont_start) {
                /* Skip leading indentation on continuation lines per Samba smb.conf */
                while (cont_start < cont_end &&
                       (src[cont_start] == ' ' || src[cont_start] == '\t')) {
                    cont_start++;
                }
                if (cont_end > cont_start) {
                    if (sbuf_append_mem(line_sb, src + cont_start, cont_end - cont_start) != 0) {
                        rc = smb_raise_error(eng, SMB_ERR_NOMEM, file_label, start_line, "out of memory");
                        goto cleanup;
                    }
                }
            }
        }

        sbuf_trim(line_sb);
        p = sbuf_cstr(line_sb);
        if (p[0] == '\0') {
            continue;
        }

        /* 4. Section header: [section name] */
        if (p[0] == '[') {
            const char *close = strchr(p + 1, ']');
            if (close == NULL) {
                rc = smb_raise_error(eng, SMB_ERR_SYNTAX, file_label, start_line,
                                     "unterminated '[' section header");
                goto cleanup;
            }
            sbuf_clear(key_sb);
            if (sbuf_append_mem(key_sb, p + 1, (size_t)(close - (p + 1))) != 0) {
                rc = smb_raise_error(eng, SMB_ERR_NOMEM, file_label, start_line, "out of memory");
                goto cleanup;
            }
            sbuf_trim(key_sb);
            if (sbuf_len(key_sb) == 0) {
                rc = smb_raise_error(eng, SMB_ERR_SYNTAX, file_label, start_line,
                                     "empty section header name");
                goto cleanup;
            }
            sbuf_clear(eng->cur_section);
            if (sbuf_append_mem(eng->cur_section, sbuf_cstr(key_sb), sbuf_len(key_sb)) != 0) {
                rc = smb_raise_error(eng, SMB_ERR_NOMEM, file_label, start_line, "out of memory");
                goto cleanup;
            }
            if (eng->cb != NULL && eng->cb->on_section != NULL) {
                if (eng->cb->on_section(eng->user_ctx, &fmeta, start_line,
                                        sbuf_cstr(key_sb)) != 0) {
                    rc = SMB_ERR_ABORTED;
                    goto cleanup;
                }
            }
            continue;
        }

        /* 5. Parameter assignment: key = value */
        {
            const char *eq = strchr(p, '=');
            if (eq == NULL) {
                rc = smb_raise_error(eng, SMB_ERR_SYNTAX, file_label, start_line,
                                     "expected '=' in Samba parameter assignment");
                goto cleanup;
            }
            sbuf_clear(key_sb);
            sbuf_clear(val_sb);
            if (sbuf_append_mem(key_sb, p, (size_t)(eq - p)) != 0 ||
                sbuf_append_cstr(val_sb, eq + 1) != 0) {
                rc = smb_raise_error(eng, SMB_ERR_NOMEM, file_label, start_line, "out of memory");
                goto cleanup;
            }
            sbuf_trim(key_sb);
            sbuf_trim(val_sb);
            if (sbuf_len(key_sb) == 0) {
                rc = smb_raise_error(eng, SMB_ERR_SYNTAX, file_label, start_line,
                                     "empty parameter name before '='");
                goto cleanup;
            }

            /* Special Samba include = path handling */
            if (smb_canon_key_eq(sbuf_cstr(key_sb), "include")) {
                const char *inc_raw = sbuf_cstr(val_sb);
                int has_macro = (strchr(inc_raw, '%') != NULL) ? 1 : 0;

                if (eng->cb != NULL && eng->cb->on_include != NULL) {
                    if (eng->cb->on_include(eng->user_ctx, &fmeta, start_line,
                                            sbuf_cstr(eng->cur_section),
                                            inc_raw, has_macro) != 0) {
                        rc = SMB_ERR_ABORTED;
                        goto cleanup;
                    }
                }

                if (!(eng->options & SMB_OPT_NO_INCLUDES) && !has_macro && inc_raw[0] != '\0') {
                    sbuf *inc_path = sbuf_init(256);
                    sbuf *inc_dir  = sbuf_init(256);
                    sbuf *inc_data = sbuf_init(1024);
                    FILE *ifp;

                    if (inc_path == NULL || inc_dir == NULL || inc_data == NULL) {
                        sbuf_kill(inc_path);
                        sbuf_kill(inc_dir);
                        sbuf_kill(inc_data);
                        rc = smb_raise_error(eng, SMB_ERR_NOMEM, file_label, start_line, "out of memory");
                        goto cleanup;
                    }
                    if (smb_join_path(base_dir, inc_raw, inc_path) != 0 ||
                        smb_dirname(sbuf_cstr(inc_path), inc_dir) != 0) {
                        sbuf_kill(inc_path);
                        sbuf_kill(inc_dir);
                        sbuf_kill(inc_data);
                        rc = smb_raise_error(eng, SMB_ERR_NOMEM, file_label, start_line, "out of memory");
                        goto cleanup;
                    }
                    if (smb_is_active_include(eng, sbuf_cstr(inc_path))) {
                        sbuf_kill(inc_path);
                        sbuf_kill(inc_dir);
                        sbuf_kill(inc_data);
                        rc = smb_raise_error(eng, SMB_ERR_CIRCULAR_INCLUDE, file_label, start_line,
                                             "circular Samba include detected");
                        goto cleanup;
                    }

                    ifp = fopen(sbuf_cstr(inc_path), "rb");
                    if (ifp == NULL) {
                        sbuf_kill(inc_path);
                        sbuf_kill(inc_dir);
                        sbuf_kill(inc_data);
                        if (eng->options & SMB_OPT_STRICT_INCLUDES) {
                            rc = smb_raise_error(eng, SMB_ERR_INCLUDE_MISSING, file_label, start_line,
                                                 "included Samba config file not found");
                            goto cleanup;
                        }
                    } else {
                        int rrc = smb_read_stream_all(ifp, inc_data);
                        fclose(ifp);
                        if (rrc != SMB_OK) {
                            sbuf_kill(inc_path);
                            sbuf_kill(inc_dir);
                            sbuf_kill(inc_data);
                            rc = smb_raise_error(eng, rrc, file_label, start_line,
                                                 "failed reading included Samba file");
                            goto cleanup;
                        }
                        rc = smb_sax_parse_buf_rec(eng, sbuf_cstr(inc_data), sbuf_len(inc_data),
                                                   sbuf_cstr(inc_path), sbuf_cstr(inc_dir),
                                                   depth + 1);
                        sbuf_kill(inc_path);
                        sbuf_kill(inc_dir);
                        sbuf_kill(inc_data);
                        if (rc != SMB_OK) {
                            goto cleanup;
                        }
                    }
                }
            } else {
                if (eng->cb != NULL && eng->cb->on_param != NULL) {
                    if (eng->cb->on_param(eng->user_ctx, &fmeta, start_line,
                                          sbuf_cstr(eng->cur_section),
                                          sbuf_cstr(key_sb), sbuf_cstr(val_sb)) != 0) {
                        rc = SMB_ERR_ABORTED;
                        goto cleanup;
                    }
                }
            }
        }
    }

    if (eng->cb != NULL && eng->cb->on_file_exit != NULL) {
        if (eng->cb->on_file_exit(eng->user_ctx, &fmeta) != 0) {
            rc = SMB_ERR_ABORTED;
            goto cleanup;
        }
    }

cleanup:
    if (file_label != NULL && strcmp(file_label, "<memory>") != 0 && eng->active_depth > 0) {
        eng->active_depth--;
    }
    sbuf_kill(line_sb);
    sbuf_kill(key_sb);
    sbuf_kill(val_sb);
    sbuf_kill(fmeta.path);
    return rc;
}

int smb_sax_parse_str(const char *src, size_t len, const char *base_dir,
                      const smb_sax_callbacks *cb, void *user_ctx,
                      int options, smb_error *err)
{
    smb_sax_engine eng;
    int rc;

    if (src == NULL) {
        smb_set_error(err, SMB_ERR_INVALID, "<memory>", 0, "NULL source buffer");
        return SMB_ERR_INVALID;
    }

    memset(&eng, 0, sizeof(eng));
    eng.cb = cb;
    eng.user_ctx = user_ctx;
    eng.options = options;
    eng.err = err;
    eng.cur_section = sbuf_init(64);
    if (eng.cur_section == NULL) {
        smb_set_error(err, SMB_ERR_NOMEM, "<memory>", 0, "out of memory");
        return SMB_ERR_NOMEM;
    }

    rc = smb_sax_parse_buf_rec(&eng, src, len, "<memory>",
                               base_dir != NULL ? base_dir : ".", 0);
    sbuf_kill(eng.cur_section);
    return rc;
}

int smb_sax_parse_file(const char *filename, const wchar_t *wfilename,
                       const smb_sax_callbacks *cb, void *user_ctx,
                       int options, smb_error *err)
{
    FILE *fp;
    sbuf *data;
    sbuf *bdir;
    smb_sax_engine eng;
    const char *label = (filename != NULL) ? filename : "<wide-file>";
    int rc;

    if (filename == NULL && wfilename == NULL) {
        smb_set_error(err, SMB_ERR_INVALID, "", 0, "NULL file path");
        return SMB_ERR_INVALID;
    }

    fp = smb_fopen_path(filename, wfilename, "rb", L"rb");
    if (fp == NULL) {
        smb_set_error(err, SMB_ERR_IO, label, 0, "cannot open Samba configuration file");
        return SMB_ERR_IO;
    }

    data = sbuf_init(1024);
    bdir = sbuf_init(256);
    if (data == NULL || bdir == NULL) {
        fclose(fp);
        sbuf_kill(data);
        sbuf_kill(bdir);
        smb_set_error(err, SMB_ERR_NOMEM, label, 0, "out of memory");
        return SMB_ERR_NOMEM;
    }

    rc = smb_read_stream_all(fp, data);
    fclose(fp);
    if (rc != SMB_OK) {
        sbuf_kill(data);
        sbuf_kill(bdir);
        smb_set_error(err, rc, label, 0, "I/O error reading Samba configuration file");
        return rc;
    }

    (void)smb_dirname(filename, bdir);

    memset(&eng, 0, sizeof(eng));
    eng.cb = cb;
    eng.user_ctx = user_ctx;
    eng.options = options;
    eng.err = err;
    eng.cur_section = sbuf_init(64);
    if (eng.cur_section == NULL) {
        sbuf_kill(data);
        sbuf_kill(bdir);
        smb_set_error(err, SMB_ERR_NOMEM, label, 0, "out of memory");
        return SMB_ERR_NOMEM;
    }

    rc = smb_sax_parse_buf_rec(&eng, sbuf_cstr(data), sbuf_len(data),
                               label, sbuf_cstr(bdir), 0);
    sbuf_kill(eng.cur_section);
    sbuf_kill(data);
    sbuf_kill(bdir);
    return rc;
}

/* =========================================================================
 * DOM Builder (Driven Directly by the Streaming SAX Engine!)
 * ========================================================================= */

typedef struct smb_dom_builder {
    smb_conf *conf;
    smb_node *file_root_stack[SMB_MAX_INCLUDE_DEPTH];
    smb_node *sec_stack[SMB_MAX_INCLUDE_DEPTH];
    size_t file_id_stack[SMB_MAX_INCLUDE_DEPTH];
    size_t depth;
    smb_node *last_include;
    int oom;
} smb_dom_builder;

static smb_node *smb_dom_active_parent(const smb_dom_builder *b)
{
    if (b->depth == 0) {
        return smb_root(b->conf);
    }
    if (b->sec_stack[b->depth - 1] != NULL) {
        return b->sec_stack[b->depth - 1];
    }
    return b->file_root_stack[b->depth - 1];
}

static size_t smb_dom_active_file_id(const smb_dom_builder *b)
{
    return (b->depth > 0) ? b->file_id_stack[b->depth - 1] : 0;
}

static int dom_cb_file_enter(void *ctx, const smb_file *file)
{
    smb_dom_builder *b = (smb_dom_builder *)ctx;
    smb_node *froot;
    smb_file *reg;

    if (b->depth == 0) {
        /* Root file #0 already registered in smb_create(); update path */
        froot = smb_root(b->conf);
        if (b->conf->file_count > 0 && b->conf->files[0] != NULL && file->path != NULL) {
            sbuf_clear(b->conf->files[0]->path);
            if (sbuf_append_mem(b->conf->files[0]->path,
                                sbuf_cstr(file->path), sbuf_len(file->path)) != 0) {
                b->oom = 1;
                return 1;
            }
        }
        b->file_root_stack[0] = froot;
        b->sec_stack[0] = NULL;
        b->file_id_stack[0] = 0;
        b->depth = 1;
        return 0;
    }

    /* Nested included file */
    if (b->conf->options & SMB_OPT_INCLUDE_FLATTEN) {
        froot = b->file_root_stack[b->depth - 1];
        reg = smb_register_file(b->conf, sbuf_cstr(file->path), file->include_depth, froot);
        if (reg == NULL) {
            b->oom = 1;
            return 1;
        }
        b->file_root_stack[b->depth] = froot;
        b->sec_stack[b->depth] = b->sec_stack[b->depth - 1];
        b->file_id_stack[b->depth] = reg->file_id;
        b->depth++;
        return 0;
    }

    /* Subtree mode: attach SMB_INCLUDED_FILE under the SMB_INCLUDE node */
    froot = smb_alloc_node(SMB_INCLUDED_FILE, b->conf->file_count, 0);
    if (froot == NULL) {
        b->oom = 1;
        return 1;
    }
    froot->value = sbuf_from_cstr(sbuf_cstr(file->path));
    if (froot->value == NULL) {
        smb_freenode(froot);
        b->oom = 1;
        return 1;
    }
    reg = smb_register_file(b->conf, sbuf_cstr(file->path), file->include_depth, froot);
    if (reg == NULL) {
        smb_freenode(froot);
        b->oom = 1;
        return 1;
    }
    froot->file_id = reg->file_id;
    if (dom_append_child(b->conf->tree,
                         b->last_include != NULL ? b->last_include : smb_dom_active_parent(b),
                         froot) == NULL) {
        smb_freenode(froot);
        b->oom = 1;
        return 1;
    }

    b->file_root_stack[b->depth] = froot;
    b->sec_stack[b->depth] = NULL;
    b->file_id_stack[b->depth] = reg->file_id;
    b->depth++;
    return 0;
}

static int dom_cb_file_exit(void *ctx, const smb_file *file)
{
    smb_dom_builder *b = (smb_dom_builder *)ctx;

    (void)file;
    if (b->depth > 0) {
        if ((b->conf->options & SMB_OPT_INCLUDE_FLATTEN) && b->depth >= 2) {
            b->sec_stack[b->depth - 2] = b->sec_stack[b->depth - 1];
        }
        b->depth--;
    }
    return 0;
}

static int dom_cb_section(void *ctx, const smb_file *file, size_t line_no,
                          const char *name)
{
    smb_dom_builder *b = (smb_dom_builder *)ctx;
    smb_node *sec;
    smb_node *parent;

    (void)file;
    sec = smb_alloc_node(SMB_SECTION, smb_dom_active_file_id(b), line_no);
    if (sec == NULL) {
        b->oom = 1;
        return 1;
    }
    sec->name = sbuf_from_cstr(name);
    if (sec->name == NULL) {
        smb_freenode(sec);
        b->oom = 1;
        return 1;
    }

    parent = (b->depth > 0) ? b->file_root_stack[b->depth - 1] : smb_root(b->conf);
    if (dom_append_child(b->conf->tree, parent, sec) == NULL) {
        smb_freenode(sec);
        b->oom = 1;
        return 1;
    }
    if (smb_index_section(b->conf, sec) != SMB_OK) {
        b->oom = 1;
        return 1;
    }
    if (b->depth > 0) {
        b->sec_stack[b->depth - 1] = sec;
    }
    return 0;
}

static int dom_cb_param(void *ctx, const smb_file *file, size_t line_no,
                        const char *section, const char *key, const char *value)
{
    smb_dom_builder *b = (smb_dom_builder *)ctx;
    smb_node *n;

    (void)file;
    (void)section;
    n = smb_alloc_node(SMB_PARAM, smb_dom_active_file_id(b), line_no);
    if (n == NULL) {
        b->oom = 1;
        return 1;
    }
    n->name  = sbuf_from_cstr(key);
    n->value = sbuf_from_cstr(value);
    if (n->name == NULL || n->value == NULL) {
        smb_freenode(n);
        b->oom = 1;
        return 1;
    }
    if (dom_append_child(b->conf->tree, smb_dom_active_parent(b), n) == NULL) {
        smb_freenode(n);
        b->oom = 1;
        return 1;
    }
    return 0;
}

static int dom_cb_include(void *ctx, const smb_file *file, size_t line_no,
                          const char *section, const char *path, int has_macro)
{
    smb_dom_builder *b = (smb_dom_builder *)ctx;
    smb_node *n;

    (void)file;
    (void)section;
    n = smb_alloc_node(SMB_INCLUDE, smb_dom_active_file_id(b), line_no);
    if (n == NULL) {
        b->oom = 1;
        return 1;
    }
    n->name  = sbuf_from_cstr("include");
    n->value = sbuf_from_cstr(path);
    n->has_macro = has_macro ? 1 : 0;
    if (n->name == NULL || n->value == NULL) {
        smb_freenode(n);
        b->oom = 1;
        return 1;
    }
    if (dom_append_child(b->conf->tree, smb_dom_active_parent(b), n) == NULL) {
        smb_freenode(n);
        b->oom = 1;
        return 1;
    }
    b->last_include = n;
    return 0;
}

static int dom_cb_comment(void *ctx, const smb_file *file, size_t line_no,
                          const char *text, char comment_char)
{
    smb_dom_builder *b = (smb_dom_builder *)ctx;
    smb_node *n;

    (void)file;
    if (b->conf->options & SMB_OPT_STRIP_COMMENTS) {
        return 0;
    }
    n = smb_alloc_node(SMB_COMMENT, smb_dom_active_file_id(b), line_no);
    if (n == NULL) {
        b->oom = 1;
        return 1;
    }
    n->value = sbuf_from_cstr(text);
    n->comment_char = (comment_char == ';') ? ';' : '#';
    if (n->value == NULL) {
        smb_freenode(n);
        b->oom = 1;
        return 1;
    }
    if (dom_append_child(b->conf->tree, smb_dom_active_parent(b), n) == NULL) {
        smb_freenode(n);
        b->oom = 1;
        return 1;
    }
    return 0;
}

static int dom_cb_blank(void *ctx, const smb_file *file, size_t line_no)
{
    smb_dom_builder *b = (smb_dom_builder *)ctx;
    smb_node *n;

    (void)file;
    if (b->conf->options & SMB_OPT_STRIP_COMMENTS) {
        return 0;
    }
    n = smb_alloc_node(SMB_BLANK, smb_dom_active_file_id(b), line_no);
    if (n == NULL) {
        b->oom = 1;
        return 1;
    }
    if (dom_append_child(b->conf->tree, smb_dom_active_parent(b), n) == NULL) {
        smb_freenode(n);
        b->oom = 1;
        return 1;
    }
    return 0;
}

static void smb_init_dom_callbacks(smb_sax_callbacks *cb)
{
    memset(cb, 0, sizeof(*cb));
    cb->on_file_enter = dom_cb_file_enter;
    cb->on_file_exit  = dom_cb_file_exit;
    cb->on_section    = dom_cb_section;
    cb->on_param      = dom_cb_param;
    cb->on_include    = dom_cb_include;
    cb->on_comment    = dom_cb_comment;
    cb->on_blank      = dom_cb_blank;
}

smb_conf *smb_parse_str(const char *src, size_t len, const char *base_dir,
                        int options, smb_error *err)
{
    smb_conf *conf;
    smb_dom_builder b;
    smb_sax_callbacks cb;
    int rc;

    if (src == NULL) {
        smb_set_error(err, SMB_ERR_INVALID, "<memory>", 0, "NULL source buffer");
        return NULL;
    }

    conf = smb_create();
    if (conf == NULL) {
        smb_set_error(err, SMB_ERR_NOMEM, "<memory>", 0, "out of memory");
        return NULL;
    }
    conf->options = options;

    memset(&b, 0, sizeof(b));
    b.conf = conf;
    smb_init_dom_callbacks(&cb);

    rc = smb_sax_parse_str(src, len, base_dir, &cb, &b, options, err);
    if (rc != SMB_OK || b.oom) {
        if (b.oom && err != NULL && err->code == 0) {
            smb_set_error(err, SMB_ERR_NOMEM, "<memory>", 0, "out of memory building DOM");
        }
        smb_kill(conf);
        return NULL;
    }
    return conf;
}

smb_conf *smb_parse_file(const char *filename, const wchar_t *wfilename,
                         int options, smb_error *err)
{
    smb_conf *conf;
    smb_dom_builder b;
    smb_sax_callbacks cb;
    int rc;

    if (filename == NULL && wfilename == NULL) {
        smb_set_error(err, SMB_ERR_INVALID, "", 0, "NULL file path");
        return NULL;
    }

    conf = smb_create();
    if (conf == NULL) {
        smb_set_error(err, SMB_ERR_NOMEM, filename != NULL ? filename : "", 0, "out of memory");
        return NULL;
    }
    conf->options = options;

    memset(&b, 0, sizeof(b));
    b.conf = conf;
    smb_init_dom_callbacks(&cb);

    rc = smb_sax_parse_file(filename, wfilename, &cb, &b, options, err);
    if (rc != SMB_OK || b.oom) {
        if (b.oom && err != NULL && err->code == 0) {
            smb_set_error(err, SMB_ERR_NOMEM, filename != NULL ? filename : "", 0,
                          "out of memory building DOM");
        }
        smb_kill(conf);
        return NULL;
    }
    return conf;
}

/* =========================================================================
 * Indexed Lookups, Samba copy/global Inheritance & Typed Getters
 * ========================================================================= */

smb_node *smb_find_section(const smb_conf *conf, const char *section)
{
    char *lkey;
    smb_node *found;

    if (conf == NULL) {
        return NULL;
    }
    if (section == NULL || section[0] == '\0') {
        return smb_root(conf);
    }
    lkey = smb_strdup_lower_trim(section);
    if (lkey == NULL) {
        return NULL;
    }
    found = (smb_node *)htab_search(conf->sec_index, lkey);
    g_dg_alloc.free_fn(lkey);
    return found;
}

static smb_node *smb_find_param_in_node(const smb_node *container, const char *key)
{
    dom_iter it;
    smb_node *child;
    smb_node *last_match = NULL;

    if (container == NULL || key == NULL || key[0] == '\0') {
        return NULL;
    }
    dom_iter_children(&it, container);
    while ((child = (smb_node *)dom_iter_next(&it)) != NULL) {
        if (child->type == SMB_PARAM && child->name != NULL &&
            smb_canon_key_eq(sbuf_cstr(child->name), key)) {
            last_match = child;
        } else if (child->type == SMB_INCLUDE) {
            /* Also search inside subtree-included files attached directly here */
            dom_iter iit;
            smb_node *inc_f;
            dom_iter_children(&iit, child);
            while ((inc_f = (smb_node *)dom_iter_next(&iit)) != NULL) {
                if (inc_f->type == SMB_INCLUDED_FILE) {
                    smb_node *sub = smb_find_param_in_node(inc_f, key);
                    if (sub != NULL) {
                        last_match = sub;
                    }
                }
            }
        }
    }
    return last_match;
}

smb_node *smb_find_param(const smb_conf *conf, const char *section, const char *key)
{
    smb_node *sec;

    if (conf == NULL || key == NULL || key[0] == '\0') {
        return NULL;
    }
    sec = smb_find_section(conf, section);
    if (sec == NULL) {
        return NULL;
    }
    return smb_find_param_in_node(sec, key);
}

const char *smb_get_str(const smb_conf *conf, const char *section,
                        const char *key, const char *fallback)
{
    smb_node *p = smb_find_param(conf, section, key);

    if (p == NULL || p->value == NULL) {
        return fallback;
    }
    return sbuf_cstr(p->value);
}

const char *smb_get_str_effective(const smb_conf *conf, const char *section,
                                  const char *key, const char *fallback)
{
    const char *cur_sec = section;
    size_t hops = 0;

    if (conf == NULL || key == NULL || key[0] == '\0') {
        return fallback;
    }

    /* Follow Samba 'copy = <parent_section>' inheritance chain with cycle guard */
    while (cur_sec != NULL && cur_sec[0] != '\0' && hops < SMB_MAX_COPY_DEPTH) {
        smb_node *p = smb_find_param(conf, cur_sec, key);
        smb_node *cp;

        if (p != NULL && p->value != NULL) {
            return sbuf_cstr(p->value);
        }
        cp = smb_find_param(conf, cur_sec, "copy");
        if (cp == NULL || cp->value == NULL || sbuf_len(cp->value) == 0) {
            break;
        }
        if (smb_stricmp(cur_sec, sbuf_cstr(cp->value)) == 0) {
            break;
        }
        cur_sec = sbuf_cstr(cp->value);
        hops++;
    }

    /* Fallback to [global] if target wasn't already [global] */
    if (section == NULL || smb_stricmp(section, "global") != 0) {
        smb_node *gp = smb_find_param(conf, "global", key);
        if (gp != NULL && gp->value != NULL) {
            return sbuf_cstr(gp->value);
        }
    }

    return fallback;
}

long smb_get_int(const smb_conf *conf, const char *section,
                 const char *key, long fallback)
{
    const char *s = smb_get_str(conf, section, key, NULL);
    char *endp = NULL;
    long val;

    if (s == NULL || s[0] == '\0') {
        return fallback;
    }
    errno = 0;
    val = strtol(s, &endp, 0);
    if (endp == s || errno == ERANGE) {
        return fallback;
    }
    while (*endp != '\0' && isspace((unsigned char)*endp)) {
        endp++;
    }
    if (*endp != '\0') {
        return fallback;
    }
    return val;
}

int smb_get_bool(const smb_conf *conf, const char *section,
                 const char *key, int fallback)
{
    const char *s = smb_get_str(conf, section, key, NULL);

    if (s == NULL || s[0] == '\0') {
        return fallback;
    }
    if (smb_stricmp(s, "yes") == 0 || smb_stricmp(s, "true") == 0 ||
        smb_stricmp(s, "1") == 0   || smb_stricmp(s, "on") == 0) {
        return 1;
    }
    if (smb_stricmp(s, "no") == 0  || smb_stricmp(s, "false") == 0 ||
        smb_stricmp(s, "0") == 0   || smb_stricmp(s, "off") == 0) {
        return 0;
    }
    return fallback;
}

/* =========================================================================
 * Comment-Preserving DOM Mutation
 * ========================================================================= */

smb_node *smb_ensure_section(smb_conf *conf, const char *section)
{
    smb_node *sec;

    if (conf == NULL) {
        return NULL;
    }
    if (section == NULL || section[0] == '\0') {
        return smb_root(conf);
    }
    sec = smb_find_section(conf, section);
    if (sec != NULL) {
        return sec;
    }

    sec = smb_alloc_node(SMB_SECTION, 0, 0);
    if (sec == NULL) {
        return NULL;
    }
    sec->name = sbuf_from_cstr(section);
    if (sec->name == NULL) {
        smb_freenode(sec);
        return NULL;
    }
    sbuf_trim(sec->name);
    if (sbuf_len(sec->name) == 0) {
        smb_freenode(sec);
        return NULL;
    }
    if (dom_append_child(conf->tree, smb_root(conf), sec) == NULL) {
        smb_freenode(sec);
        return NULL;
    }
    if (smb_index_section(conf, sec) != SMB_OK) {
        (void)dom_delete(conf->tree, sec, smb_freenode_cb, NULL);
        return NULL;
    }
    smb_mark_dirty(conf, 0);
    return sec;
}

smb_node *smb_set_str(smb_conf *conf, const char *section,
                      const char *key, const char *value)
{
    smb_node *sec;
    smb_node *p;

    if (conf == NULL || key == NULL || key[0] == '\0') {
        return NULL;
    }
    sec = smb_ensure_section(conf, section);
    if (sec == NULL) {
        return NULL;
    }

    p = smb_find_param_in_node(sec, key);
    if (p != NULL) {
        sbuf_clear(p->value);
        if (value != NULL && sbuf_append_cstr(p->value, value) != 0) {
            return NULL;
        }
        smb_mark_dirty(conf, p->file_id);
        return p;
    }

    p = smb_alloc_node(SMB_PARAM, sec->file_id, 0);
    if (p == NULL) {
        return NULL;
    }
    p->name  = sbuf_from_cstr(key);
    p->value = sbuf_from_cstr(value != NULL ? value : "");
    if (p->name == NULL || p->value == NULL) {
        smb_freenode(p);
        return NULL;
    }
    sbuf_trim(p->name);
    if (dom_append_child(conf->tree, sec, p) == NULL) {
        smb_freenode(p);
        return NULL;
    }
    smb_mark_dirty(conf, sec->file_id);
    return p;
}

smb_node *smb_set_int(smb_conf *conf, const char *section,
                      const char *key, long value)
{
    char buf[32];

    sprintf(buf, "%ld", value);
    return smb_set_str(conf, section, key, buf);
}

smb_node *smb_set_octal(smb_conf *conf, const char *section,
                        const char *key, unsigned long value)
{
    char buf[32];

    sprintf(buf, "%04lo", value);
    return smb_set_str(conf, section, key, buf);
}

smb_node *smb_set_bool(smb_conf *conf, const char *section,
                       const char *key, int value)
{
    return smb_set_str(conf, section, key, value ? "yes" : "no");
}

static smb_node *smb_make_comment_node(size_t file_id, const char *text,
                                       char comment_char)
{
    smb_node *c;

    c = smb_alloc_node(SMB_COMMENT, file_id, 0);
    if (c == NULL) {
        return NULL;
    }
    c->comment_char = (comment_char == ';') ? ';' : '#';
    c->value = sbuf_init(text != NULL ? strlen(text) + 2 : 16);
    if (c->value == NULL) {
        smb_freenode(c);
        return NULL;
    }
    if (text != NULL && text[0] != '\0') {
        if (text[0] != ' ' && text[0] != '\t') {
            if (sbuf_append_char(c->value, ' ') != 0) {
                smb_freenode(c);
                return NULL;
            }
        }
        if (sbuf_append_cstr(c->value, text) != 0) {
            smb_freenode(c);
            return NULL;
        }
    }
    return c;
}

smb_node *smb_add_comment(smb_conf *conf, const char *section,
                          const char *text, char comment_char)
{
    smb_node *sec;
    smb_node *c;

    if (conf == NULL) {
        return NULL;
    }
    sec = smb_ensure_section(conf, section);
    if (sec == NULL) {
        return NULL;
    }
    c = smb_make_comment_node(sec->file_id, text, comment_char);
    if (c == NULL) {
        return NULL;
    }
    if (dom_append_child(conf->tree, sec, c) == NULL) {
        smb_freenode(c);
        return NULL;
    }
    smb_mark_dirty(conf, sec->file_id);
    return c;
}

smb_node *smb_insert_comment_before(smb_conf *conf, smb_node *target,
                                    const char *text, char comment_char)
{
    smb_node *c;

    if (conf == NULL || target == NULL || target->type == SMB_ROOT) {
        return NULL;
    }
    c = smb_make_comment_node(target->file_id, text, comment_char);
    if (c == NULL) {
        return NULL;
    }
    if (dom_insert_before(conf->tree, target, c) == NULL) {
        smb_freenode(c);
        return NULL;
    }
    smb_mark_dirty(conf, target->file_id);
    return c;
}

int smb_delete_param(smb_conf *conf, const char *section, const char *key)
{
    smb_node *sec;
    dom_iter it;
    smb_node *child;
    int removed = 0;

    if (conf == NULL || key == NULL || key[0] == '\0') {
        return SMB_ERR_INVALID;
    }
    sec = smb_find_section(conf, section);
    if (sec == NULL) {
        return SMB_ERR_NOTFOUND;
    }

    dom_iter_children(&it, sec);
    while ((child = (smb_node *)dom_iter_next(&it)) != NULL) {
        if (child->type == SMB_PARAM && child->name != NULL &&
            smb_canon_key_eq(sbuf_cstr(child->name), key)) {
            size_t fid = child->file_id;
            if (dom_delete(conf->tree, child, smb_freenode_cb, NULL) == 0) {
                smb_mark_dirty(conf, fid);
                removed = 1;
            }
        }
    }
    return removed ? SMB_OK : SMB_ERR_NOTFOUND;
}

int smb_delete_section(smb_conf *conf, const char *section)
{
    char *lkey;
    void *stored_key = NULL;
    smb_node *sec;
    size_t fid;

    if (conf == NULL || section == NULL || section[0] == '\0') {
        return SMB_ERR_INVALID;
    }
    lkey = smb_strdup_lower_trim(section);
    if (lkey == NULL) {
        return SMB_ERR_NOMEM;
    }
    sec = (smb_node *)htab_delete(conf->sec_index, lkey, &stored_key);
    g_dg_alloc.free_fn(lkey);
    if (stored_key != NULL) {
        g_dg_alloc.free_fn(stored_key);
    }
    if (sec == NULL) {
        return SMB_ERR_NOTFOUND;
    }

    fid = sec->file_id;
    (void)dom_delete(conf->tree, sec, smb_freenode_cb, NULL);
    smb_mark_dirty(conf, fid);
    return SMB_OK;
}

/* =========================================================================
 * Comment-Preserving Serialization & ASCII Tree Dump
 * ========================================================================= */

static int smb_serialize_children(const smb_node *parent, sbuf *out,
                                  int in_section, int expand_includes)
{
    dom_iter it;
    smb_node *child;

    dom_iter_children(&it, parent);
    while ((child = (smb_node *)dom_iter_next(&it)) != NULL) {
        switch (child->type) {
            case SMB_ROOT:
            case SMB_INCLUDED_FILE:
                if (smb_serialize_children(child, out, in_section, expand_includes) != SMB_OK) {
                    return SMB_ERR_NOMEM;
                }
                break;

            case SMB_SECTION:
                if (sbuf_append_char(out, '[') != 0 ||
                    sbuf_append_cstr(out, child->name != NULL ? sbuf_cstr(child->name) : "") != 0 ||
                    sbuf_append_cstr(out, "]\n") != 0) {
                    return SMB_ERR_NOMEM;
                }
                if (smb_serialize_children(child, out, 1, expand_includes) != SMB_OK) {
                    return SMB_ERR_NOMEM;
                }
                break;

            case SMB_PARAM:
                if (in_section && sbuf_append_char(out, '\t') != 0) {
                    return SMB_ERR_NOMEM;
                }
                if (sbuf_append_cstr(out, child->name != NULL ? sbuf_cstr(child->name) : "") != 0 ||
                    sbuf_append_cstr(out, " = ") != 0 ||
                    sbuf_append_cstr(out, child->value != NULL ? sbuf_cstr(child->value) : "") != 0 ||
                    sbuf_append_char(out, '\n') != 0) {
                    return SMB_ERR_NOMEM;
                }
                break;

            case SMB_INCLUDE:
                if (expand_includes && dom_first_child(child) != NULL) {
                    if (smb_serialize_children(child, out, in_section, expand_includes) != SMB_OK) {
                        return SMB_ERR_NOMEM;
                    }
                } else {
                    if (in_section && sbuf_append_char(out, '\t') != 0) {
                        return SMB_ERR_NOMEM;
                    }
                    if (sbuf_append_cstr(out, child->name != NULL ? sbuf_cstr(child->name) : "include") != 0 ||
                        sbuf_append_cstr(out, " = ") != 0 ||
                        sbuf_append_cstr(out, child->value != NULL ? sbuf_cstr(child->value) : "") != 0 ||
                        sbuf_append_char(out, '\n') != 0) {
                        return SMB_ERR_NOMEM;
                    }
                }
                break;

            case SMB_COMMENT:
                if (sbuf_append_char(out, child->comment_char ? child->comment_char : '#') != 0 ||
                    sbuf_append_cstr(out, child->value != NULL ? sbuf_cstr(child->value) : "") != 0 ||
                    sbuf_append_char(out, '\n') != 0) {
                    return SMB_ERR_NOMEM;
                }
                break;

            case SMB_BLANK:
                if (sbuf_append_char(out, '\n') != 0) {
                    return SMB_ERR_NOMEM;
                }
                break;
        }
    }
    return SMB_OK;
}

int smb_to_sbuf(const smb_conf *conf, const smb_node *subtree,
                sbuf *out, int expand_includes)
{
    const smb_node *root;
    int in_sec;

    if (conf == NULL || out == NULL) {
        return SMB_ERR_INVALID;
    }
    root = (subtree != NULL) ? subtree : smb_root(conf);
    if (root == NULL) {
        return SMB_ERR_INVALID;
    }
    in_sec = (root->type == SMB_SECTION) ? 1 : 0;
    return smb_serialize_children(root, out, in_sec, expand_includes);
}

int smb_save_file(const smb_conf *conf, const char *filename,
                  const wchar_t *wfilename, int expand_includes)
{
    sbuf *buf;
    FILE *fp;
    size_t len;
    size_t written;
    int rc;

    if (conf == NULL || (filename == NULL && wfilename == NULL)) {
        return SMB_ERR_INVALID;
    }
    buf = sbuf_init(1024);
    if (buf == NULL) {
        return SMB_ERR_NOMEM;
    }
    rc = smb_to_sbuf(conf, NULL, buf, expand_includes);
    if (rc != SMB_OK) {
        sbuf_kill(buf);
        return rc;
    }

    fp = smb_fopen_path(filename, wfilename, "wb", L"wb");
    if (fp == NULL) {
        sbuf_kill(buf);
        return SMB_ERR_IO;
    }
    len = sbuf_len(buf);
    written = (len > 0) ? fwrite(sbuf_cstr(buf), 1, len, fp) : 0;
    sbuf_kill(buf);
    if (fclose(fp) != 0 || written != len) {
        return SMB_ERR_IO;
    }
    return SMB_OK;
}

int smb_save_dirty(smb_conf *conf)
{
    size_t i;

    if (conf == NULL) {
        return SMB_ERR_INVALID;
    }
    if (conf->options & SMB_OPT_INCLUDE_FLATTEN) {
        return SMB_ERR_INVALID;
    }

    for (i = 0; i < conf->file_count; i++) {
        smb_file *f = conf->files[i];
        sbuf *buf;
        FILE *fp;
        size_t len;
        size_t written;
        int rc;

        if (f == NULL || !f->dirty || f->file_root == NULL || f->path == NULL) {
            continue;
        }
        if (strcmp(sbuf_cstr(f->path), "<memory>") == 0) {
            continue;
        }

        buf = sbuf_init(1024);
        if (buf == NULL) {
            return SMB_ERR_NOMEM;
        }
        rc = smb_to_sbuf(conf, f->file_root, buf, 0);
        if (rc != SMB_OK) {
            sbuf_kill(buf);
            return rc;
        }
        fp = fopen(sbuf_cstr(f->path), "wb");
        if (fp == NULL) {
            sbuf_kill(buf);
            return SMB_ERR_IO;
        }
        len = sbuf_len(buf);
        written = (len > 0) ? fwrite(sbuf_cstr(buf), 1, len, fp) : 0;
        sbuf_kill(buf);
        if (fclose(fp) != 0 || written != len) {
            return SMB_ERR_IO;
        }
        f->dirty = 0;
    }

    return SMB_OK;
}

static void smb_print_dom_node(FILE *fp, const void *ptr, void *user_ctx)
{
    const smb_node *n = (const smb_node *)ptr;

    (void)user_ctx;
    if (n == NULL) {
        return;
    }

    switch (n->type) {
        case SMB_ROOT:
            fprintf(fp, "[SMB_ROOT]");
            break;
        case SMB_SECTION:
            fprintf(fp, "[%s]  (file#%lu:%lu)",
                    n->name != NULL ? sbuf_cstr(n->name) : "",
                    (unsigned long)n->file_id, (unsigned long)n->line_no);
            break;
        case SMB_PARAM:
            fprintf(fp, "%s = \"%s\"  (file#%lu:%lu)",
                    n->name != NULL ? sbuf_cstr(n->name) : "",
                    n->value != NULL ? sbuf_cstr(n->value) : "",
                    (unsigned long)n->file_id, (unsigned long)n->line_no);
            break;
        case SMB_INCLUDE:
            fprintf(fp, "include = \"%s\"%s  (file#%lu:%lu)",
                    n->value != NULL ? sbuf_cstr(n->value) : "",
                    n->has_macro ? " [macro]" : "",
                    (unsigned long)n->file_id, (unsigned long)n->line_no);
            break;
        case SMB_INCLUDED_FILE:
            fprintf(fp, "[INCLUDED_FILE] \"%s\" (file#%lu)",
                    n->value != NULL ? sbuf_cstr(n->value) : "",
                    (unsigned long)n->file_id);
            break;
        case SMB_COMMENT:
            fprintf(fp, "%c%s",
                    n->comment_char ? n->comment_char : '#',
                    n->value != NULL ? sbuf_cstr(n->value) : "");
            break;
        case SMB_BLANK:
            fprintf(fp, "(blank)");
            break;
    }
}

void smb_dump_tree(const smb_conf *conf, FILE *fp)
{
    if (conf == NULL || conf->tree == NULL || fp == NULL) {
        return;
    }
    dom_dump(conf->tree, fp, smb_print_dom_node, NULL);
}
