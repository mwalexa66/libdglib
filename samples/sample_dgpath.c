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
 * @file sample_dgpath.c
 * @brief Beginner walkthrough and benchmark for the @c dgpath module.
 *
 * Demonstrates:
 *  1. Explicit-separator path manipulation (narrow @c char): combine, dir,
 *     filename, stem, ext, change_ext, trailing separators, absolute & UNC
 *     detection across both POSIX ('/') and Windows ('\\') conventions.
 *  2. Wide (@c wchar_t, @c _w) path helpers plus Win32 extended-length
 *     @c "\\\\?\\" and @c "\\\\?\\UNC\\" conversion (dg_path_to_extended_w /
 *     dg_path_from_extended_w).
 *  3. Delphi @c TPath-style user & system directory discovery (Home,
 *     Downloads, Documents, Pictures, Desktop, Music, Videos, Config, Cache,
 *     Data, Temp, and Current Working Directory).
 *  4. Filesystem lifecycle: dg_path_mkdir_p() / dg_path_mkdir_p_w(),
 *     dg_path_exists() / file_exists() / dir_exists(), non-empty dg_path_rmdir()
 *     rejection, root-protection guards, and recursive subtree deletion via
 *     dg_path_rmdir_r() and dg_path_rmdir_r_w() (including > MAX_PATH test on
 *     Windows).
 *  5. Path manipulation throughput benchmark (100,000 iterations).
 */

#include "libdglib.h"
#include "dgpath.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DGP_BENCH_ITERS 100000UL

static void dgp_print_w_ascii(const wchar_t *ws)
{
    size_t i;

    if (ws == NULL) {
        fputs("(null)", stdout);
        return;
    }
    putchar('"');
    for (i = 0; ws[i] != (wchar_t)0; i++) {
        unsigned long cp;
        cp = (unsigned long)ws[i];
        if (cp >= 0x20UL && cp < 0x7FUL) {
            putchar((int)cp);
        } else {
            printf("\\u%04lX", cp);
        }
    }
    putchar('"');
}

static int dgp_wstr_eq(const wchar_t *a, const wchar_t *b)
{
    size_t i;

    if (a == NULL || b == NULL) {
        return (a == b) ? 1 : 0;
    }
    i = 0;
    while (a[i] != (wchar_t)0 && b[i] != (wchar_t)0) {
        if (a[i] != b[i]) {
            return 0;
        }
        i++;
    }
    return (a[i] == b[i]) ? 1 : 0;
}

static int dgp_write_dummy_file(const char *path, const char *text)
{
    FILE *fp;

    fp = fopen(path, "wb");
    if (fp == NULL) {
        return -1;
    }
    fputs(text, fp);
    fclose(fp);
    return 0;
}

/* =========================================================================
 * Part 1: Explicit-Separator Path Manipulation (Narrow)
 * ========================================================================= */
