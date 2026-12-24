/******************************************************************************
 * MIT License
 * Dogging God 89 Library (c) 1989-2026 Dogging God in Thailand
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
 * @file sample_dgdirlist.c
 * @brief Demonstration and Valgrind-clean test suite for @c dgdirlist
 *        (iterative @c ls / @c find directory listing, wildcards, sorting,
 *        subtree pruning, early stop, and narrow + Unicode @c _w callbacks).
 */

#include "libdglib.h"
#include "dgdirlist.h"
#include "dgpath.h"
#include "cconv.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct list_ctx {
    size_t dirs;
    size_t files;
    size_t max_files_stop;
    int    skip_sub_b;
    int    verbose;
    int    order_ok;
    char   prev_name[64];
} list_ctx;

static int write_dummy_file(const char *path, size_t nbytes)
{
    FILE *fp = fopen(path, "wb");
    size_t i;
    if (fp == NULL) {
        return 0;
    }
    for (i = 0; i < nbytes; i++) {
        fputc((int)('A' + (i % 26)), fp);
    }
    fclose(fp);
    return 1;
}

static int on_dir_cb(const dg_dirlist_entry *entry, void *user_ctx)
{
    list_ctx *ctx = (list_ctx *)user_ctx;
    char mbuf[16];

    ctx->dirs++;
    if (ctx->verbose) {
        dg_dirlist_format_mode(entry->mode, mbuf);
        printf("    %s  %7s  [d=%u] %s/\n",
               mbuf, "<DIR>", (unsigned int)entry->depth, entry->name);
    }
    if (ctx->skip_sub_b && strcmp(entry->name, "subB") == 0) {
        return DG_DIRLIST_SKIP_DIR;
    }
    return DG_DIRLIST_CONTINUE;
}

static int on_file_cb(const dg_dirlist_entry *entry, void *user_ctx)
{
    list_ctx *ctx = (list_ctx *)user_ctx;
    char mbuf[16];
    char sbuf_str[16];

    ctx->files++;
    if (ctx->prev_name[0] != '\0' && strcmp(ctx->prev_name, entry->name) > 0) {
        ctx->order_ok = 0;
    }
    if (strlen(entry->name) < sizeof(ctx->prev_name)) {
        strcpy(ctx->prev_name, entry->name);
    }
    if (ctx->verbose) {
        dg_dirlist_format_mode(entry->mode, mbuf);
        dg_dirlist_format_size(entry->size, sbuf_str, sizeof(sbuf_str));
        printf("    %s  %7s  [d=%u] %s\n",
               mbuf, sbuf_str, (unsigned int)entry->depth, entry->name);
    }
    if (ctx->max_files_stop > 0 && ctx->files >= ctx->max_files_stop) {
        return DG_DIRLIST_STOP;
    }
    return DG_DIRLIST_CONTINUE;
}

static int on_dir_cb_w(const dg_dirlist_entry_w *entry, void *user_ctx)
{
    list_ctx *ctx = (list_ctx *)user_ctx;
    (void)entry;
    ctx->dirs++;
    return DG_DIRLIST_CONTINUE;
}

static int on_file_cb_w(const dg_dirlist_entry_w *entry, void *user_ctx)
{
    list_ctx *ctx = (list_ctx *)user_ctx;
    (void)entry;
    ctx->files++;
    return DG_DIRLIST_CONTINUE;
}

