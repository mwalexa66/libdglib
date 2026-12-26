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

#include "config.h"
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
    p = (char *)malloc(n);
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
        free(list[i]);
    }
    free(list);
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
        list = (char **)malloc(sizeof(char *));
        if (list == NULL) {
            return -1;
        }
        list[0] = sq_strdup(pattern);
        if (list[0] == NULL) {
            free(list);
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
                            char **nl = (char **)realloc(list, ncap * sizeof(char *));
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
                            char **nl = (char **)realloc(list, ncap * sizeof(char *));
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
static size_t sq_ci_hash(const void *key)
{
    const char *s = (const char *)key;
    size_t h = 0;
    size_t g;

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

static int sq_ci_cmp(const void *a, const void *b)
{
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
    n->args = (sbuf **)calloc(argc, sizeof(sbuf *));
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
            free(n->args);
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
        free(n->args);
    }
    if (n->raw_text != NULL) {
        sbuf_kill(n->raw_text);
    }
    if (n->inline_comment != NULL) {
        sbuf_kill(n->inline_comment);
    }
    dom_freenode(n);
}

static squid_file *sq_register_file(squid_conf *conf, const char *path, size_t depth)
{
    squid_file *f;

    if (conf->file_count == conf->file_cap) {
        size_t ncap = (conf->file_cap > 0) ? (conf->file_cap * 2) : 8;
        squid_file **nf = (squid_file **)realloc(conf->files, ncap * sizeof(squid_file *));
        if (nf == NULL) {
            return NULL;
        }
        conf->files = nf;
        conf->file_cap = ncap;
    }
    f = (squid_file *)calloc(1, sizeof(squid_file));
    if (f == NULL) {
        return NULL;
    }
    f->file_id = conf->file_count;
    f->path = sbuf_from_cstr(path != NULL ? path : "<memory>");
    if (f->path == NULL) {
        free(f);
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
        dom_kill(conf->tree, squid_freenode, NULL);
    }
    if (conf->files != NULL) {
        for (i = 0; i < conf->file_count; i++) {
            if (conf->files[i] != NULL) {
                sbuf_kill(conf->files[i]->path);
                free(conf->files[i]);
            }
        }
        free(conf->files);
    }
    free(conf);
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
    free(args);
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
            sbuf **nl = (sbuf **)realloc(list, ncap * sizeof(sbuf *));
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
        char **ns = (char **)realloc(st->active_paths, ncap * sizeof(char *));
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
        free(st->active_paths[idx]);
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
        free(st->active_paths[i]);
    }
    free(st->active_paths);
    st->active_paths = NULL;
    st->active_count = 0;
    st->active_cap = 0;
}
