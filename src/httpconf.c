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
 * @file httpconf.c
 * @brief Recursive, comment-aware Apache httpd.conf SAX and DOM parser implementation.
 *
 * Strictly compliant with ANSI C (C89/C90).
 */

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200112L
#endif

#include "libdglib.h"
#include "httpconf.h"

#if defined(_WIN32) || defined(_WIN64)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <dirent.h>
#include <sys/stat.h>
#endif

/** @brief Hard recursion ceiling for nested @c Include / @c IncludeOptional files. */
#define HTTPD_MAX_INCLUDE_DEPTH 64

/****************************************************************************
 * C89 String, Path, Wildcard & File Helpers
 ****************************************************************************/
static int hc_is_space(char c)
{
    return (c == ' ' || c == '\t' || c == '\r' || c == '\n' || c == '\v' || c == '\f');
}

static int hc_stricmp(const char *a, const char *b)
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

static char *hc_strdup(const char *s)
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

static void hc_set_error(httpd_error *err, int code, const char *file,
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

static FILE *hc_fopen(const char *filename, const wchar_t *wfilename, const char *mode)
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

static int hc_is_directory(const char *filename, const wchar_t *wfilename)
{
#if defined(_WIN32) || defined(_WIN64)
    if (filename != NULL) {
        DWORD attrs = GetFileAttributesA(filename);
        return (attrs != INVALID_FILE_ATTRIBUTES &&
                (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
    }
    if (wfilename != NULL) {
        DWORD attrs = GetFileAttributesW(wfilename);
        return (attrs != INVALID_FILE_ATTRIBUTES &&
                (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0);
    }
    return 0;
#else
    struct stat st;
    (void)wfilename;
    if (filename != NULL && stat(filename, &st) == 0) {
        return S_ISDIR(st.st_mode) ? 1 : 0;
    }
    return 0;
#endif
}

static int hc_is_abs_path(const char *p)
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

static void hc_extract_dir(const char *filepath, sbuf *out_dir)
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
    } else if (last == filepath + 2 &&
               isalpha((unsigned char)filepath[0]) &&
               filepath[1] == ':') {
        /* Preserve drive root separator (e.g. "C:\") instead of drive-relative "C:" */
        sbuf_append_mem(out_dir, filepath, 3);
    } else {
        sbuf_append_mem(out_dir, filepath, (size_t)(last - filepath));
    }
}

static void hc_join_path(const char *base, const char *rel, sbuf *out)
{
    size_t blen;

    sbuf_clear(out);
    if (rel == NULL || rel[0] == '\0') {
        if (base != NULL) {
            sbuf_append_cstr(out, base);
        }
        return;
    }
    if (hc_is_abs_path(rel) || base == NULL || base[0] == '\0' || strcmp(base, ".") == 0) {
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

/*
 * Normalize a path string for active-include cycle detection:
 * strips redundant leading "./" segments and collapses repeated slashes.
 */
static char *hc_normalize_path(const char *path)
{
    size_t len;
    char *norm;
    size_t r;
    size_t w;

    if (path == NULL) {
        return NULL;
    }
    while (path[0] == '.' && (path[1] == '/' || path[1] == '\\')) {
        path += 2;
        while (*path == '/' || *path == '\\') {
            path++;
        }
    }
    if (*path == '\0') {
        return hc_strdup(".");
    }

    len = strlen(path);
    norm = (char *)g_dg_alloc.malloc_fn(len + 1);
    if (norm == NULL) {
        return NULL;
    }

    w = 0;
    for (r = 0; r < len; r++) {
        char ch = path[r];
#if defined(_WIN32) || defined(_WIN64)
        if (ch == '\\') {
            ch = '/';
        }
#endif
        if (ch == '/' && w > 0 && norm[w - 1] == '/') {
            continue;
        }
        norm[w++] = ch;
    }
    if (w > 1 && norm[w - 1] == '/') {
        w--;
    }
    norm[w] = '\0';
    return norm;
}

static int hc_has_wildcard(const char *s)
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

static int hc_glob_match(const char *pat, const char *str)
{
    const char *star = NULL;
    const char *ss = NULL;

    if (pat == NULL || str == NULL) {
        return 0;
    }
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

static int hc_cmp_strptr(const void *a, const void *b)
{
    const char *sa = *(const char * const *)a;
    const char *sb = *(const char * const *)b;
    return strcmp(sa, sb);
}

static void hc_free_path_list(char **list, size_t count)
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

/*
 * Resolves a concrete or wildcard path into a lexically sorted list of files.
 * Returns 0 on success (with *out_count set), or -1 on allocation error.
 */
static int hc_resolve_glob_files(const char *pattern, char ***out_paths, size_t *out_count)
{
    char **list;
    size_t count;
    size_t cap;

    *out_paths = NULL;
    *out_count = 0;
    list = NULL;
    count = 0;
    cap = 0;

    if (pattern == NULL || pattern[0] == '\0') {
        return 0;
    }

    if (!hc_has_wildcard(pattern)) {
#if defined(_WIN32) || defined(_WIN64)
        DWORD attrs = GetFileAttributesA(pattern);
        if (attrs == INVALID_FILE_ATTRIBUTES) {
            return 0;
        }
        if ((attrs & FILE_ATTRIBUTE_DIRECTORY) != 0) {
            sbuf *dir_pat = sbuf_init(64);
            int rc;
            if (dir_pat == NULL) {
                return -1;
            }
            hc_join_path(pattern, "*", dir_pat);
            rc = hc_resolve_glob_files(sbuf_cstr(dir_pat), out_paths, out_count);
            sbuf_kill(dir_pat);
            return rc;
        }
#else
        struct stat st;
        if (stat(pattern, &st) != 0) {
            return 0;
        }
        if (S_ISDIR(st.st_mode)) {
            sbuf *dir_pat = sbuf_init(64);
            int rc;
            if (dir_pat == NULL) {
                return -1;
            }
            hc_join_path(pattern, "*", dir_pat);
            rc = hc_resolve_glob_files(sbuf_cstr(dir_pat), out_paths, out_count);
            sbuf_kill(dir_pat);
            return rc;
        }
#endif
        list = (char **)g_dg_alloc.malloc_fn(sizeof(char *));
        if (list == NULL) {
            return -1;
        }
        list[0] = hc_strdup(pattern);
        if (list[0] == NULL) {
            g_dg_alloc.free_fn(list);
            return -1;
        }
        *out_paths = list;
        *out_count = 1;
        return 0;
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
            } else if (sep == pattern + 2 &&
                       isalpha((unsigned char)pattern[0]) &&
                       pattern[1] == ':') {
                sbuf_append_mem(dir_sb, pattern, 3);
            } else {
                sbuf_append_mem(dir_sb, pattern, (size_t)(sep - pattern));
            }
            file_pat = sep + 1;
        }

#if defined(_WIN32) || defined(_WIN64)
        {
            WIN32_FIND_DATAA ffd;
            HANDLE hFind;
            sbuf *search_sb = sbuf_init(64);
            if (search_sb == NULL) {
                sbuf_kill(dir_sb);
                sbuf_kill(full_sb);
                return -1;
            }
            hc_join_path(sbuf_cstr(dir_sb), "*", search_sb);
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
                    if (hc_glob_match(file_pat, ffd.cFileName)) {
                        hc_join_path(sbuf_cstr(dir_sb), ffd.cFileName, full_sb);
                        if (count == cap) {
                            size_t ncap = (cap > 0) ? (cap * 2) : 8;
                            char **nl = (char **)g_dg_alloc.realloc_fn(list, ncap * sizeof(char *));
                            if (nl == NULL) {
                                FindClose(hFind);
                                hc_free_path_list(list, count);
                                sbuf_kill(dir_sb);
                                sbuf_kill(full_sb);
                                return -1;
                            }
                            list = nl;
                            cap = ncap;
                        }
                        list[count] = hc_strdup(sbuf_cstr(full_sb));
                        if (list[count] == NULL) {
                            FindClose(hFind);
                            hc_free_path_list(list, count);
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
                    if (!hc_glob_match(file_pat, ent->d_name)) {
                        continue;
                    }
                    hc_join_path(sbuf_cstr(dir_sb), ent->d_name, full_sb);
                    if (stat(sbuf_cstr(full_sb), &st) == 0 && !S_ISDIR(st.st_mode)) {
                        if (count == cap) {
                            size_t ncap = (cap > 0) ? (cap * 2) : 8;
                            char **nl = (char **)g_dg_alloc.realloc_fn(list, ncap * sizeof(char *));
                            if (nl == NULL) {
                                closedir(dp);
                                hc_free_path_list(list, count);
                                sbuf_kill(dir_sb);
                                sbuf_kill(full_sb);
                                return -1;
                            }
                            list = nl;
                            cap = ncap;
                        }
                        list[count] = hc_strdup(sbuf_cstr(full_sb));
                        if (list[count] == NULL) {
                            closedir(dp);
                            hc_free_path_list(list, count);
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
        qsort(list, count, sizeof(char *), hc_cmp_strptr);
    }
    *out_paths = list;
    *out_count = count;
    return 0;
}

/****************************************************************************
 * Secondary Hash Table Index Helpers (htab)
 ****************************************************************************/
static size_t hc_ci_hash(const void *key, void *user_ctx)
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

static int hc_ci_cmp(const void *a, const void *b, void *user_ctx)
{
    (void)user_ctx;
    return hc_stricmp((const char *)a, (const char *)b);
}

static void hc_index_add(httpd_conf *conf, httpd_node *node)
{
    httpd_node *head;
    httpd_node *tail;

    if (conf == NULL || conf->index == NULL || node == NULL || node->name == NULL) {
        return;
    }
    if (node->type != HTTPD_DIRECTIVE &&
        node->type != HTTPD_SECTION &&
        node->type != HTTPD_INCLUDE) {
        return;
    }

    node->next_same = NULL;
    head = (httpd_node *)htab_search(conf->index, sbuf_cstr(node->name));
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

static void hc_index_remove(httpd_conf *conf, httpd_node *node)
{
    httpd_node *head;
    httpd_node *prev;
    httpd_node *curr;

    if (conf == NULL || conf->index == NULL || node == NULL || node->name == NULL) {
        return;
    }
    head = (httpd_node *)htab_search(conf->index, sbuf_cstr(node->name));
    if (head == NULL) {
        return;
    }
    if (head == node) {
        httpd_node *next_head = node->next_same;
        /*
         * Delete the old entry first so htab does not retain node->name
         * as the bucket's key pointer after node is freed.
         */
        htab_delete(conf->index, sbuf_cstr(node->name), NULL);
        if (next_head != NULL) {
            htab_insert(conf->index, (void *)sbuf_cstr(next_head->name),
                        next_head, NULL);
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
static httpd_node *hc_alloc_node(httpd_node_type type)
{
    httpd_node *n = (httpd_node *)dom_newnode(sizeof(httpd_node));
    if (n != NULL) {
        memset(n, 0, sizeof(*n));
        n->type = type;
    }
    return n;
}

static int hc_populate_args(httpd_node *n, const char **argv, size_t argc)
{
    size_t i;

    if (argc == 0) {
        n->args = NULL;
        n->argc = 0;
        return 0;
    }
    if (argv == NULL) {
        return -1;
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

/**
 * @brief Allocate a detached @c HTTPD_DIRECTIVE node with the given name and arguments.
 *
 * @param name Directive name (must be non-NULL and non-empty).
 * @param argv Array of @p argc argument C strings (may be NULL if @p argc == 0).
 * @param argc Number of arguments in @p argv.
 * @return Newly allocated @c httpd_node, or NULL on invalid input or OOM.
 */
httpd_node *httpd_new_directive(const char *name, const char **argv, size_t argc)
{
    httpd_node *n;

    if (name == NULL || name[0] == '\0' || (argc > 0 && argv == NULL)) {
        return NULL;
    }
    n = hc_alloc_node(HTTPD_DIRECTIVE);
    if (n == NULL) {
        return NULL;
    }
    n->name = sbuf_from_cstr(name);
    if (n->name == NULL || hc_populate_args(n, argv, argc) != 0) {
        httpd_freenode(n);
        return NULL;
    }
    return n;
}

/**
 * @brief Allocate a detached @c HTTPD_SECTION container node with the given name and arguments.
 *
 * @param name Section tag name (must be non-NULL and non-empty).
 * @param argv Array of @p argc header argument C strings (may be NULL if @p argc == 0).
 * @param argc Number of arguments in @p argv.
 * @return Newly allocated @c httpd_node, or NULL on invalid input or OOM.
 */
httpd_node *httpd_new_section(const char *name, const char **argv, size_t argc)
{
    httpd_node *n;

    if (name == NULL || name[0] == '\0' || (argc > 0 && argv == NULL)) {
        return NULL;
    }
    n = hc_alloc_node(HTTPD_SECTION);
    if (n == NULL) {
        return NULL;
    }
    n->name = sbuf_from_cstr(name);
    if (n->name == NULL || hc_populate_args(n, argv, argc) != 0) {
        httpd_freenode(n);
        return NULL;
    }
    return n;
}

/**
 * @brief Allocate a detached @c HTTPD_COMMENT node.
 *
 * @param text Comment text excluding the leading @c '#' prefix (NULL is treated as empty).
 * @return Newly allocated @c httpd_node, or NULL on OOM.
 */
httpd_node *httpd_new_comment(const char *text)
{
    httpd_node *n = hc_alloc_node(HTTPD_COMMENT);
    if (n == NULL) {
        return NULL;
    }
    n->raw_text = sbuf_from_cstr(text != NULL ? text : "");
    if (n->raw_text == NULL) {
        httpd_freenode(n);
        return NULL;
    }
    return n;
}

/**
 * @brief Allocate a detached @c HTTPD_BLANK line node.
 *
 * @return Newly allocated @c httpd_node, or NULL on OOM.
 */
httpd_node *httpd_new_blank(void)
{
    return hc_alloc_node(HTTPD_BLANK);
}

/**
 * @brief Free a detached @c httpd_node and all of its owned strings.
 *
 * @param ptr Pointer to an @c httpd_node (NULL-safe).
 */
void httpd_freenode(void *ptr)
{
    httpd_node *n = (httpd_node *)ptr;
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
    dom_freenode(n);
}

void httpd_freenode_cb(void *ptr, void *user_ctx)
{
    (void)user_ctx;
    httpd_freenode(ptr);
}

static httpd_file *hc_register_file(httpd_conf *conf, const char *path, size_t depth)
{
    httpd_file *f;

    if (conf->file_count == conf->file_cap) {
        size_t ncap = (conf->file_cap > 0) ? (conf->file_cap * 2) : 8;
        httpd_file **nf = (httpd_file **)g_dg_alloc.realloc_fn(conf->files, ncap * sizeof(httpd_file *));
        if (nf == NULL) {
            return NULL;
        }
        conf->files = nf;
        conf->file_cap = ncap;
    }
    f = (httpd_file *)g_dg_alloc.calloc_fn(1, sizeof(httpd_file));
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

/**
 * @brief Destroy a configuration handle, freeing its DOM tree, hash index, and file records.
 *
 * @param conf Configuration handle to destroy (NULL-safe).
 */
void httpd_kill(httpd_conf *conf)
{
    size_t i;

    if (conf == NULL) {
        return;
    }
    if (conf->index != NULL) {
        htab_kill(conf->index, NULL, NULL, NULL);
    }
    if (conf->tree != NULL) {
        dom_kill(conf->tree, httpd_freenode_cb, NULL);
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
    if (conf->server_root != NULL) {
        sbuf_kill(conf->server_root);
    }
    g_dg_alloc.free_fn(conf);
}

/****************************************************************************
 * Argument Tokenizer
 ****************************************************************************/
static void hc_free_sbuf_args(sbuf **args, size_t argc)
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

static int hc_tokenize_args(const char **pp, int stop_at_close_angle,
                            sbuf ***out_args, size_t *out_argc)
{
    const char *p = *pp;
    sbuf **list = NULL;
    size_t count = 0;
    size_t cap = 0;

    *out_args = NULL;
    *out_argc = 0;

    while (*p != '\0') {
        sbuf *tok;
        char quote = 0;

        while (*p != '\0' && hc_is_space(*p)) {
            p++;
        }
        if (*p == '\0') {
            break;
        }
        if (stop_at_close_angle && *p == '>') {
            break;
        }

        tok = sbuf_init(32);
        if (tok == NULL) {
            hc_free_sbuf_args(list, count);
            *pp = p;
            return HTTPD_ERR_NOMEM;
        }

        while (*p != '\0') {
            if (quote != 0) {
                if (*p == '\\' && p[1] != '\0') {
                    p++;
                    if (sbuf_append_char(tok, *p) != 0) {
                        sbuf_kill(tok);
                        hc_free_sbuf_args(list, count);
                        *pp = p;
                        return HTTPD_ERR_NOMEM;
                    }
                    p++;
                } else if (*p == quote) {
                    quote = 0;
                    p++;
                } else {
                    if (sbuf_append_char(tok, *p) != 0) {
                        sbuf_kill(tok);
                        hc_free_sbuf_args(list, count);
                        *pp = p;
                        return HTTPD_ERR_NOMEM;
                    }
                    p++;
                }
            } else {
                if (hc_is_space(*p)) {
                    break;
                }
                if (stop_at_close_angle && *p == '>') {
                    break;
                }
                if (*p == '"' || *p == '\'') {
                    quote = *p;
                    p++;
                } else if (*p == '\\' && p[1] != '\0') {
                    p++;
                    if (sbuf_append_char(tok, *p) != 0) {
                        sbuf_kill(tok);
                        hc_free_sbuf_args(list, count);
                        *pp = p;
                        return HTTPD_ERR_NOMEM;
                    }
                    p++;
                } else {
                    if (sbuf_append_char(tok, *p) != 0) {
                        sbuf_kill(tok);
                        hc_free_sbuf_args(list, count);
                        *pp = p;
                        return HTTPD_ERR_NOMEM;
                    }
                    p++;
                }
            }
        }

        if (quote != 0) {
            sbuf_kill(tok);
            hc_free_sbuf_args(list, count);
            *pp = p;
            return HTTPD_ERR_SYNTAX;
        }

        if (count == cap) {
            size_t ncap = (cap > 0) ? (cap * 2) : 4;
            sbuf **nl = (sbuf **)g_dg_alloc.realloc_fn(list, ncap * sizeof(sbuf *));
            if (nl == NULL) {
                sbuf_kill(tok);
                hc_free_sbuf_args(list, count);
                *pp = p;
                return HTTPD_ERR_NOMEM;
            }
            list = nl;
            cap = ncap;
        }
        list[count++] = tok;
    }

    *pp = p;
    *out_args = list;
    *out_argc = count;
    return HTTPD_OK;
}

/****************************************************************************
 * Core Recursive SAX Parser Engine (with Iterative Binary Search Cycle Guard)
 ****************************************************************************/
typedef struct hc_parse_state {
    const httpd_sax_callbacks *cb;
    void *user_ctx;
    int options;
    httpd_error *err;
    httpd_error err_fallback;
    sbuf *server_root;
    char **active_paths;
    size_t active_count;
    size_t active_cap;
    size_t next_file_id;
} hc_parse_state;

static void hc_fail(hc_parse_state *st, int code, const char *file,
                    size_t line, const char *msg)
{
    httpd_error *target = (st->err != NULL) ? st->err : &st->err_fallback;
    hc_set_error(target, code, file, line, msg);
    if (st->cb != NULL && st->cb->on_error != NULL) {
        st->cb->on_error(st->user_ctx, target);
    }
}

/*
 * Iterative binary search over the sorted active-include path table.
 * Returns 1 if key is found (setting *out_idx to its index),
 * or 0 if absent (setting *out_idx to the sorted insertion point).
 */
static int hc_active_bsearch(const char * const *arr, size_t count,
                             const char *key, size_t *out_idx)
{
    size_t lo = 0;
    size_t hi = count;

    while (lo < hi) {
        size_t mid = lo + (hi - lo) / 2;
#if defined(_WIN32) || defined(_WIN64)
        int cmp = hc_stricmp(arr[mid], key);
#else
        int cmp = strcmp(arr[mid], key);
#endif
        if (cmp == 0) {
            if (out_idx != NULL) {
                *out_idx = mid;
            }
            return 1;
        }
        if (cmp < 0) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    if (out_idx != NULL) {
        *out_idx = lo;
    }
    return 0;
}

static int hc_push_active_file(hc_parse_state *st, const char *path)
{
    char *norm;
    size_t idx = 0;

    norm = hc_normalize_path(path);
    if (norm == NULL) {
        return HTTPD_ERR_NOMEM;
    }
    if (hc_active_bsearch((const char * const *)st->active_paths,
                          st->active_count, norm, &idx)) {
        g_dg_alloc.free_fn(norm);
        return HTTPD_ERR_CIRCULAR_INCLUDE;
    }
    if (st->active_count == st->active_cap) {
        size_t ncap = (st->active_cap > 0) ? (st->active_cap * 2) : 8;
        char **ns = (char **)g_dg_alloc.realloc_fn(st->active_paths, ncap * sizeof(char *));
        if (ns == NULL) {
            g_dg_alloc.free_fn(norm);
            return HTTPD_ERR_NOMEM;
        }
        st->active_paths = ns;
        st->active_cap = ncap;
    }
    if (idx < st->active_count) {
        memmove(&st->active_paths[idx + 1],
                &st->active_paths[idx],
                (st->active_count - idx) * sizeof(char *));
    }
    st->active_paths[idx] = norm;
    st->active_count++;
    return HTTPD_OK;
}

static void hc_pop_active_file(hc_parse_state *st, const char *path)
{
    char *norm;
    size_t idx = 0;

    if (st->active_count == 0 || path == NULL) {
        return;
    }
    norm = hc_normalize_path(path);
    if (norm == NULL) {
        return;
    }
    if (hc_active_bsearch((const char * const *)st->active_paths,
                          st->active_count, norm, &idx)) {
        g_dg_alloc.free_fn(st->active_paths[idx]);
        if (idx + 1 < st->active_count) {
            memmove(&st->active_paths[idx],
                    &st->active_paths[idx + 1],
                    (st->active_count - idx - 1) * sizeof(char *));
        }
        st->active_count--;
    }
    g_dg_alloc.free_fn(norm);
}

static void hc_cleanup_active_paths(hc_parse_state *st)
{
    size_t i;
    if (st->active_paths == NULL) {
        return;
    }
    for (i = 0; i < st->active_count; i++) {
        g_dg_alloc.free_fn(st->active_paths[i]);
    }
    g_dg_alloc.free_fn(st->active_paths);
    st->active_paths = NULL;
    st->active_count = 0;
    st->active_cap = 0;
}

static int hc_sax_parse_buffer(hc_parse_state *st, const httpd_file *file,
                               const char *src, size_t len, const char *cur_dir);

static int hc_sax_process_file(hc_parse_state *st, const char *filename,
                               const wchar_t *wfilename, size_t include_depth)
{
    FILE *fp;
    long fsz;
    char *buf;
    size_t nread;
    httpd_file fmeta;
    sbuf *path_sb;
    sbuf *dir_sb;
    int rc;
    int pushed = 0;
    const char *disp_name = (filename != NULL) ? filename : "<wide-path>";

    if (include_depth > HTTPD_MAX_INCLUDE_DEPTH) {
        hc_fail(st, HTTPD_ERR_CIRCULAR_INCLUDE, disp_name, 0,
                "maximum Include nesting depth exceeded");
        return HTTPD_ERR_CIRCULAR_INCLUDE;
    }

    if (filename != NULL) {
        rc = hc_push_active_file(st, filename);
        if (rc != HTTPD_OK) {
            hc_fail(st, rc, filename, 0,
                    (rc == HTTPD_ERR_CIRCULAR_INCLUDE)
                    ? "circular Include detected" : "out of memory");
            return rc;
        }
        pushed = 1;
    }

    if (hc_is_directory(filename, wfilename)) {
        if (pushed) {
            hc_pop_active_file(st, filename);
        }
        hc_fail(st, HTTPD_ERR_IO, disp_name, 0, "target path is a directory");
        return HTTPD_ERR_IO;
    }

    fp = hc_fopen(filename, wfilename, "rb");
    if (fp == NULL) {
        if (pushed) {
            hc_pop_active_file(st, filename);
        }
        hc_fail(st, HTTPD_ERR_IO, disp_name, 0, strerror(errno));
        return HTTPD_ERR_IO;
    }

    if (fseek(fp, 0, SEEK_END) != 0 || (fsz = ftell(fp)) < 0) {
        fclose(fp);
        if (pushed) {
            hc_pop_active_file(st, filename);
        }
        hc_fail(st, HTTPD_ERR_IO, disp_name, 0, "cannot seek config file");
        return HTTPD_ERR_IO;
    }
    rewind(fp);

    buf = (char *)g_dg_alloc.malloc_fn((size_t)fsz + 1);
    if (buf == NULL) {
        fclose(fp);
        if (pushed) {
            hc_pop_active_file(st, filename);
        }
        hc_fail(st, HTTPD_ERR_NOMEM, disp_name, 0, "out of memory");
        return HTTPD_ERR_NOMEM;
    }
    nread = fread(buf, 1, (size_t)fsz, fp);
    if (ferror(fp)) {
        g_dg_alloc.free_fn(buf);
        fclose(fp);
        if (pushed) {
            hc_pop_active_file(st, filename);
        }
        hc_fail(st, HTTPD_ERR_IO, disp_name, 0, "error reading config file");
        return HTTPD_ERR_IO;
    }
    buf[nread] = '\0';
    fclose(fp);

    path_sb = sbuf_from_cstr(disp_name);
    dir_sb = sbuf_init(64);
    if (path_sb == NULL || dir_sb == NULL) {
        g_dg_alloc.free_fn(buf);
        sbuf_kill(path_sb);
        sbuf_kill(dir_sb);
        if (pushed) {
            hc_pop_active_file(st, filename);
        }
        hc_fail(st, HTTPD_ERR_NOMEM, disp_name, 0, "out of memory");
        return HTTPD_ERR_NOMEM;
    }
    hc_extract_dir(filename, dir_sb);

    memset(&fmeta, 0, sizeof(fmeta));
    fmeta.file_id = st->next_file_id++;
    fmeta.path = path_sb;
    fmeta.include_depth = include_depth;

    if (st->cb != NULL && st->cb->on_file_enter != NULL) {
        if (st->cb->on_file_enter(st->user_ctx, &fmeta) != 0) {
            rc = HTTPD_ERR_ABORTED;
            goto cleanup;
        }
    }

    rc = hc_sax_parse_buffer(st, &fmeta, buf, nread, sbuf_cstr(dir_sb));

    if (rc == HTTPD_OK && st->cb != NULL && st->cb->on_file_exit != NULL) {
        if (st->cb->on_file_exit(st->user_ctx, &fmeta) != 0) {
            rc = HTTPD_ERR_ABORTED;
        }
    }

cleanup:
    g_dg_alloc.free_fn(buf);
    sbuf_kill(path_sb);
    sbuf_kill(dir_sb);
    if (pushed) {
        hc_pop_active_file(st, filename);
    }
    return rc;
}

static int hc_sax_parse_buffer(hc_parse_state *st, const httpd_file *file,
                               const char *src, size_t len, const char *cur_dir)
{
    size_t pos = 0;
    size_t line_no = 1;
    sbuf *line_sb = sbuf_init(256);
    char **sec_stack = NULL;
    size_t sec_depth = 0;
    size_t sec_cap = 0;
    int rc = HTTPD_OK;
    const char *fname = (file != NULL && file->path != NULL) ? sbuf_cstr(file->path) : "<memory>";

    if (line_sb == NULL) {
        hc_fail(st, HTTPD_ERR_NOMEM, fname, 0, "out of memory");
        return HTTPD_ERR_NOMEM;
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

            /* Check for unescaped trailing '\' continuation */
            if (content_end > line_start && src[content_end - 1] == '\\') {
                size_t bs = 0;
                size_t k = content_end;
                while (k > line_start && src[k - 1] == '\\') {
                    bs++;
                    k--;
                }
                if ((bs & 1) != 0) {
                    if (sbuf_append_mem(line_sb, src + line_start,
                                        (content_end - 1) - line_start) != 0) {
                        rc = HTTPD_ERR_NOMEM;
                        hc_fail(st, rc, fname, start_line, "out of memory");
                        goto done;
                    }
                    continue;
                }
            }

            if (sbuf_append_mem(line_sb, src + line_start, content_end - line_start) != 0) {
                rc = HTTPD_ERR_NOMEM;
                hc_fail(st, rc, fname, start_line, "out of memory");
                goto done;
            }
            break;
        }

        p = sbuf_cstr(line_sb);
        while (*p != '\0' && hc_is_space(*p)) {
            p++;
        }

        /* 1. Blank line */
        if (*p == '\0') {
            if (st->cb != NULL && st->cb->on_blank != NULL) {
                if (st->cb->on_blank(st->user_ctx, file, start_line) != 0) {
                    rc = HTTPD_ERR_ABORTED;
                    break;
                }
            }
            continue;
        }

        /* 2. Comment line ('#' is a comment as first non-whitespace character) */
        if (*p == '#') {
            p++;
            if (*p == ' ') {
                p++;
            }
            if (st->cb != NULL && st->cb->on_comment != NULL) {
                if (st->cb->on_comment(st->user_ctx, file, start_line, p) != 0) {
                    rc = HTTPD_ERR_ABORTED;
                    break;
                }
            }
            continue;
        }

        /* 3. Section open/close tag: <Section ...> or </Section> */
        if (*p == '<') {
            p++;
            while (*p != '\0' && hc_is_space(*p)) {
                p++;
            }
            if (*p == '/') {
                /* Closing tag </Section> */
                const char *name_start;
                sbuf *tag_sb;

                p++;
                while (*p != '\0' && hc_is_space(*p)) {
                    p++;
                }
                name_start = p;
                while (*p != '\0' && !hc_is_space(*p) && *p != '>') {
                    p++;
                }
                if (p == name_start) {
                    rc = HTTPD_ERR_SYNTAX;
                    hc_fail(st, rc, fname, start_line, "empty closing section tag");
                    break;
                }
                tag_sb = sbuf_from_mem(name_start, (size_t)(p - name_start));
                if (tag_sb == NULL) {
                    rc = HTTPD_ERR_NOMEM;
                    hc_fail(st, rc, fname, start_line, "out of memory");
                    break;
                }
                while (*p != '\0' && hc_is_space(*p)) {
                    p++;
                }
                if (*p != '>') {
                    sbuf_kill(tag_sb);
                    rc = HTTPD_ERR_SYNTAX;
                    hc_fail(st, rc, fname, start_line, "missing '>' on closing section tag");
                    break;
                }
                p++;
                while (*p != '\0' && hc_is_space(*p)) {
                    p++;
                }
                if (*p != '\0') {
                    sbuf_kill(tag_sb);
                    rc = HTTPD_ERR_SYNTAX;
                    hc_fail(st, rc, fname, start_line, "unexpected trailing tokens after closing section tag");
                    break;
                }

                if (sec_depth == 0 ||
                    hc_stricmp(sec_stack[sec_depth - 1], sbuf_cstr(tag_sb)) != 0) {
                    sbuf_kill(tag_sb);
                    rc = HTTPD_ERR_SECTION_MISMATCH;
                    hc_fail(st, rc, fname, start_line, "mismatched closing section tag");
                    break;
                }

                sec_depth--;
                g_dg_alloc.free_fn(sec_stack[sec_depth]);

                if (st->cb != NULL && st->cb->on_section_end != NULL) {
                    if (st->cb->on_section_end(st->user_ctx, file, start_line,
                                               sbuf_cstr(tag_sb)) != 0) {
                        sbuf_kill(tag_sb);
                        rc = HTTPD_ERR_ABORTED;
                        break;
                    }
                }
                sbuf_kill(tag_sb);
                continue;
            } else {
                /* Opening tag <Section arg1 arg2 ...> */
                const char *name_start = p;
                sbuf *tag_sb;
                sbuf **args = NULL;
                size_t argc = 0;
                int trc;

                while (*p != '\0' && !hc_is_space(*p) && *p != '>') {
                    p++;
                }
                if (p == name_start) {
                    rc = HTTPD_ERR_SYNTAX;
                    hc_fail(st, rc, fname, start_line, "empty opening section tag");
                    break;
                }
                tag_sb = sbuf_from_mem(name_start, (size_t)(p - name_start));
                if (tag_sb == NULL) {
                    rc = HTTPD_ERR_NOMEM;
                    hc_fail(st, rc, fname, start_line, "out of memory");
                    break;
                }

                trc = hc_tokenize_args(&p, 1, &args, &argc);
                if (trc != HTTPD_OK) {
                    sbuf_kill(tag_sb);
                    rc = trc;
                    hc_fail(st, rc, fname, start_line,
                            (rc == HTTPD_ERR_SYNTAX)
                            ? "unterminated quote in section header" : "out of memory");
                    break;
                }
                if (*p != '>') {
                    sbuf_kill(tag_sb);
                    hc_free_sbuf_args(args, argc);
                    rc = HTTPD_ERR_SYNTAX;
                    hc_fail(st, rc, fname, start_line, "missing '>' on opening section tag");
                    break;
                }
                p++;
                while (*p != '\0' && hc_is_space(*p)) {
                    p++;
                }
                if (*p != '\0') {
                    sbuf_kill(tag_sb);
                    hc_free_sbuf_args(args, argc);
                    rc = HTTPD_ERR_SYNTAX;
                    hc_fail(st, rc, fname, start_line, "unexpected trailing tokens after opening section tag");
                    break;
                }

                if (sec_depth == sec_cap) {
                    size_t ncap = (sec_cap > 0) ? (sec_cap * 2) : 8;
                    char **ns = (char **)g_dg_alloc.realloc_fn(sec_stack, ncap * sizeof(char *));
                    if (ns == NULL) {
                        sbuf_kill(tag_sb);
                        hc_free_sbuf_args(args, argc);
                        rc = HTTPD_ERR_NOMEM;
                        hc_fail(st, rc, fname, start_line, "out of memory");
                        break;
                    }
                    sec_stack = ns;
                    sec_cap = ncap;
                }
                sec_stack[sec_depth] = hc_strdup(sbuf_cstr(tag_sb));
                if (sec_stack[sec_depth] == NULL) {
                    sbuf_kill(tag_sb);
                    hc_free_sbuf_args(args, argc);
                    rc = HTTPD_ERR_NOMEM;
                    hc_fail(st, rc, fname, start_line, "out of memory");
                    break;
                }
                sec_depth++;

                if (st->cb != NULL && st->cb->on_section_start != NULL) {
                    if (st->cb->on_section_start(st->user_ctx, file, start_line,
                                                 sbuf_cstr(tag_sb),
                                                 (const sbuf * const *)args, argc) != 0) {
                        sbuf_kill(tag_sb);
                        hc_free_sbuf_args(args, argc);
                        rc = HTTPD_ERR_ABORTED;
                        break;
                    }
                }
                sbuf_kill(tag_sb);
                hc_free_sbuf_args(args, argc);
                continue;
            }
        }

        /* 4. Standard directive (including ServerRoot, Include, IncludeOptional) */
        {
            const char *name_start = p;
            sbuf *dir_name;
            sbuf **args = NULL;
            size_t argc = 0;
            int trc;

            while (*p != '\0' && !hc_is_space(*p)) {
                p++;
            }
            dir_name = sbuf_from_mem(name_start, (size_t)(p - name_start));
            if (dir_name == NULL) {
                rc = HTTPD_ERR_NOMEM;
                hc_fail(st, rc, fname, start_line, "out of memory");
                break;
            }

            trc = hc_tokenize_args(&p, 0, &args, &argc);
            if (trc != HTTPD_OK) {
                sbuf_kill(dir_name);
                rc = trc;
                hc_fail(st, rc, fname, start_line,
                        (rc == HTTPD_ERR_SYNTAX)
                        ? "unterminated quote in directive arguments" : "out of memory");
                break;
            }

            /* Capture ServerRoot dynamically for relative Include resolution */
            if (hc_stricmp(sbuf_cstr(dir_name), "ServerRoot") == 0 && argc >= 1) {
                sbuf_clear(st->server_root);
                sbuf_append_sbuf(st->server_root, args[0]);
            }

            /* Check for Include / IncludeOptional */
            if ((hc_stricmp(sbuf_cstr(dir_name), "Include") == 0 ||
                 hc_stricmp(sbuf_cstr(dir_name), "IncludeOptional") == 0) && argc >= 1) {
                int is_opt = (hc_stricmp(sbuf_cstr(dir_name), "IncludeOptional") == 0);
                const char *pat = sbuf_cstr(args[0]);

                if (st->cb != NULL && st->cb->on_include != NULL) {
                    if (st->cb->on_include(st->user_ctx, file, start_line,
                                           pat, is_opt) != 0) {
                        sbuf_kill(dir_name);
                        hc_free_sbuf_args(args, argc);
                        rc = HTTPD_ERR_ABORTED;
                        break;
                    }
                }

                if ((st->options & HTTPD_OPT_NO_INCLUDES) == 0) {
                    sbuf *resolved = sbuf_init(128);
                    const char *base = (sbuf_len(st->server_root) > 0)
                                       ? sbuf_cstr(st->server_root) : cur_dir;
                    char **matches = NULL;
                    size_t match_count = 0;

                    if (resolved == NULL) {
                        sbuf_kill(dir_name);
                        hc_free_sbuf_args(args, argc);
                        rc = HTTPD_ERR_NOMEM;
                        hc_fail(st, rc, fname, start_line, "out of memory");
                        break;
                    }
                    hc_join_path(base, pat, resolved);
                    if (hc_resolve_glob_files(sbuf_cstr(resolved), &matches, &match_count) != 0) {
                        sbuf_kill(resolved);
                        sbuf_kill(dir_name);
                        hc_free_sbuf_args(args, argc);
                        rc = HTTPD_ERR_NOMEM;
                        hc_fail(st, rc, fname, start_line, "out of memory");
                        break;
                    }
                    if (match_count == 0 && !is_opt && !hc_has_wildcard(pat)) {
                        rc = HTTPD_ERR_INCLUDE_MISSING;
                        hc_fail(st, rc, fname, start_line, sbuf_cstr(resolved));
                        sbuf_kill(resolved);
                        sbuf_kill(dir_name);
                        hc_free_sbuf_args(args, argc);
                        break;
                    }

                    {
                        size_t m;
                        size_t next_depth = (file != NULL) ? (file->include_depth + 1) : 1;
                        for (m = 0; m < match_count; m++) {
                            rc = hc_sax_process_file(st, matches[m], NULL, next_depth);
                            if (rc != HTTPD_OK) {
                                break;
                            }
                        }
                    }
                    hc_free_path_list(matches, match_count);
                    sbuf_kill(resolved);
                    if (rc != HTTPD_OK) {
                        sbuf_kill(dir_name);
                        hc_free_sbuf_args(args, argc);
                        break;
                    }
                }

                sbuf_kill(dir_name);
                hc_free_sbuf_args(args, argc);
                continue;
            }

            if (st->cb != NULL && st->cb->on_directive != NULL) {
                if (st->cb->on_directive(st->user_ctx, file, start_line,
                                         sbuf_cstr(dir_name),
                                         (const sbuf * const *)args, argc) != 0) {
                    sbuf_kill(dir_name);
                    hc_free_sbuf_args(args, argc);
                    rc = HTTPD_ERR_ABORTED;
                    break;
                }
            }

            sbuf_kill(dir_name);
            hc_free_sbuf_args(args, argc);
        }
    }

done:
    if (rc == HTTPD_OK && sec_depth > 0) {
        rc = HTTPD_ERR_UNCLOSED;
        hc_fail(st, rc, fname, line_no, "unclosed <Section> block at end of file");
    }

    while (sec_depth > 0) {
        sec_depth--;
        g_dg_alloc.free_fn(sec_stack[sec_depth]);
    }
    g_dg_alloc.free_fn(sec_stack);
    sbuf_kill(line_sb);
    return rc;
}

/**
 * @brief Parse an in-memory Apache configuration buffer using streaming SAX callbacks.
 *
 * @param src      Pointer to configuration text bytes (must be non-NULL).
 * @param len      Length of @p src in bytes.
 * @param base_dir Base directory used to resolve relative @c Include paths when @c ServerRoot is unset.
 * @param cb       Optional SAX callback table (may be NULL).
 * @param user_ctx Opaque user context pointer forwarded to all SAX callbacks.
 * @param options  Bitwise OR of @c HTTPD_OPT_* flags.
 * @param err      Optional diagnostic structure populated on failure (may be NULL).
 * @return @c HTTPD_OK on success, or a negative @c HTTPD_ERR_* code on failure.
 */
int httpd_sax_parse_str(const char *src, size_t len, const char *base_dir,
                        const httpd_sax_callbacks *cb, void *user_ctx,
                        int options, httpd_error *err)
{
    hc_parse_state st;
    httpd_file fmeta;
    sbuf *path_sb;
    int rc;

    if (src == NULL) {
        hc_set_error(err, HTTPD_ERR_INVALID, NULL, 0, "NULL source buffer");
        return HTTPD_ERR_INVALID;
    }

    memset(&st, 0, sizeof(st));
    st.cb = cb;
    st.user_ctx = user_ctx;
    st.options = options;
    st.err = err;
    st.server_root = sbuf_init(64);
    if (st.server_root == NULL) {
        hc_fail(&st, HTTPD_ERR_NOMEM, "<memory>", 0, "out of memory");
        return HTTPD_ERR_NOMEM;
    }

    path_sb = sbuf_from_cstr("<memory>");
    if (path_sb == NULL) {
        sbuf_kill(st.server_root);
        hc_fail(&st, HTTPD_ERR_NOMEM, "<memory>", 0, "out of memory");
        return HTTPD_ERR_NOMEM;
    }

    memset(&fmeta, 0, sizeof(fmeta));
    fmeta.file_id = st.next_file_id++;
    fmeta.path = path_sb;
    fmeta.include_depth = 0;

    if (cb != NULL && cb->on_file_enter != NULL) {
        if (cb->on_file_enter(user_ctx, &fmeta) != 0) {
            sbuf_kill(path_sb);
            sbuf_kill(st.server_root);
            return HTTPD_ERR_ABORTED;
        }
    }

    rc = hc_sax_parse_buffer(&st, &fmeta, src, len,
                             base_dir != NULL ? base_dir : ".");

    if (rc == HTTPD_OK && cb != NULL && cb->on_file_exit != NULL) {
        if (cb->on_file_exit(user_ctx, &fmeta) != 0) {
            rc = HTTPD_ERR_ABORTED;
        }
    }

    sbuf_kill(path_sb);
    sbuf_kill(st.server_root);
    hc_cleanup_active_paths(&st);
    return rc;
}

/**
 * @brief Parse an Apache configuration file from disk using streaming SAX callbacks.
 *
 * @param filename  UTF-8/ANSI file path (takes precedence if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param cb        Optional SAX callback table (may be NULL).
 * @param user_ctx  Opaque user context pointer forwarded to all SAX callbacks.
 * @param options   Bitwise OR of @c HTTPD_OPT_* flags.
 * @param err       Optional diagnostic structure populated on failure (may be NULL).
 * @return @c HTTPD_OK on success, or a negative @c HTTPD_ERR_* code on failure.
 */
int httpd_sax_parse_file(const char *filename, const wchar_t *wfilename,
                         const httpd_sax_callbacks *cb, void *user_ctx,
                         int options, httpd_error *err)
{
    hc_parse_state st;
    int rc;

    if (filename == NULL && wfilename == NULL) {
        hc_set_error(err, HTTPD_ERR_INVALID, NULL, 0, "NULL filename");
        return HTTPD_ERR_INVALID;
    }

    memset(&st, 0, sizeof(st));
    st.cb = cb;
    st.user_ctx = user_ctx;
    st.options = options;
    st.err = err;
    st.server_root = sbuf_init(64);
    if (st.server_root == NULL) {
        hc_fail(&st, HTTPD_ERR_NOMEM, filename, 0, "out of memory");
        return HTTPD_ERR_NOMEM;
    }

    rc = hc_sax_process_file(&st, filename, wfilename, 0);

    sbuf_kill(st.server_root);
    hc_cleanup_active_paths(&st);
    return rc;
}

/****************************************************************************
 * DOM + Index Builder (Implemented as a SAX Handler)
 ****************************************************************************/
typedef struct hc_dom_builder {
    httpd_conf *conf;
    httpd_node *curr_parent;
    httpd_node *last_include;
} hc_dom_builder;

static int hc_dom_on_file_enter(void *ctx, const httpd_file *fmeta)
{
    hc_dom_builder *b = (hc_dom_builder *)ctx;
    httpd_file *reg = hc_register_file(b->conf, sbuf_cstr(fmeta->path), fmeta->include_depth);
    if (reg == NULL) {
        return -1;
    }

    if (fmeta->file_id == 0) {
        reg->file_root = httpd_root(b->conf);
    } else if ((b->conf->options & HTTPD_OPT_INCLUDE_FLATTEN) == 0 && b->last_include != NULL) {
        httpd_node *fnode = hc_alloc_node(HTTPD_INCLUDED_FILE);
        if (fnode == NULL) {
            return -1;
        }
        fnode->file_id = reg->file_id;
        fnode->raw_text = sbuf_clone(reg->path);
        if (fnode->raw_text == NULL) {
            httpd_freenode(fnode);
            return -1;
        }
        dom_append_child(b->conf->tree, b->last_include, fnode);
        reg->file_root = fnode;
        b->curr_parent = fnode;
    }
    return 0;
}

static int hc_dom_on_file_exit(void *ctx, const httpd_file *fmeta)
{
    hc_dom_builder *b = (hc_dom_builder *)ctx;

    if (fmeta->file_id > 0 &&
        fmeta->file_id < b->conf->file_count &&
        (b->conf->options & HTTPD_OPT_INCLUDE_FLATTEN) == 0) {
        httpd_file *reg = b->conf->files[fmeta->file_id];
        if (reg != NULL && reg->file_root != NULL) {
            httpd_node *inc_node = (httpd_node *)dom_parent(reg->file_root);
            if (inc_node != NULL && dom_parent(inc_node) != NULL) {
                b->curr_parent = (httpd_node *)dom_parent(inc_node);
            }
        }
    }
    return 0;
}

static int hc_dom_attach_args(httpd_node *node, const sbuf * const *args, size_t argc)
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

static int hc_dom_on_directive(void *ctx, const httpd_file *fmeta, size_t line_no,
                               const char *name, const sbuf * const *args, size_t argc)
{
    hc_dom_builder *b = (hc_dom_builder *)ctx;
    httpd_node *n = hc_alloc_node(HTTPD_DIRECTIVE);

    if (n == NULL) {
        return -1;
    }
    n->name = sbuf_from_cstr(name);
    n->file_id = fmeta->file_id;
    n->line_no = line_no;
    if (n->name == NULL || hc_dom_attach_args(n, args, argc) != 0) {
        httpd_freenode(n);
        return -1;
    }

    if (hc_stricmp(name, "ServerRoot") == 0 && argc >= 1) {
        sbuf_clear(b->conf->server_root);
        sbuf_append_sbuf(b->conf->server_root, args[0]);
    }

    dom_append_child(b->conf->tree, b->curr_parent, n);
    hc_index_add(b->conf, n);
    return 0;
}

static int hc_dom_on_section_start(void *ctx, const httpd_file *fmeta, size_t line_no,
                                   const char *name, const sbuf * const *args, size_t argc)
{
    hc_dom_builder *b = (hc_dom_builder *)ctx;
    httpd_node *n = hc_alloc_node(HTTPD_SECTION);

    if (n == NULL) {
        return -1;
    }
    n->name = sbuf_from_cstr(name);
    n->file_id = fmeta->file_id;
    n->line_no = line_no;
    if (n->name == NULL || hc_dom_attach_args(n, args, argc) != 0) {
        httpd_freenode(n);
        return -1;
    }

    dom_append_child(b->conf->tree, b->curr_parent, n);
    hc_index_add(b->conf, n);
    b->curr_parent = n;
    return 0;
}

static int hc_dom_on_section_end(void *ctx, const httpd_file *fmeta, size_t line_no,
                                 const char *name)
{
    hc_dom_builder *b = (hc_dom_builder *)ctx;
    (void)fmeta;
    (void)line_no;
    (void)name;

    if (dom_parent(b->curr_parent) != NULL) {
        b->curr_parent = (httpd_node *)dom_parent(b->curr_parent);
    }
    return 0;
}

static int hc_dom_on_include(void *ctx, const httpd_file *fmeta, size_t line_no,
                             const char *pattern, int is_optional)
{
    hc_dom_builder *b = (hc_dom_builder *)ctx;
    httpd_node *n = hc_alloc_node(HTTPD_INCLUDE);
    const char *argv[1];

    if (n == NULL) {
        return -1;
    }
    n->name = sbuf_from_cstr(is_optional ? "IncludeOptional" : "Include");
    n->file_id = fmeta->file_id;
    n->line_no = line_no;
    argv[0] = pattern;
    if (n->name == NULL || hc_populate_args(n, argv, 1) != 0) {
        httpd_freenode(n);
        return -1;
    }

    dom_append_child(b->conf->tree, b->curr_parent, n);
    hc_index_add(b->conf, n);
    b->last_include = n;
    return 0;
}

static int hc_dom_on_comment(void *ctx, const httpd_file *fmeta, size_t line_no,
                             const char *text)
{
    hc_dom_builder *b = (hc_dom_builder *)ctx;
    httpd_node *n;

    if ((b->conf->options & HTTPD_OPT_STRIP_COMMENTS) != 0) {
        return 0;
    }
    n = httpd_new_comment(text);
    if (n == NULL) {
        return -1;
    }
    n->file_id = fmeta->file_id;
    n->line_no = line_no;
    dom_append_child(b->conf->tree, b->curr_parent, n);
    return 0;
}

static int hc_dom_on_blank(void *ctx, const httpd_file *fmeta, size_t line_no)
{
    hc_dom_builder *b = (hc_dom_builder *)ctx;
    httpd_node *n;

    if ((b->conf->options & HTTPD_OPT_STRIP_COMMENTS) != 0) {
        return 0;
    }
    n = httpd_new_blank();
    if (n == NULL) {
        return -1;
    }
    n->file_id = fmeta->file_id;
    n->line_no = line_no;
    dom_append_child(b->conf->tree, b->curr_parent, n);
    return 0;
}

static httpd_conf *hc_conf_create(int options)
{
    httpd_conf *conf = (httpd_conf *)g_dg_alloc.calloc_fn(1, sizeof(httpd_conf));
    httpd_node *root;

    if (conf == NULL) {
        return NULL;
    }
    conf->options = options;
    conf->tree = dom_init();
    conf->index = htab_init(64, hc_ci_hash, hc_ci_cmp);
    conf->server_root = sbuf_init(64);
    root = hc_alloc_node(HTTPD_ROOT);

    if (conf->tree == NULL || conf->index == NULL ||
        conf->server_root == NULL || root == NULL) {
        if (root != NULL) {
            httpd_freenode(root);
        }
        httpd_kill(conf);
        return NULL;
    }
    dom_set_root(conf->tree, root);
    return conf;
}

static void hc_fill_dom_callbacks(httpd_sax_callbacks *cb)
{
    memset(cb, 0, sizeof(*cb));
    cb->on_file_enter = hc_dom_on_file_enter;
    cb->on_file_exit = hc_dom_on_file_exit;
    cb->on_directive = hc_dom_on_directive;
    cb->on_section_start = hc_dom_on_section_start;
    cb->on_section_end = hc_dom_on_section_end;
    cb->on_include = hc_dom_on_include;
    cb->on_comment = hc_dom_on_comment;
    cb->on_blank = hc_dom_on_blank;
}

/**
 * @brief Parse an in-memory Apache configuration buffer into an indexed DOM handle.
 *
 * @param src      Pointer to configuration text bytes (must be non-NULL).
 * @param len      Length of @p src in bytes.
 * @param base_dir Base directory used to resolve relative @c Include paths when @c ServerRoot is unset.
 * @param options  Bitwise OR of @c HTTPD_OPT_* flags.
 * @param err      Optional diagnostic structure populated on failure (may be NULL).
 * @return Newly allocated @c httpd_conf handle on success, or NULL on failure.
 */
httpd_conf *httpd_parse_str(const char *src, size_t len, const char *base_dir,
                            int options, httpd_error *err)
{
    httpd_conf *conf = hc_conf_create(options);
    hc_dom_builder builder;
    httpd_sax_callbacks cb;
    int rc;

    if (conf == NULL) {
        hc_set_error(err, HTTPD_ERR_NOMEM, NULL, 0, "out of memory");
        return NULL;
    }
    memset(&builder, 0, sizeof(builder));
    builder.conf = conf;
    builder.curr_parent = httpd_root(conf);
    hc_fill_dom_callbacks(&cb);

    rc = httpd_sax_parse_str(src, len, base_dir, &cb, &builder, options, err);
    if (rc != HTTPD_OK) {
        httpd_kill(conf);
        return NULL;
    }
    return conf;
}

/**
 * @brief Parse an Apache configuration file from disk into an indexed DOM handle.
 *
 * @param filename  UTF-8/ANSI file path (takes precedence if non-NULL).
 * @param wfilename Wide-character file path used on Windows when @p filename is NULL.
 * @param options   Bitwise OR of @c HTTPD_OPT_* flags.
 * @param err       Optional diagnostic structure populated on failure (may be NULL).
 * @return Newly allocated @c httpd_conf handle on success, or NULL on failure.
 */
httpd_conf *httpd_parse_file(const char *filename, const wchar_t *wfilename,
                             int options, httpd_error *err)
{
    httpd_conf *conf = hc_conf_create(options);
    hc_dom_builder builder;
    httpd_sax_callbacks cb;
    int rc;

    if (conf == NULL) {
        hc_set_error(err, HTTPD_ERR_NOMEM, NULL, 0, "out of memory");
        return NULL;
    }
    memset(&builder, 0, sizeof(builder));
    builder.conf = conf;
    builder.curr_parent = httpd_root(conf);
    hc_fill_dom_callbacks(&cb);

    rc = httpd_sax_parse_file(filename, wfilename, &cb, &builder, options, err);
    if (rc != HTTPD_OK) {
        httpd_kill(conf);
        return NULL;
    }
    return conf;
}

/****************************************************************************
 * Query, Provenance, and Mutation Helpers
 ****************************************************************************/

/**
 * @brief Return the root @c HTTPD_ROOT DOM node of a parsed configuration.
 *
 * @param conf Configuration handle.
 * @return Pointer to the root @c httpd_node, or NULL if @p conf is NULL.
 */
httpd_node *httpd_root(const httpd_conf *conf)
{
    if (conf == NULL || conf->tree == NULL) {
        return NULL;
    }
    return (httpd_node *)dom_root(conf->tree);
}

/**
 * @brief Look up the first directive, section, or include matching @p name (case-insensitive).
 *
 * @param conf Configuration handle.
 * @param name Directive or section name to search for.
 * @return Head @c httpd_node in the match chain, or NULL if not found.
 */
httpd_node *httpd_find_first(const httpd_conf *conf, const char *name)
{
    if (conf == NULL || conf->index == NULL || name == NULL) {
        return NULL;
    }
    return (httpd_node *)htab_search(conf->index, name);
}

/**
 * @brief Advance to the next node sharing the same directive or section name.
 *
 * @param node Current @c httpd_node returned by httpd_find_first() or a prior httpd_next_match().
 * @return Next matching @c httpd_node, or NULL at the end of the chain.
 */
httpd_node *httpd_next_match(const httpd_node *node)
{
    if (node == NULL) {
        return NULL;
    }
    return node->next_same;
}

/**
 * @brief Retrieve the source file metadata record from which @p node originated.
 *
 * @param conf Configuration handle.
 * @param node Target DOM node.
 * @return Pointer to the owning @c httpd_file record, or NULL if invalid.
 */
const httpd_file *httpd_node_file(const httpd_conf *conf, const httpd_node *node)
{
    if (conf == NULL || node == NULL || node->file_id >= conf->file_count) {
        return NULL;
    }
    return conf->files[node->file_id];
}

/**
 * @brief Return the NUL-terminated C string of argument @p idx on @p node.
 *
 * @param node Target DOM node.
 * @param idx  Zero-based argument index.
 * @return NUL-terminated argument string, or NULL if @p node is NULL or @p idx is out of range.
 */
const char *httpd_get_arg(const httpd_node *node, size_t idx)
{
    if (node == NULL || idx >= node->argc || node->args[idx] == NULL) {
        return NULL;
    }
    return sbuf_cstr(node->args[idx]);
}

static void hc_mark_dirty(httpd_conf *conf, size_t file_id)
{
    if (conf != NULL && file_id < conf->file_count && conf->files[file_id] != NULL) {
        conf->files[file_id]->dirty = 1;
    }
}

/*
 * Iteratively walk a subtree rooted at root_node to assign file_id and
 * register every node into conf->index without recursion or iterator invalidation.
 */
static void hc_index_subtree(httpd_conf *conf, httpd_node *root_node, size_t file_id)
{
    httpd_node *curr = root_node;

    while (curr != NULL) {
        httpd_node *next;
        curr->file_id = file_id;
        hc_index_add(conf, curr);

        next = (httpd_node *)dom_first_child(curr);
        if (next != NULL) {
            curr = next;
            continue;
        }
        while (curr != NULL && curr != root_node) {
            next = (httpd_node *)dom_next_sibling(curr);
            if (next != NULL) {
                curr = next;
                break;
            }
            curr = (httpd_node *)dom_parent(curr);
        }
        if (curr == root_node) {
            break;
        }
    }
}

/*
 * Iteratively walk a subtree rooted at root_node to remove all nodes from
 * conf->index, mark owning files dirty, and detach file_root references
 * prior to a single dom_delete() teardown.
 */
static void hc_unindex_subtree(httpd_conf *conf, httpd_node *root_node)
{
    httpd_node *curr = root_node;

    while (curr != NULL) {
        httpd_node *next;
        hc_mark_dirty(conf, curr->file_id);
        hc_index_remove(conf, curr);
        if (curr->type == HTTPD_INCLUDED_FILE &&
            curr->file_id < conf->file_count &&
            conf->files[curr->file_id] != NULL &&
            conf->files[curr->file_id]->file_root == curr) {
            conf->files[curr->file_id]->file_root = NULL;
        }

        next = (httpd_node *)dom_first_child(curr);
        if (next != NULL) {
            curr = next;
            continue;
        }
        while (curr != NULL && curr != root_node) {
            next = (httpd_node *)dom_next_sibling(curr);
            if (next != NULL) {
                curr = next;
                break;
            }
            curr = (httpd_node *)dom_parent(curr);
        }
        if (curr == root_node) {
            break;
        }
    }
}

/**
 * @brief Append a detached child node (or subtree) under @p parent, updating the index and dirty flag.
 *
 * @param conf   Configuration handle.
 * @param parent Parent container node (@c HTTPD_ROOT, @c HTTPD_SECTION, @c HTTPD_INCLUDE, or @c HTTPD_INCLUDED_FILE).
 * @param child  Detached child node to attach.
 * @return @c HTTPD_OK on success, or @c HTTPD_ERR_INVALID on invalid arguments.
 */
int httpd_append_node(httpd_conf *conf, httpd_node *parent, httpd_node *child)
{
    if (conf == NULL || parent == NULL || child == NULL ||
        parent == child || child->type == HTTPD_ROOT) {
        return HTTPD_ERR_INVALID;
    }
    if (parent->type != HTTPD_ROOT &&
        parent->type != HTTPD_SECTION &&
        parent->type != HTTPD_INCLUDE &&
        parent->type != HTTPD_INCLUDED_FILE) {
        return HTTPD_ERR_INVALID;
    }
	if (dom_append_child(conf->tree, parent, child) == NULL) {
		return HTTPD_ERR_NOMEM;
	}
    hc_index_subtree(conf, child, parent->file_id);
    hc_mark_dirty(conf, parent->file_id);
    return HTTPD_OK;
}

/**
 * @brief Replace the argument list of an existing directive, section, or include node.
 *
 * @param conf Configuration handle.
 * @param node Target node to update.
 * @param argv Array of @p argc replacement argument C strings (may be NULL if @p argc == 0).
 * @param argc Number of arguments in @p argv.
 * @return @c HTTPD_OK on success, @c HTTPD_ERR_INVALID on bad arguments, or @c HTTPD_ERR_NOMEM on OOM.
 */
int httpd_set_directive_args(httpd_conf *conf, httpd_node *node,
                             const char **argv, size_t argc)
{
    size_t i;

    if (conf == NULL || node == NULL || (argc > 0 && argv == NULL)) {
        return HTTPD_ERR_INVALID;
    }
    if (node->type != HTTPD_DIRECTIVE &&
        node->type != HTTPD_SECTION &&
        node->type != HTTPD_INCLUDE) {
        return HTTPD_ERR_INVALID;
    }
    if (node->args != NULL) {
        for (i = 0; i < node->argc; i++) {
            if (node->args[i] != NULL) {
                sbuf_kill(node->args[i]);
            }
        }
        g_dg_alloc.free_fn(node->args);
        node->args = NULL;
        node->argc = 0;
    }
    if (hc_populate_args(node, argv, argc) != 0) {
        return HTTPD_ERR_NOMEM;
    }
    hc_mark_dirty(conf, node->file_id);
    return HTTPD_OK;
}

/**
 * @brief Remove @p node and all of its descendants from the DOM tree, updating the index and dirty flags.
 *
 * @param conf Configuration handle.
 * @param node Target node to remove (must not be @c httpd_root(conf)).
 * @return @c HTTPD_OK on success, or @c HTTPD_ERR_INVALID if @p conf or @p node is invalid.
 */
int httpd_remove_node(httpd_conf *conf, httpd_node *node)
{
    if (conf == NULL || node == NULL || node == httpd_root(conf)) {
        return HTTPD_ERR_INVALID;
    }
    hc_unindex_subtree(conf, node);
    dom_delete(conf->tree, node, httpd_freenode_cb, NULL);
    return HTTPD_OK;
}

/****************************************************************************
 * Serialization, Dirty-File Saving & Tree Dump
 ****************************************************************************/
static void hc_append_indent(sbuf *out, size_t depth)
{
    size_t i;
    for (i = 0; i < depth; i++) {
        sbuf_append_cstr(out, "    ");
    }
}

static void hc_append_quoted_arg(sbuf *out, const sbuf *arg)
{
    const char *s = sbuf_cstr(arg);
    size_t len = sbuf_len(arg);
    size_t i;
    int need_quote = (len == 0);

    for (i = 0; i < len; i++) {
        if (hc_is_space(s[i]) || s[i] == '"' || s[i] == '\'' ||
            s[i] == '\\' || s[i] == '#' || s[i] == '>') {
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

static int hc_serialize_children(const httpd_node *parent, sbuf *out,
                                 size_t indent, int expand_includes)
{
    dom_iter it;
    httpd_node *child;

    dom_iter_children(&it, parent);
    while ((child = (httpd_node *)dom_iter_next(&it)) != NULL) {
        size_t i;

        switch (child->type) {
            case HTTPD_BLANK:
                sbuf_append_char(out, '\n');
                break;

            case HTTPD_COMMENT:
                hc_append_indent(out, indent);
                sbuf_append_cstr(out, "# ");
                if (child->raw_text != NULL) {
                    sbuf_append_sbuf(out, child->raw_text);
                }
                sbuf_append_char(out, '\n');
                break;

            case HTTPD_DIRECTIVE:
                hc_append_indent(out, indent);
                sbuf_append_sbuf(out, child->name);
                for (i = 0; i < child->argc; i++) {
                    sbuf_append_char(out, ' ');
                    hc_append_quoted_arg(out, child->args[i]);
                }
                sbuf_append_char(out, '\n');
                break;

            case HTTPD_SECTION:
                hc_append_indent(out, indent);
                sbuf_append_char(out, '<');
                sbuf_append_sbuf(out, child->name);
                for (i = 0; i < child->argc; i++) {
                    sbuf_append_char(out, ' ');
                    hc_append_quoted_arg(out, child->args[i]);
                }
                sbuf_append_cstr(out, ">\n");
                hc_serialize_children(child, out, indent + 1, expand_includes);
                hc_append_indent(out, indent);
                sbuf_append_cstr(out, "</");
                sbuf_append_sbuf(out, child->name);
                sbuf_append_cstr(out, ">\n");
                break;

            case HTTPD_INCLUDE:
                if (expand_includes && dom_first_child(child) != NULL) {
                    hc_serialize_children(child, out, indent, expand_includes);
                } else {
                    hc_append_indent(out, indent);
                    sbuf_append_sbuf(out, child->name);
                    for (i = 0; i < child->argc; i++) {
                        sbuf_append_char(out, ' ');
                        hc_append_quoted_arg(out, child->args[i]);
                    }
                    sbuf_append_char(out, '\n');
                }
                break;

            case HTTPD_INCLUDED_FILE:
                hc_serialize_children(child, out, indent, expand_includes);
                break;

            default:
                break;
        }
    }
    return HTTPD_OK;
}

/**
 * @brief Serialize @p subtree (or the entire configuration when @p subtree is NULL) into @p out.
 *
 * @param conf            Configuration handle.
 * @param subtree         Subtree root whose children will be serialized, or NULL for @c httpd_root(conf).
 * @param out             Destination @c sbuf buffer (appended to, not cleared).
 * @param expand_includes Non-zero to inline resolved @c HTTPD_INCLUDE subtrees, zero to emit the @c Include directive line only.
 * @return @c HTTPD_OK on success, or @c HTTPD_ERR_INVALID if @p conf or @p out is NULL.
 */
int httpd_to_sbuf(const httpd_conf *conf, const httpd_node *subtree,
                  sbuf *out, int expand_includes)
{
    const httpd_node *target;

    if (conf == NULL || out == NULL) {
        return HTTPD_ERR_INVALID;
    }
    target = (subtree != NULL) ? subtree : httpd_root(conf);
    if (target == NULL) {
        return HTTPD_ERR_INVALID;
    }
    return hc_serialize_children(target, out, 0, expand_includes);
}

/**
 * @brief Serialize the entire configuration and write it to a single output file.
 *
 * @param conf            Configuration handle.
 * @param filename        UTF-8/ANSI output path (takes precedence if non-NULL).
 * @param wfilename       Wide-character output path used on Windows when @p filename is NULL.
 * @param expand_includes Non-zero to inline included subtrees, zero to preserve @c Include directives.
 * @return @c HTTPD_OK on success, or a negative @c HTTPD_ERR_* code on error.
 */
int httpd_save_file(const httpd_conf *conf, const char *filename,
                    const wchar_t *wfilename, int expand_includes)
{
    FILE *fp;
    sbuf *buf;
    size_t len;
    size_t written;
    int rc;

    if (conf == NULL || (filename == NULL && wfilename == NULL)) {
        return HTTPD_ERR_INVALID;
    }
    buf = sbuf_init(512);
    if (buf == NULL) {
        return HTTPD_ERR_NOMEM;
    }
    rc = httpd_to_sbuf(conf, httpd_root(conf), buf, expand_includes);
    if (rc != HTTPD_OK) {
        sbuf_kill(buf);
        return rc;
    }

    fp = hc_fopen(filename, wfilename, "wb");
    if (fp == NULL) {
        sbuf_kill(buf);
        return HTTPD_ERR_IO;
    }
    len = sbuf_len(buf);
    written = (len > 0) ? fwrite(sbuf_cstr(buf), 1, len, fp) : 0;
    if (written != len || fclose(fp) != 0) {
        sbuf_kill(buf);
        return HTTPD_ERR_IO;
    }
    sbuf_kill(buf);
    return HTTPD_OK;
}

/**
 * @brief Write back only the source files whose DOM nodes were modified in subtree mode.
 *
 * @param conf Configuration handle parsed without @c HTTPD_OPT_INCLUDE_FLATTEN.
 * @return @c HTTPD_OK on success, or a negative @c HTTPD_ERR_* code on error.
 */
int httpd_save_dirty(httpd_conf *conf)
{
    size_t i;

    if (conf == NULL) {
        return HTTPD_ERR_INVALID;
    }
    if ((conf->options & HTTPD_OPT_INCLUDE_FLATTEN) != 0) {
        return HTTPD_ERR_INVALID;
    }

    for (i = 0; i < conf->file_count; i++) {
        httpd_file *f = conf->files[i];
        sbuf *buf;
        FILE *fp;
        size_t len;
        size_t written;

        if (f == NULL || !f->dirty || f->file_root == NULL) {
            continue;
        }
        buf = sbuf_init(256);
        if (buf == NULL) {
            return HTTPD_ERR_NOMEM;
        }
        hc_serialize_children(f->file_root, buf, 0, 0);
        fp = fopen(sbuf_cstr(f->path), "wb");
        if (fp == NULL) {
            sbuf_kill(buf);
            return HTTPD_ERR_IO;
        }
        len = sbuf_len(buf);
        written = (len > 0) ? fwrite(sbuf_cstr(buf), 1, len, fp) : 0;
        if (written != len || fclose(fp) != 0) {
            sbuf_kill(buf);
            return HTTPD_ERR_IO;
        }
        sbuf_kill(buf);
        f->dirty = 0;
    }
    return HTTPD_OK;
}

static void hc_dump_print_node(FILE *fp, const void *ptr, void *user_ctx)
{
    const httpd_node *n = (const httpd_node *)ptr;
    size_t i;

    (void)user_ctx;

    switch (n->type) {
        case HTTPD_ROOT:
            fprintf(fp, "[ROOT]");
            break;
        case HTTPD_DIRECTIVE:
            fprintf(fp, "%s", sbuf_cstr(n->name));
            for (i = 0; i < n->argc; i++) {
                fprintf(fp, " \"%s\"", sbuf_cstr(n->args[i]));
            }
            fprintf(fp, "  (file#%lu:%lu)",
                    (unsigned long)n->file_id, (unsigned long)n->line_no);
            break;
        case HTTPD_SECTION:
            fprintf(fp, "<%s", sbuf_cstr(n->name));
            for (i = 0; i < n->argc; i++) {
                fprintf(fp, " %s", sbuf_cstr(n->args[i]));
            }
            fprintf(fp, ">  (file#%lu:%lu)",
                    (unsigned long)n->file_id, (unsigned long)n->line_no);
            break;
        case HTTPD_INCLUDE:
            fprintf(fp, "%s \"%s\"  (file#%lu:%lu)",
                    sbuf_cstr(n->name),
                    n->argc > 0 ? sbuf_cstr(n->args[0]) : "",
                    (unsigned long)n->file_id, (unsigned long)n->line_no);
            break;
        case HTTPD_INCLUDED_FILE:
            fprintf(fp, "[FILE#%lu: %s]",
                    (unsigned long)n->file_id,
                    n->raw_text != NULL ? sbuf_cstr(n->raw_text) : "");
            break;
        case HTTPD_COMMENT:
            fprintf(fp, "# %s", n->raw_text != NULL ? sbuf_cstr(n->raw_text) : "");
            break;
        case HTTPD_BLANK:
            fprintf(fp, "(blank)");
            break;
        default:
            fprintf(fp, "(unknown)");
            break;
    }
}

/**
 * @brief Dump a human-readable hierarchical representation of the DOM tree to @p fp.
 *
 * @param conf Configuration handle (NULL-safe).
 * @param fp   Destination output stream (NULL-safe).
 */
void httpd_dump_tree(const httpd_conf *conf, FILE *fp)
{
    if (conf != NULL && conf->tree != NULL && fp != NULL) {
        dom_dump(conf->tree, fp, hc_dump_print_node, NULL);
    }
}