int dgdirlist_test(int argc, char *argv[])
{
    int fails = 0;
    char *tmp_dir = NULL;
    char *root = NULL;
    char *p = NULL;
    wchar_t *root_w = NULL;
    dg_dirlist_options opts;
    dg_dirlist_options_w opts_w;
    dg_dirlist_stats stats;
    list_ctx ctx;

    (void)argc;
    (void)argv;

    printf("=== dgdirlist: Iterative Directory Listing, Wildcards & Unicode (_w) ===\n");

    /* 1. Wildcard matcher unit tests (narrow & wide) */
    if (!dg_dirlist_match("*.c", "dgdirlist.c", 0) ||
        dg_dirlist_match("*.c", "dgdirlist.C", 0) ||
        !dg_dirlist_match("*.c", "dgdirlist.C", 1) ||
        !dg_dirlist_match("[a-d]*_?.h", "b_test_1.h", 0) ||
        dg_dirlist_match("[!0-9]*", "9file.txt", 0) ||
        !dg_dirlist_match("a*b*c", "axxxbyyyc", 0) ||
        !dg_dirlist_match_w(L"*.TXT", L"readme.txt", 1) ||
        dg_dirlist_match_w(L"*.TXT", L"readme.txt", 0)) {
        printf("  [FAIL] Wildcard glob matcher failed!\n");
        fails++;
    } else {
        printf("  [PASS] Narrow & wide wildcard matcher (*, ?, [a-z], [!0-9], icase)\n");
    }

    /* Build deterministic temporary directory tree */
    tmp_dir = dg_path_get_user_dir(DG_FOLDER_TEMP);
    if (tmp_dir == NULL) {
        printf("  [FAIL] Unable to resolve temp directory!\n");
        return 1;
    }
    root = dg_path_combine(tmp_dir, "dgdirlist_sample_tree", DG_PATH_SEP);
    free(tmp_dir);
    if (root == NULL) {
        printf("  [FAIL] Out of memory building temp path!\n");
        return 1;
    }

    /* Clean any stale leftover tree and recreate cleanly */
    dg_path_rmdir_r(root);
    p = dg_path_combine(root, "subA/deep", '/');
    dg_path_mkdir_p(p, '/');
    free(p);
    p = dg_path_combine(root, "subB", '/');
    dg_path_mkdir_p(p, '/');
    free(p);
    p = dg_path_combine(root, ".hidden_dir", '/');
    dg_path_mkdir_p(p, '/');
    free(p);

    /* Populate files */
    p = dg_path_combine(root, "zeta.c", DG_PATH_SEP);     write_dummy_file(p, 120);  free(p);
    p = dg_path_combine(root, "alpha.c", DG_PATH_SEP);    write_dummy_file(p, 2048); free(p);
    p = dg_path_combine(root, "readme.TXT", DG_PATH_SEP); write_dummy_file(p, 512);  free(p);
    p = dg_path_combine(root, ".secret", DG_PATH_SEP);    write_dummy_file(p, 32);   free(p);
    p = dg_path_combine(root, "subA/mod.c", '/');         write_dummy_file(p, 300);  free(p);
    p = dg_path_combine(root, "subA/deep/leaf.h", '/');   write_dummy_file(p, 400);  free(p);
    p = dg_path_combine(root, "subB/skipme.c", '/');      write_dummy_file(p, 500);  free(p);
    p = dg_path_combine(root, ".hidden_dir/h.c", '/');    write_dummy_file(p, 64);   free(p);

    /* 2. Non-recursive ls -l sorted by name (dirs first), default hides dotfiles */
    memset(&ctx, 0, sizeof(ctx));
    ctx.verbose  = 1;
    ctx.order_ok = 1;
    dg_dirlist_options_init(&opts);
    opts.flags    = DG_DIRLIST_DIRS_FIRST | DG_DIRLIST_SORT_NAME;
    opts.on_dir   = on_dir_cb;
    opts.on_file  = on_file_cb;
    opts.user_ctx = &ctx;

    printf("  Listing %s (non-recursive, dirs-first, name-sorted):\n", root);
    if (!dg_dirlist_scan(root, &opts, &stats) ||
        ctx.dirs != 2 || ctx.files != 3 || !ctx.order_ok ||
        stats.total_bytes != (dg_dl_u64)(120 + 2048 + 512)) {
        printf("  [FAIL] Non-recursive listing mismatch (dirs=%u files=%u bytes=%lu)\n",
               (unsigned int)ctx.dirs, (unsigned int)ctx.files, (unsigned long)stats.total_bytes);
        fails++;
    } else {
        printf("  [PASS] Non-recursive ls -l (%u dirs, %u files, %lu bytes)\n",
               (unsigned int)ctx.dirs, (unsigned int)ctx.files, (unsigned long)stats.total_bytes);
    }

    /* 3. Recursive *.c wildcard + SKIP_DIR pruning of subB */
    memset(&ctx, 0, sizeof(ctx));
    ctx.skip_sub_b = 1;
    dg_dirlist_options_init(&opts);
    opts.flags    = DG_DIRLIST_RECURSIVE | DG_DIRLIST_SORT_NAME;
    opts.pattern  = "*.c";
    opts.on_dir   = on_dir_cb;
    opts.on_file  = on_file_cb;
    opts.user_ctx = &ctx;

    if (!dg_dirlist_scan(root, &opts, &stats) ||
        stats.files_matched != 3 || stats.dirs_visited != 3) {
        printf("  [FAIL] Recursive *.c + SKIP_DIR(subB) expected 3 files / 3 visited dirs, got %u / %u\n",
               (unsigned int)stats.files_matched, (unsigned int)stats.dirs_visited);
        fails++;
    } else {
        printf("  [PASS] Recursive *.c + DG_DIRLIST_SKIP_DIR('subB'): %u files across %u visited dirs\n",
               (unsigned int)stats.files_matched, (unsigned int)stats.dirs_visited);
    }

    /* 4. Recursive SHOW_HIDDEN + ICASE wildcard (*.txt) */
    memset(&ctx, 0, sizeof(ctx));
    dg_dirlist_options_init(&opts);
    opts.flags    = DG_DIRLIST_RECURSIVE | DG_DIRLIST_SHOW_HIDDEN | DG_DIRLIST_ICASE;
    opts.pattern  = "*.txt";
    opts.on_file  = on_file_cb;
    opts.user_ctx = &ctx;

    if (!dg_dirlist_scan(root, &opts, &stats) || stats.files_matched != 1) {
        printf("  [FAIL] ICASE *.txt expected 1 file, got %u\n", (unsigned int)stats.files_matched);
        fails++;
    } else {
        printf("  [PASS] Recursive SHOW_HIDDEN + ICASE '*.txt' matched %u file\n",
               (unsigned int)stats.files_matched);
    }

    /* 5. Recursive max_depth = 2 (depth 0 & 1 only, skips subA/deep at depth 2) */
    memset(&ctx, 0, sizeof(ctx));
    dg_dirlist_options_init(&opts);
    opts.flags     = DG_DIRLIST_RECURSIVE;
    opts.max_depth = 2;
    opts.on_file   = on_file_cb;
    opts.user_ctx  = &ctx;

    if (!dg_dirlist_scan(root, &opts, &stats) || stats.files_matched != 5) {
        printf("  [FAIL] max_depth=2 expected 5 files, got %u\n", (unsigned int)stats.files_matched);
        fails++;
    } else {
        printf("  [PASS] max_depth=2 bounded traversal (%u files, skipped depth>=2)\n",
               (unsigned int)stats.files_matched);
    }

    /* 6. Early abort via DG_DIRLIST_STOP after 2 files (must free all pending stack frames!) */
    memset(&ctx, 0, sizeof(ctx));
    ctx.max_files_stop = 2;
    dg_dirlist_options_init(&opts);
    opts.flags    = DG_DIRLIST_RECURSIVE;
    opts.on_file  = on_file_cb;
    opts.user_ctx = &ctx;

    if (!dg_dirlist_scan(root, &opts, &stats) || !stats.aborted || ctx.files != 2) {
        printf("  [FAIL] DG_DIRLIST_STOP abort failed (aborted=%d files=%u)\n",
               stats.aborted, (unsigned int)ctx.files);
        fails++;
    } else {
        printf("  [PASS] DG_DIRLIST_STOP clean early abort after %u files\n",
               (unsigned int)ctx.files);
    }

    /* 7. Unicode _w recursive scan (FindFirstFileW/FindNextFileW on Windows, UTF-8 bridge on POSIX) */
    root_w = dg_utf8_towchar(root, DG_CCONV_NT, NULL, CCONV_REPLACE);
    if (root_w == NULL) {
        printf("  [FAIL] Failed to convert root path to wchar_t!\n");
        fails++;
    } else {
        memset(&ctx, 0, sizeof(ctx));
        dg_dirlist_options_init_w(&opts_w);
        opts_w.flags    = DG_DIRLIST_RECURSIVE | DG_DIRLIST_SHOW_HIDDEN | DG_DIRLIST_SORT_SIZE | DG_DIRLIST_SORT_DESC;
        opts_w.pattern  = L"*.c";
        opts_w.on_dir   = on_dir_cb_w;
        opts_w.on_file  = on_file_cb_w;
        opts_w.user_ctx = &ctx;

        if (!dg_dirlist_scan_w(root_w, &opts_w, &stats) ||
            stats.files_matched != 5 || stats.dirs_visited != 5) {
            printf("  [FAIL] dg_dirlist_scan_w (*.c + hidden) expected 5 files / 5 dirs, got %u / %u\n",
                   (unsigned int)stats.files_matched, (unsigned int)stats.dirs_visited);
            fails++;
        } else {
            printf("  [PASS] Unicode dg_dirlist_scan_w (*.c + hidden, size-desc): %u files, %u dirs, %lu bytes\n",
                   (unsigned int)stats.files_matched, (unsigned int)stats.dirs_visited,
                   (unsigned long)stats.total_bytes);
        }
        dg_cconv_free(root_w);
    }

    /* 8. Convenience one-liner + nonexistent path rejection */
    memset(&ctx, 0, sizeof(ctx));
    if (!dg_dirlist_list(root, "*.h", DG_DIRLIST_RECURSIVE, NULL, on_file_cb, &ctx) ||
        ctx.files != 1) {
        printf("  [FAIL] dg_dirlist_list convenience wrapper failed (files=%u)\n",
               (unsigned int)ctx.files);
        fails++;
    }
    if (dg_dirlist_scan("__nonexistent_dgdirlist_path_xyz__", NULL, &stats) != 0) {
        printf("  [FAIL] Nonexistent root directory should return 0!\n");
        fails++;
    } else {
        printf("  [PASS] Convenience dg_dirlist_list() & nonexistent root handling verified\n");
    }

    /* Cleanup temporary tree */
    dg_path_rmdir_r(root);
    free(root);

    printf("dgdirlist summary: %s (failures=%d)\n", (fails == 0) ? "ALL PASS" : "FAILED", fails);
    return (fails == 0) ? 0 : 1;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    int rc;
    dg_alloc_init();
    rc = dgdirlist_test(argc, argv);
    dglib_shutdown();
    return rc;
}
#endif
