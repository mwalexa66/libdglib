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
 * recursive, comment-aware Squid squid.conf SAX & DOM parser implementation
 * strict ANSI C (C89/C90)
 ****************************************************************************/
#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif

#include "libdglib.h"
#include "sqconf.h"

#include <ctype.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(_WIN64)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#ifndef S_ISDIR
#define S_ISDIR(m) (((m) & S_IFMT) == S_IFDIR)
#endif
#endif

/****************************************************************************
 * C89 String, Path, Wildcard & File Helpers
 ****************************************************************************/
static int sq_is_space(char c)
{
    return (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f');
}

static int sq_stricmp(const char *a, const char *b)
{
    unsigned char ca;
    unsigned char cb;

    if (a == NULL && b == NULL) {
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

static char *sq_strdup(const char *s)
{
    size_t n;
    char *p;

    if (s == NULL) {
        return NULL;
    }
    n = strlen(s) + 1;
    p = (char *)g_dg_alloc.malloc_fn(n);
    if (p != NULL) {
        memcpy(p, s, n);
    }
    return p;
}

static void sq_clear_error(squid_error *err)
{
    if (err != NULL) {
        err->code = SQUID_OK;
        err->line = 0;
        err->file[0] = '\0';
        err->msg[0] = '\0';
    }
}

static void sq_set_error(squid_error *err, int code, const char *file,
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

static FILE *sq_fopen(const char *filename, const wchar_t *wfilename, const char *mode)
{
    if (filename != NULL) {
        return fopen(filename, mode);
    }
#if defined(_WIN32) || defined(_WIN64)
    if (wfilename != NULL) {
        wchar_t wmode[8];
        size_t i;
        for (i = 0; mode[i] != '\0' && i + 1 < sizeof(wmode) / sizeof(wmode[0]); i++) {
            wmode[i] = (wchar_t)mode[i];
        }
        wmode[i] = L'\0';
        return _wfopen(wfilename, wmode);
    }
#else
    (void)wfilename;
#endif
    return NULL;
}

static int sq_is_abs_path(const char *p)
{
    if (p == NULL || p[0] == '\0') {
        return 0;
    }
    if (p[0] == '/' || p[0] == '\\') {
        return 1;
    }
    if (isalpha((unsigned char)p[0]) && p[1] == ':') {
        return 1;
    }
    return 0;
}

static void sq_extract_dir(const char *filepath, sbuf *out_dir)
{
    const char *s1;
    const char *s2;
    const char *last;

    sbuf_clear(out_dir);
    if (filepath == NULL || filepath[0] == '\0') {
        sbuf_append_cstr(out_dir, ".");
        return;
    }
    s1 = strrchr(filepath, '/');
    s2 = strrchr(filepath, '\\');
    last = s1;
    if (s2 != NULL && (last == NULL || s2 > last)) {
        last = s2;
    }
    if (last == NULL) {
        sbuf_append_cstr(out_dir, ".");
    } else if (last == filepath) {
        sbuf_append_char(out_dir, *filepath);
    } else {
        sbuf_append_mem(out_dir, filepath, (size_t)(last - filepath));
    }
}

static void sq_join_path(const char *base, const char *rel, sbuf *out)
{
    size_t blen;

    sbuf_clear(out);
    if (rel == NULL || rel[0] == '\0') {
        if (base != NULL) {
            sbuf_append_cstr(out, base);
        }
        return;
    }
    if (sq_is_abs_path(rel) || base == NULL || base[0] == '\0' || strcmp(base, ".") == 0) {
        sbuf_append_cstr(out, rel);
        return;
    }
    sbuf_append_cstr(out, base);
    blen = sbuf_len(out);
    if (blen > 0 && sbuf_cstr(out)[blen - 1] != '/' && sbuf_cstr(out)[blen - 1] != '\\') {
        sbuf_append_char(out, '/');
    }
    sbuf_append_cstr(out, rel);
}

static int sq_has_wildcard(const char *s)
{
    if (s == NULL) {
        return 0;
    }
    while (*s != '\0') {
        if (*s == '*' || *s == '?') {
            return 1;
        }
        s++;
    }
    return 0;
}

static int sq_glob_match(const char *pat, const char *str)
{
    const char *star = NULL;
    const char *ss = NULL;

    while (*str != '\0') {
        if (*pat == '?' || *pat == *str) {
            pat++;
            str++;
        } else if (*pat == '*') {
            star = pat++;
            ss = str;
        } else if (star != NULL) {
            pat = star + 1;
            str = ++ss;
        } else {
            return 0;
        }
    }
    while (*pat == '*') {
        pat++;
    }
    return (*pat == '\0');
}

static int sq_cmp_strptr(const void *a, const void *b)
{
    const char *sa = *(const char * const *)a;
    const char *sb = *(const char * const *)b;
    return strcmp(sa, sb);
}

static void sq_free_path_list(char **list, size_t count)
{
    size_t i;
    if (list == NULL) {
        return;
    }
    for (i = 0; i < count; i++) {
        g_dg_alloc.free_fn(list[i]);
    }
    g_dg_alloc.free_fn(list);
}

static int sq_resolve_glob_files(const char *pattern, char ***out_paths, size_t *out_count)
{
    char **list = NULL;
    size_t count = 0;
    size_t cap = 0;

    *out_paths = NULL;
    *out_count = 0;

    if (pattern == NULL || pattern[0] == '\0') {
        return 0;
    }

    if (!sq_has_wildcard(pattern)) {
#if defined(_WIN32) || defined(_WIN64)
        DWORD attrs = GetFileAttributesA(pattern);
        if (attrs == INVALID_FILE_ATTRIBUTES) {
            return 0;
        }
        if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            sbuf *dir_pat = sbuf_init(128);
            int rc;
            if (dir_pat == NULL) {
                return -1;
            }
            sq_join_path(pattern, "*", dir_pat);
            rc = sq_resolve_glob_files(sbuf_cstr(dir_pat), out_paths, out_count);
            sbuf_kill(dir_pat);
            return rc;
        }
#else
        struct stat st;
        if (stat(pattern, &st) != 0) {
            return 0;
        }
        if (S_ISDIR(st.st_mode)) {
            sbuf *dir_pat = sbuf_init(128);
            int rc;
            if (dir_pat == NULL) {
                return -1;
            }
            sq_join_path(pattern, "*", dir_pat);
            rc = sq_resolve_glob_files(sbuf_cstr(dir_pat), out_paths, out_count);
            sbuf_kill(dir_pat);
            return rc;
        }
#endif
        list = (char **)g_dg_alloc.malloc_fn(sizeof(char *));
        if (list == NULL) {
            return -1;
        }
        list[0] = sq_strdup(pattern);
        if (list[0] == NULL) {
            g_dg_alloc.free_fn(list);
            return -1;
        }
        *out_paths = list;
        *out_count = 1;
        return 1;
    }

    {
        sbuf *dir_sb = sbuf_init(64);
        sbuf *full_sb = sbuf_init(128);
        const char *slash1 = strrchr(pattern, '/');
        const char *slash2 = strrchr(pattern, '\\');
        const char *sep = slash1;
        const char *file_pat;

        if (dir_sb == NULL || full_sb == NULL) {
            sbuf_kill(dir_sb);
            sbuf_kill(full_sb);
            return -1;
        }
        if (slash2 != NULL && (sep == NULL || slash2 > sep)) {
            sep = slash2;
        }
        if (sep == NULL) {
            sbuf_append_cstr(dir_sb, ".");
            file_pat = pattern;
        } else {
            if (sep == pattern) {
                sbuf_append_char(dir_sb, *pattern);
            } else {
                sbuf_append_mem(dir_sb, pattern, (size_t)(sep - pattern));
            }
            file_pat = sep + 1;
        }

#if defined(_WIN32) || defined(_WIN64)
        {
            WIN32_FIND_DATAA ffd;
            HANDLE hFind;
            sbuf *search_sb = sbuf_clone(dir_sb);
            if (search_sb == NULL) {
                sbuf_kill(dir_sb);
                sbuf_kill(full_sb);
                return -1;
            }
            sbuf_append_cstr(search_sb, "\\*");
            hFind = FindFirstFileA(sbuf_cstr(search_sb), &ffd);
            sbuf_kill(search_sb);

            if (hFind != INVALID_HANDLE_VALUE) {
                do {
                    if (ffd.cFileName[0] == '.') {
                        continue;
                    }
                    if ((ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0) {
                        continue;
                    }
                    if (sq_glob_match(file_pat, ffd.cFileName)) {
                        sq_join_path(sbuf_cstr(dir_sb), ffd.cFileName, full_sb);
                        if (count == cap) {
                            size_t ncap = (cap > 0) ? (cap * 2) : 8;
                            char **nl = (char **)g_dg_alloc.realloc_fn(list, ncap * sizeof(char *));
                            if (nl == NULL) {
                                FindClose(hFind);
                                sq_free_path_list(list, count);
                                sbuf_kill(dir_sb);
                                sbuf_kill(full_sb);
                                return -1;
                            }
                            list = nl;
                            cap = ncap;
                        }
                        list[count] = sq_strdup(sbuf_cstr(full_sb));
                        if (list[count] == NULL) {
                            FindClose(hFind);
                            sq_free_path_list(list, count);
                            sbuf_kill(dir_sb);
                            sbuf_kill(full_sb);
                            return -1;
                        }
                        count++;
                    }
                } while (FindNextFileA(hFind, &ffd) != 0);
                FindClose(hFind);
            }
        }
#else
        {
            DIR *dp = opendir(sbuf_cstr(dir_sb));
            if (dp != NULL) {
                struct dirent *ent;
                while ((ent = readdir(dp)) != NULL) {
                    struct stat st;
                    if (ent->d_name[0] == '.') {
                        continue;
                    }
                    if (!sq_glob_match(file_pat, ent->d_name)) {
                        continue;
                    }
                    sq_join_path(sbuf_cstr(dir_sb), ent->d_name, full_sb);
                    if (stat(sbuf_cstr(full_sb), &st) == 0 && !S_ISDIR(st.st_mode)) {
                        if (count == cap) {
                            size_t ncap = (cap > 0) ? (cap * 2) : 8;
                            char **nl = (char **)g_dg_alloc.realloc_fn(list, ncap * sizeof(char *));
                            if (nl == NULL) {
                                closedir(dp);
                                sq_free_path_list(list, count);
                                sbuf_kill(dir_sb);
                                sbuf_kill(full_sb);
                                return -1;
                            }
                            list = nl;
                            cap = ncap;
                        }
                        list[count] = sq_strdup(sbuf_cstr(full_sb));
                        if (list[count] == NULL) {
                            closedir(dp);
                            sq_free_path_list(list, count);
                            sbuf_kill(dir_sb);
                            sbuf_kill(full_sb);
                            return -1;
                        }
                        count++;
                    }
                }
                closedir(dp);
            }
        }
#endif
        sbuf_kill(dir_sb);
        sbuf_kill(full_sb);
    }

    if (count > 1) {
        qsort(list, count, sizeof(char *), sq_cmp_strptr);
    }
    *out_paths = list;
    *out_count = count;
    return (int)count;
}

/****************************************************************************
 * Secondary Hash Table Index Helpers (htab)
 ****************************************************************************/
static size_t sq_ci_hash(const void *key, void *user_ctx)
{
    const char *s = (const char *)key;
    size_t h = 0;
    size_t g;

    (void)user_ctx;
    if (s == NULL) {
        return 0;
    }
    while (*s != '\0') {
        h = (h << 4) + (unsigned char)tolower((unsigned char)*s);
        g = h & ((size_t)0xF << (sizeof(size_t) * 8 - 4));
        if (g != 0) {
            h ^= g >> (sizeof(size_t) * 8 - 8);
            h ^= g;
        }
        s++;
    }
    return h;
}

static int sq_ci_cmp(const void *a, const void *b, void *user_ctx)
{
    (void)user_ctx;
    return sq_stricmp((const char *)a, (const char *)b);
}

static void sq_index_add(squid_conf *conf, squid_node *node)
{
    squid_node *head;
    squid_node *tail;

    if (conf == NULL || conf->index == NULL || node == NULL || node->name == NULL) {
        return;
    }
    if (node->type != SQUID_DIRECTIVE &&
        node->type != SQUID_IF &&
        node->type != SQUID_INCLUDE) {
        return;
    }

    node->next_same = NULL;
    head = (squid_node *)htab_search(conf->index, sbuf_cstr(node->name));
    if (head == NULL) {
        htab_insert(conf->index, (void *)sbuf_cstr(node->name), node, NULL);
    } else {
        tail = head;
        while (tail->next_same != NULL) {
            tail = tail->next_same;
        }
        tail->next_same = node;
    }
}

static void sq_index_remove(squid_conf *conf, squid_node *node)
{
    squid_node *head;
    squid_node *prev;
    squid_node *curr;

    if (conf == NULL || conf->index == NULL || node == NULL || node->name == NULL) {
        return;
    }
    head = (squid_node *)htab_search(conf->index, sbuf_cstr(node->name));
    if (head == NULL) {
        return;
    }
    if (head == node) {
        /*
         * Delete first so htab does not retain node->name's buffer as key
         * after node is freed; re-insert next_same with its own key buffer.
         */
        htab_delete(conf->index, sbuf_cstr(node->name), NULL);
        if (node->next_same != NULL) {
            htab_insert(conf->index, (void *)sbuf_cstr(node->next_same->name),
                        node->next_same, NULL);
        }
        node->next_same = NULL;
        return;
    }
    prev = head;
    curr = head->next_same;
    while (curr != NULL) {
        if (curr == node) {
            prev->next_same = curr->next_same;
            node->next_same = NULL;
            return;
        }
        prev = curr;
        curr = curr->next_same;
    }
}

/****************************************************************************
 * DOM Node Constructors, Destructor, and File Table Management
 ****************************************************************************/
static squid_node *sq_alloc_node(squid_node_type type)
{
    squid_node *n = (squid_node *)dom_newnode(sizeof(squid_node));
    if (n != NULL) {
        memset(n, 0, sizeof(*n));
        n->type = type;
    }
    return n;
}

static int sq_populate_args(squid_node *n, const char **argv, size_t argc)
{
    size_t i;

    if (argc == 0 || argv == NULL) {
        n->args = NULL;
        n->argc = 0;
        return 0;
    }
    n->args = (sbuf **)g_dg_alloc.calloc_fn(argc, sizeof(sbuf *));
    if (n->args == NULL) {
        return -1;
    }
    for (i = 0; i < argc; i++) {
        n->args[i] = sbuf_from_cstr(argv[i] != NULL ? argv[i] : "");
        if (n->args[i] == NULL) {
            size_t j;
            for (j = 0; j < i; j++) {
                sbuf_kill(n->args[j]);
            }
            g_dg_alloc.free_fn(n->args);
            n->args = NULL;
            return -1;
        }
    }
    n->argc = argc;
    return 0;
}

squid_node *squid_new_directive(const char *name, const char **argv, size_t argc)
{
    squid_node *n;

    if (name == NULL || name[0] == '\0') {
        return NULL;
    }
    n = sq_alloc_node(SQUID_DIRECTIVE);
    if (n == NULL) {
        return NULL;
    }
    n->name = sbuf_from_cstr(name);
    if (n->name == NULL || sq_populate_args(n, argv, argc) != 0) {
        squid_freenode(n);
        return NULL;
    }
    return n;
}

squid_node *squid_new_if(const char **argv, size_t argc)
{
    squid_node *n = sq_alloc_node(SQUID_IF);
    if (n == NULL) {
        return NULL;
    }
    n->name = sbuf_from_cstr("if");
    if (n->name == NULL || sq_populate_args(n, argv, argc) != 0) {
        squid_freenode(n);
        return NULL;
    }
    return n;
}

squid_node *squid_new_comment(const char *text)
{
    squid_node *n = sq_alloc_node(SQUID_COMMENT);
    if (n == NULL) {
        return NULL;
    }
    n->raw_text = sbuf_from_cstr(text != NULL ? text : "");
    if (n->raw_text == NULL) {
        squid_freenode(n);
        return NULL;
    }
    return n;
}

squid_node *squid_new_blank(void)
{
    return sq_alloc_node(SQUID_BLANK);
}

void squid_freenode(void *ptr)
{
    squid_node *n = (squid_node *)ptr;
    size_t i;

    if (n == NULL) {
        return;
    }
    if (n->name != NULL) {
        sbuf_kill(n->name);
    }
    if (n->args != NULL) {
        for (i = 0; i < n->argc; i++) {
            if (n->args[i] != NULL) {
                sbuf_kill(n->args[i]);
            }
        }
        g_dg_alloc.free_fn(n->args);
    }
    if (n->raw_text != NULL) {
        sbuf_kill(n->raw_text);
    }
    if (n->inline_comment != NULL) {
        sbuf_kill(n->inline_comment);
    }
    dom_freenode(n);
}

void squid_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    squid_freenode(ptr);
}

static squid_file *sq_register_file(squid_conf *conf, const char *path, size_t depth)
{
    squid_file *f;

    if (conf->file_count == conf->file_cap) {
        size_t ncap = (conf->file_cap > 0) ? (conf->file_cap * 2) : 8;
        squid_file **nf = (squid_file **)g_dg_alloc.realloc_fn(conf->files, ncap * sizeof(squid_file *));
        if (nf == NULL) {
            return NULL;
        }
        conf->files = nf;
        conf->file_cap = ncap;
    }
    f = (squid_file *)g_dg_alloc.calloc_fn(1, sizeof(squid_file));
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
    conf->files[conf->file_count++] = f;
    return f;
}

void squid_kill(squid_conf *conf)
{
    size_t i;

    if (conf == NULL) {
        return;
    }
    if (conf->index != NULL) {
        htab_kill(conf->index, NULL, NULL, NULL);
    }
    if (conf->tree != NULL) {
        dom_kill(conf->tree, squid_freenode_cb, NULL);
    }
    if (conf->files != NULL) {
        for (i = 0; i < conf->file_count; i++) {
            if (conf->files[i] != NULL) {
                sbuf_kill(conf->files[i]->path);
                g_dg_alloc.free_fn(conf->files[i]);
            }
        }
        g_dg_alloc.free_fn(conf->files);
    }
    g_dg_alloc.free_fn(conf);
}

/****************************************************************************
 * Squid Argument & Inline-Comment Tokenizer
 *
 * Rules matching Squid's cf_parser:
 *  - Inside "double quotes": \" and \\ are unescaped.
 *  - Outside double quotes: backslashes are literal (preserves regexes like \.exe$).
 *  - '#' starts an inline comment only when preceded by whitespace (or at BOL)
 *    outside quotes; an unquoted '#' attached to a token (e.g. URL fragment) stays literal.
 ****************************************************************************/
static void sq_free_sbuf_args(sbuf **args, size_t argc)
{
    size_t i;
    if (args == NULL) {
        return;
    }
    for (i = 0; i < argc; i++) {
        if (args[i] != NULL) {
            sbuf_kill(args[i]);
        }
    }
    g_dg_alloc.free_fn(args);
}

static int sq_tokenize_args(const char *p, sbuf ***out_args, size_t *out_argc,
                            sbuf **out_inline_comment)
{
    sbuf **list = NULL;
    size_t count = 0;
    size_t cap = 0;

    *out_args = NULL;
    *out_argc = 0;
    if (out_inline_comment != NULL) {
        *out_inline_comment = NULL;
    }

    while (*p != '\0') {
        sbuf *tok;
        int in_quote = 0;

        while (*p != '\0' && sq_is_space(*p)) {
            p++;
        }
        if (*p == '\0') {
            break;
        }

        /* Whitespace-preceded '#' outside quotes starts trailing inline comment */
        if (*p == '#') {
            p++;
            if (*p == ' ') {
                p++;
            }
            if (out_inline_comment != NULL) {
                *out_inline_comment = sbuf_from_cstr(p);
                if (*out_inline_comment == NULL) {
                    sq_free_sbuf_args(list, count);
                    return SQUID_ERR_NOMEM;
                }
            }
            break;
        }

        tok = sbuf_init(32);
        if (tok == NULL) {
            sq_free_sbuf_args(list, count);
            return SQUID_ERR_NOMEM;
        }

        while (*p != '\0') {
            if (in_quote) {
                if (*p == '\\' && (p[1] == '"' || p[1] == '\\')) {
                    p++;
                    sbuf_append_char(tok, *p);
                    p++;
                } else if (*p == '"') {
                    in_quote = 0;
                    p++;
                } else {
                    sbuf_append_char(tok, *p);
                    p++;
                }
            } else {
                if (sq_is_space(*p)) {
                    break;
                }
                if (*p == '"') {
                    in_quote = 1;
                    p++;
                } else {
                    sbuf_append_char(tok, *p);
                    p++;
                }
            }
        }

        if (in_quote) {
            sbuf_kill(tok);
            sq_free_sbuf_args(list, count);
            if (out_inline_comment != NULL && *out_inline_comment != NULL) {
                sbuf_kill(*out_inline_comment);
                *out_inline_comment = NULL;
            }
            return SQUID_ERR_SYNTAX;
        }

        if (count == cap) {
            size_t ncap = (cap > 0) ? (cap * 2) : 4;
            sbuf **nl = (sbuf **)g_dg_alloc.realloc_fn(list, ncap * sizeof(sbuf *));
            if (nl == NULL) {
                sbuf_kill(tok);
                sq_free_sbuf_args(list, count);
                return SQUID_ERR_NOMEM;
            }
            list = nl;
            cap = ncap;
        }
        list[count++] = tok;
    }

    *out_args = list;
    *out_argc = count;
    return SQUID_OK;
}

/****************************************************************************
 * Iterative Binary Search Keyword Dispatch & Active Include Set
 ****************************************************************************/
typedef enum sq_keyword_id {
    SQ_KW_DIRECTIVE = 0,
    SQ_KW_ELSE,
    SQ_KW_ENDIF,
    SQ_KW_IF,
    SQ_KW_INCLUDE
} sq_keyword_id;

typedef struct sq_keyword_entry {
    const char *name;
    sq_keyword_id id;
} sq_keyword_entry;

static sq_keyword_id sq_lookup_keyword(const char *name)
{
    static const sq_keyword_entry keywords[] = {
        { "else",    SQ_KW_ELSE },
        { "endif",   SQ_KW_ENDIF },
        { "if",      SQ_KW_IF },
        { "include", SQ_KW_INCLUDE }
    };
    size_t lo = 0;
    size_t hi = sizeof(keywords) / sizeof(keywords[0]);

    if (name == NULL) {
        return SQ_KW_DIRECTIVE;
    }
    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int cmp = strcmp(name, keywords[mid].name);
        if (cmp == 0) {
            return keywords[mid].id;
        }
        if (cmp < 0) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    return SQ_KW_DIRECTIVE;
}

typedef struct sq_parse_state {
    const squid_sax_callbacks *cb;
    void *user_ctx;
    int options;
    squid_error *err;
    char **active_paths;
    size_t active_count;
    size_t active_cap;
    size_t next_file_id;
} sq_parse_state;

static void sq_report_error(sq_parse_state *st, int code, const char *file,
                            size_t line, const char *msg)
{
    squid_error local_err;
    squid_error *target;

    if (st == NULL) {
        return;
    }
    target = (st->err != NULL) ? st->err : &local_err;
    sq_set_error(target, code, file, line, msg);
    if (st->cb != NULL && st->cb->on_error != NULL) {
        st->cb->on_error(st->user_ctx, target);
    }
}

static int sq_find_active_file(const sq_parse_state *st, const char *path, size_t *out_idx)
{
    size_t lo = 0;
    size_t hi = st->active_count;

    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
        int cmp = strcmp(path, st->active_paths[mid]);
        if (cmp == 0) {
            *out_idx = mid;
            return 1;
        }
        if (cmp < 0) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    *out_idx = lo;
    return 0;
}

static int sq_push_active_file(sq_parse_state *st, const char *path)
{
    size_t idx = 0;
    char *copy;

    if (sq_find_active_file(st, path, &idx)) {
        return SQUID_ERR_CIRCULAR_INCLUDE;
    }
    if (st->active_count == st->active_cap) {
        size_t ncap = (st->active_cap > 0) ? (st->active_cap * 2) : 8;
        char **ns = (char **)g_dg_alloc.realloc_fn(st->active_paths, ncap * sizeof(char *));
        if (ns == NULL) {
            return SQUID_ERR_NOMEM;
        }
        st->active_paths = ns;
        st->active_cap = ncap;
    }
    copy = sq_strdup(path);
    if (copy == NULL) {
        return SQUID_ERR_NOMEM;
    }
    if (idx < st->active_count) {
        memmove(&st->active_paths[idx + 1], &st->active_paths[idx],
                (st->active_count - idx) * sizeof(char *));
    }
    st->active_paths[idx] = copy;
    st->active_count++;
    return SQUID_OK;
}

static void sq_pop_active_file(sq_parse_state *st, const char *path)
{
    size_t idx = 0;

    if (path == NULL || st->active_count == 0) {
        return;
    }
    if (sq_find_active_file(st, path, &idx)) {
        g_dg_alloc.free_fn(st->active_paths[idx]);
        if (idx + 1 < st->active_count) {
            memmove(&st->active_paths[idx], &st->active_paths[idx + 1],
                    (st->active_count - (idx + 1)) * sizeof(char *));
        }
        st->active_count--;
    }
}

static void sq_cleanup_parse_state(sq_parse_state *st)
{
    size_t i;
    for (i = 0; i < st->active_count; i++) {
        g_dg_alloc.free_fn(st->active_paths[i]);
    }
    g_dg_alloc.free_fn(st->active_paths);
    st->active_paths = NULL;
    st->active_count = 0;
    st->active_cap = 0;
}

/****************************************************************************
 * Core Recursive SAX Parser Engine
 ****************************************************************************/
static int sq_sax_parse_buffer(sq_parse_state *st, const squid_file *file,
                               const char *src, size_t len, const char *cur_dir);

#define SQUID_MAX_INCLUDE_DEPTH 64

/*if (include_depth > SQUID_MAX_INCLUDE_DEPTH) {
    sq_report_error(st, SQUID_ERR_CIRCULAR_INCLUDE, disp_name, 0,
                    "maximum include nesting depth exceeded");
    return SQUID_ERR_CIRCULAR_INCLUDE;
}*/

static int sq_sax_process_file(sq_parse_state *st, const char *filename,
                               const wchar_t *wfilename, size_t include_depth)
{
    FILE *fp;
    long fsz;
    char *buf;
    size_t nread;
    squid_file fmeta;
    sbuf *path_sb;
    sbuf *dir_sb;
    int rc;
    const char *disp_name = (filename != NULL) ? filename : "<wide-path>";

	if (include_depth > SQUID_MAX_INCLUDE_DEPTH) {
		sq_report_error(st, SQUID_ERR_CIRCULAR_INCLUDE, disp_name, 0,
                    "maximum include nesting depth exceeded");
		return SQUID_ERR_CIRCULAR_INCLUDE;
	}

    if (filename != NULL) {
#if !defined(_WIN32) && !defined(_WIN64)
        struct stat st_buf;
        if (stat(filename, &st_buf) == 0 && S_ISDIR(st_buf.st_mode)) {
            sq_report_error(st, SQUID_ERR_IO, disp_name, 0, "target path is a directory");
            return SQUID_ERR_IO;
        }
#endif
        rc = sq_push_active_file(st, filename);
        if (rc != SQUID_OK) {
            sq_report_error(st, rc, filename, 0,
                            (rc == SQUID_ERR_CIRCULAR_INCLUDE)
                            ? "circular include detected" : "out of memory");
            return rc;
        }
    }

    fp = sq_fopen(filename, wfilename, "rb");
    if (fp == NULL) {
        if (filename != NULL) {
            sq_pop_active_file(st, filename);
        }
        sq_report_error(st, SQUID_ERR_IO, disp_name, 0, strerror(errno));
        return SQUID_ERR_IO;
    }

    if (fseek(fp, 0, SEEK_END) != 0 || (fsz = ftell(fp)) < 0 ||
        (unsigned long)fsz > (unsigned long)((size_t)-1 - 1)) {
        fclose(fp);
        if (filename != NULL) {
            sq_pop_active_file(st, filename);
        }
        sq_report_error(st, SQUID_ERR_IO, disp_name, 0, "cannot seek config file");
        return SQUID_ERR_IO;
    }
    rewind(fp);

    buf = (char *)g_dg_alloc.malloc_fn((size_t)fsz + 1);
    if (buf == NULL) {
        fclose(fp);
        if (filename != NULL) {
            sq_pop_active_file(st, filename);
        }
        sq_report_error(st, SQUID_ERR_NOMEM, disp_name, 0, "out of memory");
        return SQUID_ERR_NOMEM;
    }
    nread = fread(buf, 1, (size_t)fsz, fp);
    if (nread < (size_t)fsz && ferror(fp)) {
        g_dg_alloc.free_fn(buf);
        fclose(fp);
        if (filename != NULL) {
            sq_pop_active_file(st, filename);
        }
        sq_report_error(st, SQUID_ERR_IO, disp_name, 0, "error reading config file");
        return SQUID_ERR_IO;
    }
    buf[nread] = '\0';
    fclose(fp);

    path_sb = sbuf_from_cstr(disp_name);
    dir_sb = sbuf_init(64);
    if (path_sb == NULL || dir_sb == NULL) {
        g_dg_alloc.free_fn(buf);
        sbuf_kill(path_sb);
        sbuf_kill(dir_sb);
        if (filename != NULL) {
            sq_pop_active_file(st, filename);
        }
        sq_report_error(st, SQUID_ERR_NOMEM, disp_name, 0, "out of memory");
        return SQUID_ERR_NOMEM;
    }
    sq_extract_dir(filename, dir_sb);

    memset(&fmeta, 0, sizeof(fmeta));
    fmeta.file_id = st->next_file_id++;
    fmeta.path = path_sb;
    fmeta.include_depth = include_depth;

    if (st->cb != NULL && st->cb->on_file_enter != NULL) {
        if (st->cb->on_file_enter(st->user_ctx, &fmeta) != 0) {
            sq_report_error(st, SQUID_ERR_ABORTED, disp_name, 0, "aborted by callback");
            rc = SQUID_ERR_ABORTED;
            goto cleanup;
        }
    }

    rc = sq_sax_parse_buffer(st, &fmeta, buf, nread, sbuf_cstr(dir_sb));

    if (rc == SQUID_OK && st->cb != NULL && st->cb->on_file_exit != NULL) {
        if (st->cb->on_file_exit(st->user_ctx, &fmeta) != 0) {
            sq_report_error(st, SQUID_ERR_ABORTED, disp_name, 0, "aborted by callback");
            rc = SQUID_ERR_ABORTED;
        }
    }

cleanup:
    g_dg_alloc.free_fn(buf);
    sbuf_kill(path_sb);
    sbuf_kill(dir_sb);
    if (filename != NULL) {
        sq_pop_active_file(st, filename);
    }
    return rc;
}

static int sq_sax_parse_buffer(sq_parse_state *st, const squid_file *file,
                               const char *src, size_t len, const char *cur_dir)
{
    size_t pos = 0;
    size_t line_no = 1;
    sbuf *line_sb = sbuf_init(256);
    int *else_seen_stack = NULL;
    size_t if_depth = 0;
    size_t if_cap = 0;
    int rc = SQUID_OK;
    const char *fname = (file != NULL && file->path != NULL) ? sbuf_cstr(file->path) : "<memory>";

    if (line_sb == NULL) {
        sq_report_error(st, SQUID_ERR_NOMEM, fname, 0, "out of memory");
        return SQUID_ERR_NOMEM;
    }

    /* Skip optional UTF-8 BOM */
    if (len >= 3 &&
        (unsigned char)src[0] == 0xEF &&
        (unsigned char)src[1] == 0xBB &&
        (unsigned char)src[2] == 0xBF) {
        pos = 3;
    }

    while (pos < len) {
        size_t start_line = line_no;
        const char *p;

        sbuf_clear(line_sb);

        /* Assemble one logical line, honoring trailing '\' line continuations */
        while (pos < len) {
            size_t line_start = pos;
            size_t line_end;
            size_t content_end;

            while (pos < len && src[pos] != '\n') {
                pos++;
            }
            line_end = pos;
            if (pos < len && src[pos] == '\n') {
                pos++;
                line_no++;
            }

            content_end = line_end;
            if (content_end > line_start && src[content_end - 1] == '\r') {
                content_end--;
            }

            /* Check for trailing '\' continuation (not on comment lines) */
            if (content_end > line_start && src[content_end - 1] == '\\') {
                const char *chk = src + line_start;
                while (chk < src + content_end && (*chk == ' ' || *chk == '\t')) {
                    chk++;
                }
                if (chk < src + content_end && *chk != '#') {
                    size_t bs = 0;
                    size_t k = content_end;
                    while (k > line_start && src[k - 1] == '\\') {
                        bs++;
                        k--;
                    }
                    if ((bs & 1) != 0) {
                        sbuf_append_mem(line_sb, src + line_start, (content_end - 1) - line_start);
                        continue;
                    }
                }
            }

            sbuf_append_mem(line_sb, src + line_start, content_end - line_start);
            break;
        }

        p = sbuf_cstr(line_sb);
        while (*p != '\0' && sq_is_space(*p)) {
            p++;
        }

        /* 1. Blank line */
        if (*p == '\0') {
            if (st->cb != NULL && st->cb->on_blank != NULL) {
                if (st->cb->on_blank(st->user_ctx, file, start_line) != 0) {
                    sq_report_error(st, SQUID_ERR_ABORTED, fname, start_line, "aborted by callback");
                    rc = SQUID_ERR_ABORTED;
                    break;
                }
            }
            continue;
        }

        /* 2. Full-line comment */
        if (*p == '#') {
            p++;
            if (*p == ' ') {
                p++;
            }
            if (st->cb != NULL && st->cb->on_comment != NULL) {
                if (st->cb->on_comment(st->user_ctx, file, start_line, p) != 0) {
                    sq_report_error(st, SQUID_ERR_ABORTED, fname, start_line, "aborted by callback");
                    rc = SQUID_ERR_ABORTED;
                    break;
                }
            }
            continue;
        }

        /* 3. Directive, conditional (if/else/endif), or include */
        {
            const char *name_start = p;
            sbuf *dir_name;
            sbuf **args = NULL;
            size_t argc = 0;
            sbuf *inline_cmt = NULL;
            const char *cmt_cstr;
            int trc;
            sq_keyword_id kw;

            while (*p != '\0' && !sq_is_space(*p)) {
                p++;
            }
            dir_name = sbuf_from_mem(name_start, (size_t)(p - name_start));
            if (dir_name == NULL) {
                sq_report_error(st, SQUID_ERR_NOMEM, fname, start_line, "out of memory");
                rc = SQUID_ERR_NOMEM;
                break;
            }

            trc = sq_tokenize_args(p, &args, &argc, &inline_cmt);
            if (trc != SQUID_OK) {
                sbuf_kill(dir_name);
                rc = trc;
                sq_report_error(st, rc, fname, start_line,
                                (rc == SQUID_ERR_SYNTAX) ? "unterminated quote in directive" : "out of memory");
                break;
            }
            cmt_cstr = (inline_cmt != NULL) ? sbuf_cstr(inline_cmt) : NULL;
            kw = sq_lookup_keyword(sbuf_cstr(dir_name));

            switch (kw) {
                case SQ_KW_IF:
                    if (if_depth == if_cap) {
                        size_t ncap = (if_cap > 0) ? (if_cap * 2) : 8;
                        int *ns = (int *)g_dg_alloc.realloc_fn(else_seen_stack, ncap * sizeof(int));
                        if (ns == NULL) {
                            sq_report_error(st, SQUID_ERR_NOMEM, fname, start_line, "out of memory");
                            rc = SQUID_ERR_NOMEM;
                            break;
                        }
                        else_seen_stack = ns;
                        if_cap = ncap;
                    }
                    else_seen_stack[if_depth++] = 0;

                    if (st->cb != NULL && st->cb->on_if_start != NULL) {
                        if (st->cb->on_if_start(st->user_ctx, file, start_line,
                                                (const sbuf * const *)args, argc, cmt_cstr) != 0) {
                            sq_report_error(st, SQUID_ERR_ABORTED, fname, start_line, "aborted by callback");
                            rc = SQUID_ERR_ABORTED;
                        }
                    }
                    break;

                case SQ_KW_ELSE:
                    if (argc > 0) {
                        sq_report_error(st, SQUID_ERR_SYNTAX, fname, start_line,
                                        "'else' does not accept arguments");
                        rc = SQUID_ERR_SYNTAX;
                        break;
                    }
                    if (if_depth == 0 || else_seen_stack[if_depth - 1] != 0) {
                        sq_report_error(st, SQUID_ERR_COND_MISMATCH, fname, start_line,
                                        "unexpected or duplicate 'else' without matching 'if'");
                        rc = SQUID_ERR_COND_MISMATCH;
                        break;
                    }
                    else_seen_stack[if_depth - 1] = 1;

                    if (st->cb != NULL && st->cb->on_else != NULL) {
                        if (st->cb->on_else(st->user_ctx, file, start_line, cmt_cstr) != 0) {
                            sq_report_error(st, SQUID_ERR_ABORTED, fname, start_line, "aborted by callback");
                            rc = SQUID_ERR_ABORTED;
                        }
                    }
                    break;

                case SQ_KW_ENDIF:
                    if (argc > 0) {
                        sq_report_error(st, SQUID_ERR_SYNTAX, fname, start_line,
                                        "'endif' does not accept arguments");
                        rc = SQUID_ERR_SYNTAX;
                        break;
                    }
                    if (if_depth == 0) {
                        sq_report_error(st, SQUID_ERR_COND_MISMATCH, fname, start_line,
                                        "unexpected 'endif' without matching 'if'");
                        rc = SQUID_ERR_COND_MISMATCH;
                        break;
                    }
                    if_depth--;

                    if (st->cb != NULL && st->cb->on_if_end != NULL) {
                        if (st->cb->on_if_end(st->user_ctx, file, start_line, cmt_cstr) != 0) {
                            sq_report_error(st, SQUID_ERR_ABORTED, fname, start_line, "aborted by callback");
                            rc = SQUID_ERR_ABORTED;
                        }
                    }
                    break;

                case SQ_KW_INCLUDE:
                    if (argc == 0) {
                        sq_report_error(st, SQUID_ERR_SYNTAX, fname, start_line,
                                        "'include' directive requires at least one file pattern");
                        rc = SQUID_ERR_SYNTAX;
                        break;
                    }
                    if (st->cb != NULL && st->cb->on_include != NULL) {
                        if (st->cb->on_include(st->user_ctx, file, start_line,
                                               (const sbuf * const *)args, argc, cmt_cstr) != 0) {
                            sq_report_error(st, SQUID_ERR_ABORTED, fname, start_line, "aborted by callback");
                            rc = SQUID_ERR_ABORTED;
                            break;
                        }
                    }

                    if ((st->options & SQUID_OPT_NO_INCLUDES) == 0) {
                        size_t a;
                        sbuf *resolved = sbuf_init(128);
                        if (resolved == NULL) {
                            sq_report_error(st, SQUID_ERR_NOMEM, fname, start_line, "out of memory");
                            rc = SQUID_ERR_NOMEM;
                            break;
                        }

                        for (a = 0; a < argc; a++) {
                            const char *pat = sbuf_cstr(args[a]);
                            char **matches = NULL;
                            size_t match_count = 0;
                            int grc;

                            sq_join_path(cur_dir, pat, resolved);
                            grc = sq_resolve_glob_files(sbuf_cstr(resolved), &matches, &match_count);
                            if (grc < 0) {
                                sq_report_error(st, SQUID_ERR_NOMEM, fname, start_line, "out of memory");
                                rc = SQUID_ERR_NOMEM;
                                break;
                            }
                            /* In Squid, a non-wildcard missing include is an error; empty globs are allowed */
                            if (match_count == 0 && !sq_has_wildcard(pat)) {
                                sq_report_error(st, SQUID_ERR_INCLUDE_MISSING, fname, start_line,
                                                sbuf_cstr(resolved));
                                rc = SQUID_ERR_INCLUDE_MISSING;
                                break;
                            }

                            {
                                size_t m;
                                size_t next_depth = (file != NULL) ? (file->include_depth + 1) : 1;
                                for (m = 0; m < match_count; m++) {
                                    rc = sq_sax_process_file(st, matches[m], NULL, next_depth);
                                    if (rc != SQUID_OK) {
                                        break;
                                    }
                                }
                            }
                            sq_free_path_list(matches, match_count);
                            if (rc != SQUID_OK) {
                                break;
                            }
                        }
                        sbuf_kill(resolved);
                    }
                    break;

                case SQ_KW_DIRECTIVE:
                default:
                    if (st->cb != NULL && st->cb->on_directive != NULL) {
                        if (st->cb->on_directive(st->user_ctx, file, start_line,
                                                 sbuf_cstr(dir_name),
                                                 (const sbuf * const *)args, argc, cmt_cstr) != 0) {
                            sq_report_error(st, SQUID_ERR_ABORTED, fname, start_line, "aborted by callback");
                            rc = SQUID_ERR_ABORTED;
                        }
                    }
                    break;
            }

            sbuf_kill(dir_name);
            sbuf_kill(inline_cmt);
            sq_free_sbuf_args(args, argc);

            if (rc != SQUID_OK) {
                break;
            }
        }
    }

    if (rc == SQUID_OK && if_depth > 0) {
        sq_report_error(st, SQUID_ERR_UNCLOSED, fname, line_no,
                        "unclosed 'if' conditional block at end of file");
        rc = SQUID_ERR_UNCLOSED;
    }

    g_dg_alloc.free_fn(else_seen_stack);
    sbuf_kill(line_sb);
    return rc;
}

int squid_sax_parse_str(const char *src, size_t len, const char *base_dir,
                        const squid_sax_callbacks *cb, void *user_ctx,
                        int options, squid_error *err)
{
    sq_parse_state st;
    squid_file fmeta;
    sbuf *path_sb;
    int rc;

    sq_clear_error(err);
    memset(&st, 0, sizeof(st));
    st.cb = cb;
    st.user_ctx = user_ctx;
    st.options = options;
    st.err = err;

    if (src == NULL) {
        sq_report_error(&st, SQUID_ERR_INVALID, NULL, 0, "NULL source buffer");
        return SQUID_ERR_INVALID;
    }

    path_sb = sbuf_from_cstr("<memory>");
    if (path_sb == NULL) {
        sq_report_error(&st, SQUID_ERR_NOMEM, "<memory>", 0, "out of memory");
        return SQUID_ERR_NOMEM;
    }

    memset(&fmeta, 0, sizeof(fmeta));
    fmeta.file_id = st.next_file_id++;
    fmeta.path = path_sb;
    fmeta.include_depth = 0;

    if (cb != NULL && cb->on_file_enter != NULL) {
        if (cb->on_file_enter(user_ctx, &fmeta) != 0) {
            sq_report_error(&st, SQUID_ERR_ABORTED, "<memory>", 0, "aborted by callback");
            sbuf_kill(path_sb);
            return SQUID_ERR_ABORTED;
        }
    }

    rc = sq_sax_parse_buffer(&st, &fmeta, src, len,
                             base_dir != NULL ? base_dir : ".");

    if (rc == SQUID_OK && cb != NULL && cb->on_file_exit != NULL) {
        if (cb->on_file_exit(user_ctx, &fmeta) != 0) {
            sq_report_error(&st, SQUID_ERR_ABORTED, "<memory>", 0, "aborted by callback");
            rc = SQUID_ERR_ABORTED;
        }
    }

    sbuf_kill(path_sb);
    sq_cleanup_parse_state(&st);
    return rc;
}

int squid_sax_parse_file(const char *filename, const wchar_t *wfilename,
                         const squid_sax_callbacks *cb, void *user_ctx,
                         int options, squid_error *err)
{
    sq_parse_state st;
    int rc;

    sq_clear_error(err);
    memset(&st, 0, sizeof(st));
    st.cb = cb;
    st.user_ctx = user_ctx;
    st.options = options;
    st.err = err;

    if (filename == NULL && wfilename == NULL) {
        sq_report_error(&st, SQUID_ERR_INVALID, NULL, 0, "NULL filename");
        return SQUID_ERR_INVALID;
    }

    rc = sq_sax_process_file(&st, filename, wfilename, 0);

    sq_cleanup_parse_state(&st);
    return rc;
}

/****************************************************************************
 * DOM + Index Builder (Implemented as a SAX Handler)
 ****************************************************************************/
typedef struct sq_dom_builder {
    squid_conf *conf;
    squid_node *curr_parent;
    squid_node *last_include;
    int oom;
} sq_dom_builder;

static int sq_dom_on_file_enter(void *ctx, const squid_file *fmeta)
{
    sq_dom_builder *b = (sq_dom_builder *)ctx;
    squid_file *reg = sq_register_file(b->conf, sbuf_cstr(fmeta->path), fmeta->include_depth);
    if (reg == NULL) {
        b->oom = 1;
        return -1;
    }

    if (fmeta->file_id == 0) {
        reg->file_root = squid_root(b->conf);
    } else if ((b->conf->options & SQUID_OPT_INCLUDE_FLATTEN) == 0 && b->last_include != NULL) {
        squid_node *fnode = sq_alloc_node(SQUID_INCLUDED_FILE);
        if (fnode == NULL) {
            b->oom = 1;
            return -1;
        }
        fnode->file_id = reg->file_id;
        fnode->raw_text = sbuf_clone(reg->path);
        if (fnode->raw_text == NULL) {
            squid_freenode(fnode);
            b->oom = 1;
            return -1;
        }
        
		if (dom_append_child(b->conf->tree, b->last_include, fnode) == NULL) {
			squid_freenode(fnode);
			b->oom = 1;
			return -1;
		}
		
        reg->file_root = fnode;
        b->curr_parent = fnode;
    }
    return 0;
}

static int sq_dom_on_file_exit(void *ctx, const squid_file *fmeta)
{
    sq_dom_builder *b = (sq_dom_builder *)ctx;

    if (fmeta->file_id > 0 && (b->conf->options & SQUID_OPT_INCLUDE_FLATTEN) == 0) {
        squid_file *reg = b->conf->files[fmeta->file_id];
        if (reg != NULL && reg->file_root != NULL) {
            squid_node *inc_node = (squid_node *)dom_parent(reg->file_root);
            if (inc_node != NULL) {
                b->last_include = inc_node;
                if (dom_parent(inc_node) != NULL) {
                    b->curr_parent = (squid_node *)dom_parent(inc_node);
                }
            }
        }
    }
    return 0;
}

static int sq_dom_attach_args(squid_node *node, const sbuf * const *args, size_t argc)
{
    size_t i;

    if (argc == 0 || args == NULL) {
        return 0;
    }
    node->args = (sbuf **)g_dg_alloc.calloc_fn(argc, sizeof(sbuf *));
    if (node->args == NULL) {
        return -1;
    }
    for (i = 0; i < argc; i++) {
        node->args[i] = sbuf_clone(args[i]);
        if (node->args[i] == NULL) {
            size_t j;
            for (j = 0; j < i; j++) {
                sbuf_kill(node->args[j]);
            }
            g_dg_alloc.free_fn(node->args);
            node->args = NULL;
            return -1;
        }
    }
    node->argc = argc;
    return 0;
}

static int sq_dom_attach_inline_cmt(squid_node *node, const char *inline_comment)
{
    if (inline_comment == NULL) {
        return 0;
    }
    node->inline_comment = sbuf_from_cstr(inline_comment);
    return (node->inline_comment != NULL) ? 0 : -1;
}

static int sq_dom_on_directive(void *ctx, const squid_file *fmeta, size_t line_no,
                               const char *name, const sbuf * const *args, size_t argc,
                               const char *inline_comment)
{
    sq_dom_builder *b = (sq_dom_builder *)ctx;
    squid_node *n = sq_alloc_node(SQUID_DIRECTIVE);

    if (n == NULL) {
        b->oom = 1;
        return -1;
    }
    n->name = sbuf_from_cstr(name);
    n->file_id = (fmeta != NULL) ? fmeta->file_id : 0;
    n->line_no = line_no;
    if (n->name == NULL ||
        sq_dom_attach_args(n, args, argc) != 0 ||
        sq_dom_attach_inline_cmt(n, inline_comment) != 0) {
        squid_freenode(n);
        b->oom = 1;
        return -1;
    }

	if (dom_append_child(b->conf->tree, b->curr_parent, n) == NULL) {
		squid_freenode(n);
		b->oom = 1;
		return -1;
	}

	
    sq_index_add(b->conf, n);
    return 0;
}

static int sq_dom_on_if_start(void *ctx, const squid_file *fmeta, size_t line_no,
                              const sbuf * const *args, size_t argc,
                              const char *inline_comment)
{
    sq_dom_builder *b = (sq_dom_builder *)ctx;
    squid_node *n = sq_alloc_node(SQUID_IF);

    if (n == NULL) {
        b->oom = 1;
        return -1;
    }
    n->name = sbuf_from_cstr("if");
    n->file_id = (fmeta != NULL) ? fmeta->file_id : 0;
    n->line_no = line_no;
    if (n->name == NULL ||
        sq_dom_attach_args(n, args, argc) != 0 ||
        sq_dom_attach_inline_cmt(n, inline_comment) != 0) {
        squid_freenode(n);
        b->oom = 1;
        return -1;
    }

	if (dom_append_child(b->conf->tree, b->curr_parent, n) == NULL) {
		squid_freenode(n);
		b->oom = 1;
		return -1;
	}
    sq_index_add(b->conf, n);
    b->curr_parent = n;
    return 0;
}

static int sq_dom_on_else(void *ctx, const squid_file *fmeta, size_t line_no,
                          const char *inline_comment)
{
    sq_dom_builder *b = (sq_dom_builder *)ctx;
    squid_node *n = sq_alloc_node(SQUID_ELSE);

    if (n == NULL) {
        b->oom = 1;
        return -1;
    }
    n->name = sbuf_from_cstr("else");
    n->file_id = (fmeta != NULL) ? fmeta->file_id : 0;
    n->line_no = line_no;
    if (n->name == NULL || sq_dom_attach_inline_cmt(n, inline_comment) != 0) {
        squid_freenode(n);
        b->oom = 1;
        return -1;
    }

	if (dom_append_child(b->conf->tree, b->curr_parent, n) == NULL) {
		squid_freenode(n);
		b->oom = 1;
		return -1;
	}

    b->curr_parent = n;
    return 0;
}

static int sq_dom_on_if_end(void *ctx, const squid_file *fmeta, size_t line_no,
                            const char *inline_comment)
{
    sq_dom_builder *b = (sq_dom_builder *)ctx;
    (void)fmeta;
    (void)line_no;
    (void)inline_comment;

    if (b->curr_parent != NULL && b->curr_parent->type == SQUID_ELSE) {
        if (dom_parent(b->curr_parent) != NULL) {
            b->curr_parent = (squid_node *)dom_parent(b->curr_parent);
        }
    }
    if (b->curr_parent != NULL && dom_parent(b->curr_parent) != NULL) {
        b->curr_parent = (squid_node *)dom_parent(b->curr_parent);
    }
    return 0;
}

static int sq_dom_on_include(void *ctx, const squid_file *fmeta, size_t line_no,
                             const sbuf * const *patterns, size_t pattern_count,
                             const char *inline_comment)
{
    sq_dom_builder *b = (sq_dom_builder *)ctx;
    squid_node *n = sq_alloc_node(SQUID_INCLUDE);

    if (n == NULL) {
        b->oom = 1;
        return -1;
    }
    n->name = sbuf_from_cstr("include");
    n->file_id = (fmeta != NULL) ? fmeta->file_id : 0;
    n->line_no = line_no;
    if (n->name == NULL ||
        sq_dom_attach_args(n, patterns, pattern_count) != 0 ||
        sq_dom_attach_inline_cmt(n, inline_comment) != 0) {
        squid_freenode(n);
        b->oom = 1;
        return -1;
    }

	if (dom_append_child(b->conf->tree, b->curr_parent, n) == NULL) {
		squid_freenode(n);
		b->oom = 1;
		return -1;
	}
    sq_index_add(b->conf, n);
    b->last_include = n;
    return 0;
}

static int sq_dom_on_comment(void *ctx, const squid_file *fmeta, size_t line_no,
                             const char *text)
{
    sq_dom_builder *b = (sq_dom_builder *)ctx;
    squid_node *n;

    if ((b->conf->options & SQUID_OPT_STRIP_COMMENTS) != 0) {
        return 0;
    }
    n = squid_new_comment(text);
    if (n == NULL) {
        b->oom = 1;
        return -1;
    }
    n->file_id = (fmeta != NULL) ? fmeta->file_id : 0;
    n->line_no = line_no;

	if (dom_append_child(b->conf->tree, b->curr_parent, n) == NULL) {
		squid_freenode(n);
		b->oom = 1;
		return -1;
	}

    return 0;
}

static int sq_dom_on_blank(void *ctx, const squid_file *fmeta, size_t line_no)
{
    sq_dom_builder *b = (sq_dom_builder *)ctx;
    squid_node *n;

    if ((b->conf->options & SQUID_OPT_STRIP_COMMENTS) != 0) {
        return 0;
    }
    n = squid_new_blank();
    if (n == NULL) {
        b->oom = 1;
        return -1;
    }
    n->file_id = (fmeta != NULL) ? fmeta->file_id : 0;
    n->line_no = line_no;
	if (dom_append_child(b->conf->tree, b->curr_parent, n) == NULL) {
		squid_freenode(n);
		b->oom = 1;
		return -1;
	}
    return 0;
}

static squid_conf *sq_conf_create(int options)
{
    squid_conf *conf = (squid_conf *)g_dg_alloc.calloc_fn(1, sizeof(squid_conf));
    squid_node *root;

    if (conf == NULL) {
        return NULL;
    }
    conf->options = options;
    conf->tree = dom_init();
    conf->index = htab_init(64, sq_ci_hash, sq_ci_cmp);
    root = sq_alloc_node(SQUID_ROOT);

    if (conf->tree == NULL || conf->index == NULL || root == NULL) {
        if (root != NULL) {
            squid_freenode(root);
        }
        squid_kill(conf);
        return NULL;
    }
    dom_set_root(conf->tree, root);
    return conf;
}

static void sq_fill_dom_callbacks(squid_sax_callbacks *cb)
{
    memset(cb, 0, sizeof(*cb));
    cb->on_file_enter = sq_dom_on_file_enter;
    cb->on_file_exit = sq_dom_on_file_exit;
    cb->on_directive = sq_dom_on_directive;
    cb->on_if_start = sq_dom_on_if_start;
    cb->on_else = sq_dom_on_else;
    cb->on_if_end = sq_dom_on_if_end;
    cb->on_include = sq_dom_on_include;
    cb->on_comment = sq_dom_on_comment;
    cb->on_blank = sq_dom_on_blank;
}

squid_conf *squid_parse_str(const char *src, size_t len, const char *base_dir,
                            int options, squid_error *err)
{
    squid_conf *conf;
    sq_dom_builder builder;
    squid_sax_callbacks cb;
    int rc;

    sq_clear_error(err);
    conf = sq_conf_create(options);
    if (conf == NULL) {
        sq_set_error(err, SQUID_ERR_NOMEM, NULL, 0, "out of memory");
        return NULL;
    }
    memset(&builder, 0, sizeof(builder));
    builder.conf = conf;
    builder.curr_parent = squid_root(conf);
    sq_fill_dom_callbacks(&cb);

    rc = squid_sax_parse_str(src, len, base_dir, &cb, &builder, options, err);
    if (rc != SQUID_OK) {
        if (builder.oom) {
            sq_set_error(err, SQUID_ERR_NOMEM, NULL, 0, "out of memory while building DOM");
        }
        squid_kill(conf);
        return NULL;
    }
    return conf;
}

squid_conf *squid_parse_file(const char *filename, const wchar_t *wfilename,
                             int options, squid_error *err)
{
    squid_conf *conf;
    sq_dom_builder builder;
    squid_sax_callbacks cb;
    int rc;

    sq_clear_error(err);
    conf = sq_conf_create(options);
    if (conf == NULL) {
        sq_set_error(err, SQUID_ERR_NOMEM, NULL, 0, "out of memory");
        return NULL;
    }
    memset(&builder, 0, sizeof(builder));
    builder.conf = conf;
    builder.curr_parent = squid_root(conf);
    sq_fill_dom_callbacks(&cb);

    rc = squid_sax_parse_file(filename, wfilename, &cb, &builder, options, err);
    if (rc != SQUID_OK) {
        if (builder.oom) {
            sq_set_error(err, SQUID_ERR_NOMEM, NULL, 0, "out of memory while building DOM");
        }
        squid_kill(conf);
        return NULL;
    }
    return conf;
}

/****************************************************************************
 * Query, ACL Walkers, Provenance, and Mutation Helpers
 ****************************************************************************/
squid_node *squid_root(const squid_conf *conf)
{
    if (conf == NULL || conf->tree == NULL) {
        return NULL;
    }
    return (squid_node *)dom_root(conf->tree);
}

squid_node *squid_find_first(const squid_conf *conf, const char *name)
{
    if (conf == NULL || conf->index == NULL || name == NULL) {
        return NULL;
    }
    return (squid_node *)htab_search(conf->index, name);
}

squid_node *squid_next_match(const squid_node *node)
{
    if (node == NULL) {
        return NULL;
    }
    return node->next_same;
}

squid_node *squid_find_acl(const squid_conf *conf, const char *acl_name)
{
    squid_node *cur;

    if (conf == NULL || acl_name == NULL) {
        return NULL;
    }
    for (cur = squid_find_first(conf, "acl"); cur != NULL; cur = cur->next_same) {
        if (cur->argc >= 1 && strcmp(sbuf_cstr(cur->args[0]), acl_name) == 0) {
            return cur;
        }
    }
    return NULL;
}

squid_node *squid_next_acl(const squid_node *acl_node)
{
    const char *target;
    squid_node *cur;

    if (acl_node == NULL || acl_node->argc < 1) {
        return NULL;
    }
    target = sbuf_cstr(acl_node->args[0]);
    for (cur = acl_node->next_same; cur != NULL; cur = cur->next_same) {
        if (cur->argc >= 1 && strcmp(sbuf_cstr(cur->args[0]), target) == 0) {
            return cur;
        }
    }
    return NULL;
}

const squid_file *squid_node_file(const squid_conf *conf, const squid_node *node)
{
    if (conf == NULL || node == NULL || node->file_id >= conf->file_count) {
        return NULL;
    }
    return conf->files[node->file_id];
}

const char *squid_get_arg(const squid_node *node, size_t idx)
{
    if (node == NULL || idx >= node->argc || node->args[idx] == NULL) {
        return NULL;
    }
    return sbuf_cstr(node->args[idx]);
}

static void sq_mark_dirty(squid_conf *conf, size_t file_id)
{
    if (conf != NULL && file_id < conf->file_count && conf->files[file_id] != NULL) {
        conf->files[file_id]->dirty = 1;
    }
}

typedef struct sq_attach_ctx {
    squid_conf *conf;
    size_t file_id;
} sq_attach_ctx;

static int sq_index_subtree_visit(void *ptr, void *user_ctx)
{
    squid_node *n = (squid_node *)ptr;
    sq_attach_ctx *actx = (sq_attach_ctx *)user_ctx;
    n->file_id = actx->file_id;
    sq_index_add(actx->conf, n);
    return 0;
}

int squid_append_node(squid_conf *conf, squid_node *parent, squid_node *child)
{
    sq_attach_ctx actx;

    if (conf == NULL || parent == NULL || child == NULL) {
        return SQUID_ERR_INVALID;
    }
    if (dom_append_child(conf->tree, parent, child) == NULL) {
		squid_freenode(child);
		/*b->oom = 1;
		return -1;*/
        return SQUID_ERR_INVALID;
    }
    actx.conf = conf;
    actx.file_id = parent->file_id;
    dom_traverse(child, DOM_TRAVERSE_PRE, sq_index_subtree_visit, &actx);
    sq_mark_dirty(conf, parent->file_id);
    return SQUID_OK;
}

int squid_set_directive_args(squid_conf *conf, squid_node *node,
                             const char **argv, size_t argc)
{
    squid_node staging;
    size_t i;

    if (conf == NULL || node == NULL) {
        return SQUID_ERR_INVALID;
    }
    if (node->type != SQUID_DIRECTIVE &&
        node->type != SQUID_IF &&
        node->type != SQUID_INCLUDE) {
        return SQUID_ERR_INVALID;
    }

    memset(&staging, 0, sizeof(staging));
    if (sq_populate_args(&staging, argv, argc) != 0) {
        return SQUID_ERR_NOMEM;
    }

    if (node->args != NULL) {
        for (i = 0; i < node->argc; i++) {
            if (node->args[i] != NULL) {
                sbuf_kill(node->args[i]);
            }
        }
        g_dg_alloc.free_fn(node->args);
    }
    node->args = staging.args;
    node->argc = staging.argc;
    sq_mark_dirty(conf, node->file_id);
    return SQUID_OK;
}

int squid_set_inline_comment(squid_conf *conf, squid_node *node,
                             const char *comment)
{
    sbuf *new_cmt = NULL;

    if (conf == NULL || node == NULL) {
        return SQUID_ERR_INVALID;
    }
    if (comment != NULL) {
        new_cmt = sbuf_from_cstr(comment);
        if (new_cmt == NULL) {
            return SQUID_ERR_NOMEM;
        }
    }
    if (node->inline_comment != NULL) {
        sbuf_kill(node->inline_comment);
    }
    node->inline_comment = new_cmt;
    sq_mark_dirty(conf, node->file_id);
    return SQUID_OK;
}
/* old routine - recursive
int squid_remove_node(squid_conf *conf, squid_node *node)
{
    dom_iter it;
    squid_node *child;

    if (conf == NULL || node == NULL || node == squid_root(conf)) {
        return SQUID_ERR_INVALID;
    }
    if (!dom_is_ancestor(squid_root(conf), node)) {
        return SQUID_ERR_INVALID;
    }
    dom_iter_children(&it, node);
    while ((child = (squid_node *)dom_iter_next(&it)) != NULL) {
        squid_remove_node(conf, child);
    }
    sq_mark_dirty(conf, node->file_id);
    sq_index_remove(conf, node);
    if (dom_delete(conf->tree, node, squid_freenode) != 0) {
        return SQUID_ERR_INVALID;
    }
    return SQUID_OK;
} */

/*
 * new routine - iterative 
 */
int squid_remove_node(squid_conf *conf, squid_node *node)
{
    squid_node *curr;

    if (conf == NULL || node == NULL || node == squid_root(conf)) {
        return SQUID_ERR_INVALID;
    }
    if (!dom_is_ancestor(squid_root(conf), node)) {
        return SQUID_ERR_INVALID;
    }

    curr = node;
    while (curr != NULL) {
        squid_node *next;
        sq_mark_dirty(conf, curr->file_id);
        sq_index_remove(conf, curr);

        next = (squid_node *)dom_first_child(curr);
        if (next != NULL) {
            curr = next;
            continue;
        }
        while (curr != NULL && curr != node) {
            next = (squid_node *)dom_next_sibling(curr);
            if (next != NULL) {
                curr = next;
                break;
            }
            curr = (squid_node *)dom_parent(curr);
        }
        if (curr == node) {
            break;
        }
    }

    if (dom_delete(conf->tree, node, squid_freenode_cb, NULL) != 0) {
        return SQUID_ERR_INVALID;
    }
    return SQUID_OK;
}



/****************************************************************************
 * Serialization, Dirty-File Saving & Tree Dump
 ****************************************************************************/
static void sq_append_indent(sbuf *out, size_t depth)
{
    size_t i;
    for (i = 0; i < depth; i++) {
        sbuf_append_cstr(out, "    ");
    }
}

static void sq_append_arg_formatted(sbuf *out, const sbuf *arg)
{
    const char *s = sbuf_cstr(arg);
    size_t len = sbuf_len(arg);
    size_t i;
    int need_quote = (len == 0);

    for (i = 0; i < len; i++) {
        if (sq_is_space(s[i]) || s[i] == '"' || (i == 0 && s[i] == '#')) {
            need_quote = 1;
            break;
        }
    }
    if (!need_quote) {
        sbuf_append_sbuf(out, arg);
        return;
    }
    sbuf_append_char(out, '"');
    for (i = 0; i < len; i++) {
        if (s[i] == '"' || s[i] == '\\') {
            sbuf_append_char(out, '\\');
        }
        sbuf_append_char(out, s[i]);
    }
    sbuf_append_char(out, '"');
}

static void sq_append_inline_comment(sbuf *out, const squid_node *n)
{
    if (n->inline_comment != NULL) {
        sbuf_append_cstr(out, " # ");
        sbuf_append_sbuf(out, n->inline_comment);
    }
}

static int sq_serialize_children(const squid_node *parent, sbuf *out,
                                 size_t indent, int expand_includes);

static int sq_serialize_node(const squid_node *node, sbuf *out,
                             size_t indent, int expand_includes)
{
    size_t i;

    switch (node->type) {
        case SQUID_BLANK:
            sbuf_append_char(out, '\n');
            break;

        case SQUID_COMMENT:
            sq_append_indent(out, indent);
            sbuf_append_cstr(out, "# ");
            if (node->raw_text != NULL) {
                sbuf_append_sbuf(out, node->raw_text);
            }
            sbuf_append_char(out, '\n');
            break;

        case SQUID_DIRECTIVE:
            sq_append_indent(out, indent);
            sbuf_append_sbuf(out, node->name);
            for (i = 0; i < node->argc; i++) {
                sbuf_append_char(out, ' ');
                sq_append_arg_formatted(out, node->args[i]);
            }
            sq_append_inline_comment(out, node);
            sbuf_append_char(out, '\n');
            break;

        case SQUID_IF:
            sq_append_indent(out, indent);
            sbuf_append_cstr(out, "if");
            for (i = 0; i < node->argc; i++) {
                sbuf_append_char(out, ' ');
                sq_append_arg_formatted(out, node->args[i]);
            }
            sq_append_inline_comment(out, node);
            sbuf_append_char(out, '\n');

            {
                dom_iter sub_it;
                squid_node *sub;
                squid_node *else_node = NULL;

                dom_iter_children(&sub_it, node);
                while ((sub = (squid_node *)dom_iter_next(&sub_it)) != NULL) {
                    if (sub->type == SQUID_ELSE) {
                        else_node = sub;
                    } else {
                        sq_serialize_node(sub, out, indent + 1, expand_includes);
                    }
                }

                if (else_node != NULL) {
                    sq_append_indent(out, indent);
                    sbuf_append_cstr(out, "else");
                    sq_append_inline_comment(out, else_node);
                    sbuf_append_char(out, '\n');
                    sq_serialize_children(else_node, out, indent + 1, expand_includes);
                }
            }

            sq_append_indent(out, indent);
            sbuf_append_cstr(out, "endif\n");
            break;

        case SQUID_INCLUDE:
            if (expand_includes && dom_first_child(node) != NULL) {
                sq_serialize_children(node, out, indent, expand_includes);
            } else {
                sq_append_indent(out, indent);
                sbuf_append_cstr(out, "include");
                for (i = 0; i < node->argc; i++) {
                    sbuf_append_char(out, ' ');
                    sq_append_arg_formatted(out, node->args[i]);
                }
                sq_append_inline_comment(out, node);
                sbuf_append_char(out, '\n');
            }
            break;

        case SQUID_INCLUDED_FILE:
        case SQUID_ROOT:
            sq_serialize_children(node, out, indent, expand_includes);
            break;

        case SQUID_ELSE:
        default:
            break;
    }
    return SQUID_OK;
}

static int sq_serialize_children(const squid_node *parent, sbuf *out,
                                 size_t indent, int expand_includes)
{
    dom_iter it;
    squid_node *child;

    dom_iter_children(&it, parent);
    while ((child = (squid_node *)dom_iter_next(&it)) != NULL) {
        sq_serialize_node(child, out, indent, expand_includes);
    }
    return SQUID_OK;
}

int squid_to_sbuf(const squid_conf *conf, const squid_node *subtree,
                  sbuf *out, int expand_includes)
{
    const squid_node *target;

    if (conf == NULL || out == NULL) {
        return SQUID_ERR_INVALID;
    }
    target = (subtree != NULL) ? subtree : squid_root(conf);
    if (target == NULL) {
        return SQUID_ERR_INVALID;
    }
    return sq_serialize_children(target, out, 0, expand_includes);
}

int squid_save_file(const squid_conf *conf, const char *filename,
                    const wchar_t *wfilename, int expand_includes)
{
    FILE *fp;
    sbuf *buf;
    size_t written;
    int rc;

    if (conf == NULL || (filename == NULL && wfilename == NULL)) {
        return SQUID_ERR_INVALID;
    }
    buf = sbuf_init(512);
    if (buf == NULL) {
        return SQUID_ERR_NOMEM;
    }
    rc = squid_to_sbuf(conf, squid_root(conf), buf, expand_includes);
    if (rc != SQUID_OK) {
        sbuf_kill(buf);
        return rc;
    }

    fp = sq_fopen(filename, wfilename, "wb");
    if (fp == NULL) {
        sbuf_kill(buf);
        return SQUID_ERR_IO;
    }
    written = fwrite(sbuf_cstr(buf), 1, sbuf_len(buf), fp);
    fclose(fp);
    sbuf_kill(buf);
    return (written == sbuf_len(buf)) ? SQUID_OK : SQUID_ERR_IO;
}

int squid_save_dirty(squid_conf *conf)
{
    size_t i;

    if (conf == NULL) {
        return SQUID_ERR_INVALID;
    }
    if ((conf->options & SQUID_OPT_INCLUDE_FLATTEN) != 0) {
        return SQUID_ERR_INVALID;
    }

    for (i = 0; i < conf->file_count; i++) {
        squid_file *f = conf->files[i];
        const char *path_str;
        sbuf *buf;
        FILE *fp;
        size_t written;

        if (f == NULL || !f->dirty || f->file_root == NULL) {
            continue;
        }
        path_str = sbuf_cstr(f->path);
        if (strcmp(path_str, "<memory>") == 0 || strcmp(path_str, "<wide-path>") == 0) {
            return SQUID_ERR_INVALID;
        }
        buf = sbuf_init(256);
        if (buf == NULL) {
            return SQUID_ERR_NOMEM;
        }
        sq_serialize_children(f->file_root, buf, 0, 0);
        fp = fopen(path_str, "wb");
        if (fp == NULL) {
            sbuf_kill(buf);
            return SQUID_ERR_IO;
        }
        written = fwrite(sbuf_cstr(buf), 1, sbuf_len(buf), fp);
        fclose(fp);
        if (written != sbuf_len(buf)) {
            sbuf_kill(buf);
            return SQUID_ERR_IO;
        }
        sbuf_kill(buf);
        f->dirty = 0;
    }
    return SQUID_OK;
}

static void sq_dump_print_node(FILE *fp, const void *ptr, void *user_ctx)
{
    const squid_node *n = (const squid_node *)ptr;
    size_t i;

    (void)user_ctx;

    switch (n->type) {
        case SQUID_ROOT:
            fprintf(fp, "[ROOT]");
            break;
        case SQUID_DIRECTIVE:
            fprintf(fp, "%s", sbuf_cstr(n->name));
            for (i = 0; i < n->argc; i++) {
                fprintf(fp, " %s", sbuf_cstr(n->args[i]));
            }
            if (n->inline_comment != NULL) {
                fprintf(fp, "  # %s", sbuf_cstr(n->inline_comment));
            }
            fprintf(fp, "  (file#%lu:%lu)",
                    (unsigned long)n->file_id, (unsigned long)n->line_no);
            break;
        case SQUID_IF:
            fprintf(fp, "if");
            for (i = 0; i < n->argc; i++) {
                fprintf(fp, " %s", sbuf_cstr(n->args[i]));
            }
            fprintf(fp, "  (file#%lu:%lu)",
                    (unsigned long)n->file_id, (unsigned long)n->line_no);
            break;
        case SQUID_ELSE:
            fprintf(fp, "else  (file#%lu:%lu)",
                    (unsigned long)n->file_id, (unsigned long)n->line_no);
            break;
        case SQUID_INCLUDE:
            fprintf(fp, "include");
            for (i = 0; i < n->argc; i++) {
                fprintf(fp, " \"%s\"", sbuf_cstr(n->args[i]));
            }
            fprintf(fp, "  (file#%lu:%lu)",
                    (unsigned long)n->file_id, (unsigned long)n->line_no);
            break;
        case SQUID_INCLUDED_FILE:
            fprintf(fp, "[FILE#%lu: %s]",
                    (unsigned long)n->file_id,
                    n->raw_text != NULL ? sbuf_cstr(n->raw_text) : "");
            break;
        case SQUID_COMMENT:
            fprintf(fp, "# %s", n->raw_text != NULL ? sbuf_cstr(n->raw_text) : "");
            break;
        case SQUID_BLANK:
            fprintf(fp, "(blank)");
            break;
        default:
            fprintf(fp, "(unknown)");
            break;
    }
}

void squid_dump_tree(const squid_conf *conf, FILE *fp)
{
    if (conf != NULL && conf->tree != NULL && fp != NULL) {
        dom_dump(conf->tree, fp, sq_dump_print_node, NULL);
    }
}