static int dgp_part1_narrow(void)
{
    char *s1;
    char *s2;
    char *s3;
    char *s4;
    char *s5;
    char *s6;
    char *s7;
    char *s8;
    int ok;

    printf("=== Part 1: Explicit-Separator Path Manipulation (Narrow) ===\n");
    ok = 1;

    /* POSIX-style explicit '/' separator */
    s1 = dg_path_combine("/opt/navdata", "charts/vtbs.tar.gz", '/');
    s2 = dg_path_get_dir(s1, '/');
    s3 = dg_path_get_filename(s1, '/');
    s4 = dg_path_get_stem(s1, '/');
    s5 = dg_path_get_ext(s1, '/');
    s6 = dg_path_change_ext(s1, "zip", '/');
    printf("POSIX '/': combined = \"%s\"\n", s1);
    printf("  dir=\"%s\" | file=\"%s\" | stem=\"%s\" | ext=\"%s\"\n", s2, s3, s4, s5);
    printf("  change_ext(\"zip\") = \"%s\" | is_abs=%d\n", s6, dg_path_is_absolute(s1, '/'));
    if (strcmp(s1, "/opt/navdata/charts/vtbs.tar.gz") != 0 ||
        strcmp(s2, "/opt/navdata/charts") != 0 ||
        strcmp(s3, "vtbs.tar.gz") != 0 ||
        strcmp(s4, "vtbs.tar") != 0 ||
        strcmp(s5, ".gz") != 0 ||
        strcmp(s6, "/opt/navdata/charts/vtbs.tar.zip") != 0 ||
        dg_path_is_absolute(s1, '/') != 1) {
        ok = 0;
    }
    free(s1); free(s2); free(s3); free(s4); free(s5); free(s6);

    /* Dotfile handling & trailing separators */
    s1 = dg_path_get_stem("/home/alex/.bashrc", '/');
    s2 = dg_path_get_ext("/home/alex/.bashrc", '/');
    s3 = dg_path_add_trailing_sep("/var/log", '/');
    s4 = dg_path_remove_trailing_sep("/var/log///", '/');
    s5 = dg_path_remove_trailing_sep("/", '/');
    printf("Dotfile '.bashrc': stem=\"%s\", ext=\"%s\" | add_sep=\"%s\", rm_sep=\"%s\", root=\"%s\"\n",
           s1, s2, s3, s4, s5);
    if (strcmp(s1, ".bashrc") != 0 || strcmp(s2, "") != 0 ||
        !dg_path_has_trailing_sep(s3, '/') || strcmp(s4, "/var/log") != 0 ||
        strcmp(s5, "/") != 0) {
        ok = 0;
    }
    free(s1); free(s2); free(s3); free(s4); free(s5);

    /* Windows-style explicit '\\' separator + UNC detection */
    s1 = dg_path_combine("\\\\nas01\\flightplans", "routes\\vtbs_vtsp.fpl", '\\');
    s2 = dg_path_get_dir(s1, '\\');
    s3 = dg_path_change_ext(s1, NULL, '\\');
    s7 = dg_path_remove_trailing_sep("C:\\", '\\');
    s8 = dg_path_combine("C:\\base", "D:\\override.bin", '\\');
    printf("Win32 '\\\\': UNC=\"%s\" (is_unc=%d, is_abs=%d)\n",
           s1, dg_path_is_unc(s1, '\\'), dg_path_is_absolute(s1, '\\'));
    printf("  dir=\"%s\" | strip_ext=\"%s\" | root=\"%s\" | abs_override=\"%s\"\n",
           s2, s3, s7, s8);
    if (!dg_path_is_unc(s1, '\\') || !dg_path_is_absolute(s1, '\\') ||
        strcmp(s3, "\\\\nas01\\flightplans\\routes\\vtbs_vtsp") != 0 ||
        strcmp(s7, "C:\\") != 0 || strcmp(s8, "D:\\override.bin") != 0) {
        ok = 0;
    }
    free(s1); free(s2); free(s3); free(s7); free(s8);

    /* Zero-allocation caller-buffer (_buf) verification + size probe + aliasing */
    {
        char b_comb[128], b_dir[128], b_fn[64], b_stem[64], b_ext[32], b_chg[128], b_tr[64];
        wchar_t wb[128], wb_ext[32], wb_strip[128];
        size_t need;

        need = dg_path_combine_buf("/opt/navdata", "charts/vtbs.tar.gz", '/', NULL, 0);
        (void)dg_path_combine_buf("/opt/navdata", "charts/vtbs.tar.gz", '/', b_comb, sizeof(b_comb));
        (void)dg_path_get_dir_buf(b_comb, '/', b_dir, sizeof(b_dir));
        (void)dg_path_get_filename_buf(b_comb, '/', b_fn, sizeof(b_fn));
        (void)dg_path_get_stem_buf(b_comb, '/', b_stem, sizeof(b_stem));
        (void)dg_path_get_ext_buf(b_comb, '/', b_ext, sizeof(b_ext));
        (void)dg_path_change_ext_buf(b_comb, "zip", '/', b_chg, sizeof(b_chg));

        /* In-place aliasing check: out == path */
        (void)dg_path_add_trailing_sep_buf("/var/log", '/', b_tr, sizeof(b_tr));
        (void)dg_path_remove_trailing_sep_buf(b_tr, '/', b_tr, sizeof(b_tr));

        printf("Zero-alloc _buf   : probe=%lu, combined=\"%s\", dir=\"%s\", ext=\"%s\", alias=\"%s\"\n",
               (unsigned long)need, b_comb, b_dir, b_ext, b_tr);

        if (need != strlen(b_comb) ||
            strcmp(b_comb, "/opt/navdata/charts/vtbs.tar.gz") != 0 ||
            strcmp(b_dir, "/opt/navdata/charts") != 0 ||
            strcmp(b_fn, "vtbs.tar.gz") != 0 ||
            strcmp(b_stem, "vtbs.tar") != 0 ||
            strcmp(b_ext, ".gz") != 0 ||
            strcmp(b_chg, "/opt/navdata/charts/vtbs.tar.zip") != 0 ||
            strcmp(b_tr, "/var/log") != 0) {
            ok = 0;
        }

        /* Wide caller-buffer (_buf_w) check */
        (void)dg_path_combine_buf_w(L"C:\\data", L"plan.fpl", (wchar_t)'\\', wb, 128);
        (void)dg_path_get_ext_buf_w(wb, (wchar_t)'\\', wb_ext, 32);
        (void)dg_path_from_extended_buf_w(L"\\\\?\\UNC\\srv\\share\\a.txt", wb_strip, 128);
        if (!dgp_wstr_eq(wb, L"C:\\data\\plan.fpl") ||
            !dgp_wstr_eq(wb_ext, L".fpl") ||
            !dgp_wstr_eq(wb_strip, L"\\\\srv\\share\\a.txt")) {
            ok = 0;
        }
    }

    printf("Narrow path verification: %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Wide (_w) Path Manipulation & Extended-Length UNC Support
 * ========================================================================= */
static int dgp_part2_wide(void)
{
    wchar_t *w1;
    wchar_t *w2;
    wchar_t *w3;
    wchar_t *w_ext;
    wchar_t *w_back;
    int ok;

    printf("\n=== Part 2: Wide (_w) Paths & Extended-Length UNC Support ===\n");
    ok = 1;

    w1 = dg_path_combine_w(L"\\\\fileserver\\navdata", L"charts\\vtbs.pdf", (wchar_t)'\\');
    w2 = dg_path_get_stem_w(w1, (wchar_t)'\\');
    w3 = dg_path_change_ext_w(w1, L".png", (wchar_t)'\\');
    printf("Wide UNC combined : ");
    dgp_print_w_ascii(w1);
    printf(" (is_unc=%d, is_abs=%d)\n",
           dg_path_is_unc_w(w1, (wchar_t)'\\'),
           dg_path_is_absolute_w(w1, (wchar_t)'\\'));
    printf("  stem=");
    dgp_print_w_ascii(w2);
    printf(" | change_ext=");
    dgp_print_w_ascii(w3);
    putchar('\n');
    if (!dg_path_is_unc_w(w1, (wchar_t)'\\') || !dgp_wstr_eq(w2, L"vtbs") ||
        !dgp_wstr_eq(w3, L"\\\\fileserver\\navdata\\charts\\vtbs.png")) {
        ok = 0;
    }

    /* Extended-length promotion & round-trip */
    w_ext = dg_path_to_extended_w(w1);
    w_back = dg_path_from_extended_w(w_ext);
    printf("  to_extended_w   = ");
    dgp_print_w_ascii(w_ext);
    putchar('\n');
    printf("  from_extended_w = ");
    dgp_print_w_ascii(w_back);
    putchar('\n');
    if (w_ext == NULL || w_back == NULL || !dgp_wstr_eq(w_back, w1)) {
        ok = 0;
    }
    free(w1); free(w2); free(w3); free(w_ext); free(w_back);

    /* Drive canonicalization with '..' */
    w_ext = dg_path_to_extended_w(L"C:\\work\\tmp\\..\\data\\log.txt");
    w_back = dg_path_from_extended_w(w_ext);
    printf("  canonical drive = ");
    dgp_print_w_ascii(w_ext);
    printf(" -> stripped = ");
    dgp_print_w_ascii(w_back);
    putchar('\n');
    if (w_ext == NULL || w_back == NULL) {
        ok = 0;
    }
    free(w_ext); free(w_back);

    printf("Wide path verification  : %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: Delphi TPath-Style User & System Directories
 * ========================================================================= */
static int dgp_part3_user_dirs(void)
{
    typedef struct folder_entry {
        const char    *label;
        dg_path_folder id;
    } folder_entry;

    static const folder_entry folders[11] = {
        { "Home",      DG_FOLDER_HOME      },
        { "Downloads", DG_FOLDER_DOWNLOADS },
        { "Documents", DG_FOLDER_DOCUMENTS },
        { "Pictures",  DG_FOLDER_PICTURES  },
        { "Desktop",   DG_FOLDER_DESKTOP   },
        { "Music",     DG_FOLDER_MUSIC     },
        { "Videos",    DG_FOLDER_VIDEOS    },
        { "Config",    DG_FOLDER_CONFIG    },
        { "Cache",     DG_FOLDER_CACHE     },
        { "Data",      DG_FOLDER_DATA      },
        { "Temp",      DG_FOLDER_TEMP      }
    };
    size_t i;
    char *cwd;
    wchar_t *wtemp;
    int ok;

    printf("\n=== Part 3: Delphi TPath-Style User & System Directories ===\n");
    ok = 1;

    cwd = dg_path_get_current_dir();
    printf("  %-10s: %s (exists=%d)\n",
           "CWD", (cwd != NULL) ? cwd : "(null)",
           (cwd != NULL) ? dg_path_dir_exists(cwd) : 0);
    if (cwd == NULL || !dg_path_dir_exists(cwd)) {
        ok = 0;
    }
    free(cwd);

    for (i = 0; i < 11; i++) {
        char *dir;
        dir = dg_path_get_user_dir(folders[i].id);
        printf("  %-10s: %s (dir_exists=%d)\n",
               folders[i].label,
               (dir != NULL) ? dir : "(unavailable)",
               (dir != NULL) ? dg_path_dir_exists(dir) : 0);
        if (folders[i].id == DG_FOLDER_TEMP && (dir == NULL || !dg_path_dir_exists(dir))) {
            ok = 0;
        }
        free(dir);
    }

    /* Quick check of wide shorthand wrapper */
    wtemp = dg_path_get_temp_dir_w();
    if (wtemp == NULL || !dg_path_dir_exists_w(wtemp)) {
        ok = 0;
    }
    free(wtemp);

    printf("User directories check  : %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 4: Filesystem Operations (mkdir_p, rmdir_r, rmdir_r_w & Guards)
 * ========================================================================= */
static int dgp_part4_filesystem(void)
{
    const char *root_dir;
    char *deep_dir;
    char *sib_dir;
    char *f1;
    char *f2;
    char *f3;
    int ok;
    int rc;

    printf("\n=== Part 4: Filesystem Operations (dg_path_mkdir_p & dg_path_rmdir_r) ===\n");
    ok = 1;
    root_dir = "sample_dgpath_sandbox";

    /* Clean up any stale sandbox from a prior interrupted run */
    if (dg_path_dir_exists(root_dir)) {
        (void)dg_path_rmdir_r(root_dir);
    }

    deep_dir = dg_path_combine(root_dir, "level1/level2/deep", '/');
    sib_dir  = dg_path_combine(root_dir, "sibling/nested", '/');
    f1       = dg_path_combine(root_dir, "root_note.txt", '/');
    f2       = dg_path_combine(deep_dir, "deep_payload.dat", '/');
    f3       = dg_path_combine(sib_dir,  "sibling_info.txt", '/');

    if (dg_path_mkdir_p(deep_dir, '/') != 0 ||
        dg_path_mkdir_p(sib_dir, '/') != 0) {
        printf("ERROR: dg_path_mkdir_p failed\n");
        ok = 0;
    }
    if (ok && (dgp_write_dummy_file(f1, "root file\n") != 0 ||
               dgp_write_dummy_file(f2, "deep nested file\n") != 0 ||
               dgp_write_dummy_file(f3, "sibling file\n") != 0)) {
        printf("ERROR: failed creating test files\n");
        ok = 0;
    }

    printf("Created subtree \"%s\": dir_exists=%d, deep_file_exists=%d\n",
           root_dir, dg_path_dir_exists(deep_dir), dg_path_file_exists(f2));
    if (!dg_path_dir_exists(deep_dir) || !dg_path_file_exists(f2) ||
        dg_path_file_exists(deep_dir) != 0) {
        ok = 0;
    }

    /* Non-empty directory must fail dg_path_rmdir() */
    rc = dg_path_rmdir(root_dir);
    printf("dg_path_rmdir(non-empty)      -> rc=%d (expected -1)\n", rc);
    if (rc != -1) {
        ok = 0;
    }

    /* Safety guards: '.', '..', and filesystem roots must be refused */
    if (dg_path_rmdir_r(".") != -1 ||
        dg_path_rmdir_r("..") != -1 ||
        dg_path_rmdir_r("/") != -1) {
        ok = 0;
    }
#if defined(_WIN32) || defined(_WIN64)
    if (dg_path_rmdir_r("C:\\") != -1 || dg_path_rmdir_r(".\\") != -1) {
        ok = 0;
    }
#endif
    printf("Safety guards ('.', '..', root) refused recursive delete: OK\n");

    /* Recursive subtree removal (counterpart of dg_path_mkdir_p) */
    rc = dg_path_rmdir_r(root_dir);
    printf("dg_path_rmdir_r(\"%s\") -> rc=%d, exists_after=%d\n",
           root_dir, rc, dg_path_exists(root_dir));
    if (rc != 0 || dg_path_exists(root_dir) != 0) {
        ok = 0;
    }

    /* Removing a non-existent directory cleanly returns -1 */
    if (dg_path_rmdir_r(root_dir) != -1) {
        ok = 0;
    }

    free(deep_dir); free(sib_dir); free(f1); free(f2); free(f3);

    /* Wide recursive subtree test (including long >260-char path on Windows!) */
    {
        const wchar_t *wroot = L"sample_dgpath_wsandbox";
        wchar_t *wdeep;
        wchar_t *wseg;
        wchar_t *wnext;
        int depth;

        if (dg_path_dir_exists_w(wroot)) {
            (void)dg_path_rmdir_r_w(wroot);
        }

        wdeep = dg_path_combine_w(wroot, L"sub_alpha", DG_PATH_SEP_W);
        wseg  = L"segment_0123456789_0123456789_0123456789";
        for (depth = 0; depth < 7; depth++) {
            wnext = dg_path_combine_w(wdeep, wseg, DG_PATH_SEP_W);
            free(wdeep);
            wdeep = wnext;
        }

        rc = dg_path_mkdir_p_w(wdeep, DG_PATH_SEP_W);
        if (rc != 0 || !dg_path_dir_exists_w(wdeep)) {
            ok = 0;
        }
        printf("Wide deep subtree (>280 chars): mkdir_p_w rc=%d, dir_exists_w=%d\n",
               rc, dg_path_dir_exists_w(wdeep));

        rc = dg_path_rmdir_r_w(wroot);
        printf("dg_path_rmdir_r_w(wide tree)  -> rc=%d, exists_w_after=%d\n",
               rc, dg_path_exists_w(wroot));
        if (rc != 0 || dg_path_exists_w(wroot) != 0) {
            ok = 0;
        }
        free(wdeep);
    }

    printf("Filesystem verification : %s\n", ok ? "OK" : "FAILED");
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 5: Path Composition & Decomposition Throughput Benchmark
 * ========================================================================= */
static int dgp_part5_benchmark(void)
{
    unsigned long i;
    dg_dt_u64 t0;
    double ms;
    size_t checksum;

    printf("\n=== Part 5: Path Manipulation Benchmark (%lu iterations) ===\n",
           DGP_BENCH_ITERS);

    checksum = 0;
    t0 = dg_dt_tick_us64();
    for (i = 0; i < DGP_BENCH_ITERS; i++) {
        char *full;
        char *dir;
        char *stem;
        char *alt;

        full = dg_path_combine("/var/lib/dglib/cache", "2026/route_vtbs_vtsp.json", '/');
        dir  = dg_path_get_dir(full, '/');
        stem = dg_path_get_stem(full, '/');
        alt  = dg_path_change_ext(full, ".bak", '/');

        checksum += strlen(dir) + strlen(stem) + strlen(alt);

        free(full);
        free(dir);
        free(stem);
        free(alt);
    }
    ms = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("  combine + dir + stem + change_ext (400k malloc/free): %.3f ms | %.0f iter/s (sum=%lu)\n",
           ms,
           (ms > 0.0) ? ((double)DGP_BENCH_ITERS * 1000.0 / ms) : 0.0,
           (unsigned long)(checksum & 0xFFFFUL));

    return 0;
}

int dgpath_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    int rc;

    (void)argc;
    (void)argv;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    rc = 0;
    if (dgp_part1_narrow() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgp_part2_wide() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgp_part3_user_dirs() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgp_part4_filesystem() != 0) {
        rc = -1;
    }
    if (rc == 0 && dgp_part5_benchmark() != 0) {
        rc = -1;
    }

    printf("\n[Benchmark] dgpath_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return dgpath_test(argc, argv);
}
#endif
