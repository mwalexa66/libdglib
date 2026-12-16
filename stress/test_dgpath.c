/*
 * Strict ANSI C89 unit and Valgrind test suite for dgpath.h / dgpath.c.
 * Verifies every returned pointer is cleanly released with plain free().
 */
#include "libdglib.h"
#include "dgpath.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(_WIN32) || defined(_WIN64)
#  ifndef WIN32_LEAN_AND_MEAN
#    define WIN32_LEAN_AND_MEAN
#  endif
#  include <windows.h>
#endif

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, msg) do { \
    if (cond) { \
        g_pass++; \
    } else { \
        g_fail++; \
        fprintf(stderr, "FAIL [%s:%d]: %s\n", __FILE__, __LINE__, (msg)); \
    } \
} while (0)

static int wc_eq(const wchar_t *a, const wchar_t *b)
{
    size_t i = 0;
    if (a == NULL || b == NULL) {
        return (a == b) ? 1 : 0;
    }
    while (a[i] != (wchar_t)0 && b[i] != (wchar_t)0) {
        if (a[i] != b[i]) {
            return 0;
        }
        i++;
    }
    return (a[i] == b[i]) ? 1 : 0;
}

static void test_narrow_path_ops(void)
{
    char *s;

    /* Combine with explicit '/' and explicit '\\' */
    s = dg_path_combine("/usr/local", "bin", '/');
    CHECK(s != NULL && strcmp(s, "/usr/local/bin") == 0, "combine '/' basic");
    free(s);

    s = dg_path_combine("/usr/local///", "bin", '/');
    CHECK(s != NULL && strcmp(s, "/usr/local/bin") == 0, "combine '/' dedup trailing");
    free(s);

    s = dg_path_combine("/usr/local", "/etc/hosts", '/');
    CHECK(s != NULL && strcmp(s, "/etc/hosts") == 0, "combine '/' rooted p2 wins");
    free(s);

    s = dg_path_combine("C:\\Users\\alex\\", "Downloads", '\\');
    CHECK(s != NULL && strcmp(s, "C:\\Users\\alex\\Downloads") == 0, "combine '\\' Win32");
    free(s);

    s = dg_path_combine("C:\\", "Windows", '\\');
    CHECK(s != NULL && strcmp(s, "C:\\Windows") == 0, "combine '\\' drive root");
    free(s);

    s = dg_path_combine("", "rel.txt", '/');
    CHECK(s != NULL && strcmp(s, "rel.txt") == 0, "combine empty p1");
    free(s);

    /* Get dir, filename, stem, ext, change_ext */
    s = dg_path_get_dir("/a/b/file.txt", '/');
    CHECK(s != NULL && strcmp(s, "/a/b") == 0, "get_dir POSIX");
    free(s);

    s = dg_path_get_dir("/file.txt", '/');
    CHECK(s != NULL && strcmp(s, "/") == 0, "get_dir root '/'");
    free(s);

    s = dg_path_get_dir("C:\\file.txt", '\\');
    CHECK(s != NULL && strcmp(s, "C:\\") == 0, "get_dir Win32 root 'C:\\'");
    free(s);

    s = dg_path_get_dir("justfile.txt", '/');
    CHECK(s != NULL && strcmp(s, "") == 0, "get_dir no sep -> empty");
    free(s);

    s = dg_path_get_filename("/a/b/archive.tar.gz", '/');
    CHECK(s != NULL && strcmp(s, "archive.tar.gz") == 0, "get_filename");
    free(s);

    s = dg_path_get_ext("/a/b/archive.tar.gz", '/');
    CHECK(s != NULL && strcmp(s, ".gz") == 0, "get_ext multi-dot");
    free(s);

    s = dg_path_get_stem("/a/b/archive.tar.gz", '/');
    CHECK(s != NULL && strcmp(s, "archive.tar") == 0, "get_stem multi-dot");
    free(s);

    s = dg_path_get_ext("/dir.v1/readme", '/');
    CHECK(s != NULL && strcmp(s, "") == 0, "get_ext ignores dot in parent dir");
    free(s);

    s = dg_path_get_ext("/home/.bashrc", '/');
    CHECK(s != NULL && strcmp(s, "") == 0, "get_ext dotfile has no ext");
    free(s);

    s = dg_path_get_stem("/home/.bashrc", '/');
    CHECK(s != NULL && strcmp(s, ".bashrc") == 0, "get_stem dotfile preserved");
    free(s);

    s = dg_path_change_ext("/a/b/doc.txt", "md", '/');
    CHECK(s != NULL && strcmp(s, "/a/b/doc.md") == 0, "change_ext auto-dot");
    free(s);

    s = dg_path_change_ext("/a/b/doc.txt", "", '/');
    CHECK(s != NULL && strcmp(s, "/a/b/doc") == 0, "change_ext strip ext");
    free(s);

    /* Trailing separator helpers */
    CHECK(dg_path_has_trailing_sep("/a/b/", '/') == 1 &&
          dg_path_has_trailing_sep("/a/b", '/') == 0 &&
          dg_path_is_absolute("/a/b", '/') == 1 &&
          dg_path_is_absolute("C:\\foo", '\\') == 1 &&
          dg_path_is_absolute("rel\\foo", '\\') == 0, "has_trailing_sep & is_absolute");

    s = dg_path_add_trailing_sep("/a/b", '/');
    CHECK(s != NULL && strcmp(s, "/a/b/") == 0, "add_trailing_sep adds '/'");
    free(s);

    s = dg_path_add_trailing_sep("/a/b/", '/');
    CHECK(s != NULL && strcmp(s, "/a/b/") == 0, "add_trailing_sep idempotent");
    free(s);

    s = dg_path_remove_trailing_sep("/a/b///", '/');
    CHECK(s != NULL && strcmp(s, "/a/b") == 0, "remove_trailing_sep strips multiple");
    free(s);

    s = dg_path_remove_trailing_sep("/", '/');
    CHECK(s != NULL && strcmp(s, "/") == 0, "remove_trailing_sep preserves '/'");
    free(s);

    s = dg_path_remove_trailing_sep("C:\\", '\\');
    CHECK(s != NULL && strcmp(s, "C:\\") == 0, "remove_trailing_sep preserves 'C:\\'");
    free(s);
}

static void test_wide_path_ops(void)
{
    wchar_t *w;

    w = dg_path_combine_w(L"C:\\Users\\alex\\", L"Pictures", L'\\');
    CHECK(w != NULL && wc_eq(w, L"C:\\Users\\alex\\Pictures"), "combine_w");
    free(w);

    w = dg_path_get_dir_w(L"/var/log/app.log", L'/');
    CHECK(w != NULL && wc_eq(w, L"/var/log"), "get_dir_w");
    free(w);

    w = dg_path_get_filename_w(L"/var/log/app.log", L'/');
    CHECK(w != NULL && wc_eq(w, L"app.log"), "get_filename_w");
    free(w);

    w = dg_path_get_ext_w(L"/var/log/app.log", L'/');
    CHECK(w != NULL && wc_eq(w, L".log"), "get_ext_w");
    free(w);

    w = dg_path_get_stem_w(L"/var/log/app.log", L'/');
    CHECK(w != NULL && wc_eq(w, L"app"), "get_stem_w");
    free(w);

    w = dg_path_change_ext_w(L"/var/log/app.log", L".bak", L'/');
    CHECK(w != NULL && wc_eq(w, L"/var/log/app.bak"), "change_ext_w");
    free(w);

    w = dg_path_add_trailing_sep_w(L"C:\\Temp", L'\\');
    CHECK(w != NULL && wc_eq(w, L"C:\\Temp\\") && dg_path_has_trailing_sep_w(w, L'\\') == 1,
          "add_trailing_sep_w");
    free(w);

    w = dg_path_remove_trailing_sep_w(L"C:\\Temp\\\\", L'\\');
    CHECK(w != NULL && wc_eq(w, L"C:\\Temp"), "remove_trailing_sep_w");
    free(w);
}

static void test_filesystem_and_user_dirs(void)
{
    char *tmp;
    char *base;
    char *mid;
    char *leaf;
    char *fpath;
    FILE *fp;
    wchar_t *wtmp;
    wchar_t *wbase;
    wchar_t *wleaf;
    int f;

    /* 1. User & system directories (both narrow and wide, all freed with free()) */
    for (f = (int)DG_FOLDER_HOME; f <= (int)DG_FOLDER_TEMP; f++) {
        char *d = dg_path_get_user_dir((dg_path_folder)f);
        wchar_t *wd = dg_path_get_user_dir_w((dg_path_folder)f);
        CHECK(d != NULL && d[0] != '\0' && wd != NULL && wd[0] != (wchar_t)0,
              "user_dir narrow & wide non-empty");
        free(d);
        free(wd);
    }

    {
        char *cwd = dg_path_get_current_dir();
        wchar_t *wcwd = dg_path_get_current_dir_w();
        char *home = dg_path_get_home_dir();
        char *dl   = dg_path_get_downloads_dir();
        char *pic  = dg_path_get_pictures_dir();
        char *cfg  = dg_path_get_config_dir();
        CHECK(cwd != NULL && dg_path_dir_exists(cwd) == 1 && wcwd != NULL &&
              dg_path_dir_exists_w(wcwd) == 1, "current_dir exists (narrow & wide)");
        CHECK(home != NULL && dl != NULL && pic != NULL && cfg != NULL,
              "shorthand getters (home/downloads/pictures/config)");
        free(cwd);
        free(wcwd);
        free(home);
        free(dl);
        free(pic);
        free(cfg);
    }

    /* 2. Narrow mkdir_p + file_exists / dir_exists / exists + cleanup */
    tmp = dg_path_get_temp_dir();
    CHECK(tmp != NULL && dg_path_dir_exists(tmp) == 1, "temp dir exists");
    if (tmp != NULL) {
        base  = dg_path_combine(tmp, "dgpath_ut_root", DG_PATH_SEP);
        mid   = dg_path_combine(base, "sub1", DG_PATH_SEP);
        leaf  = dg_path_combine(mid, "sub2", DG_PATH_SEP);
        fpath = dg_path_combine(leaf, "probe.txt", DG_PATH_SEP);

        CHECK(dg_path_mkdir_p(leaf, DG_PATH_SEP) == 0, "dg_path_mkdir_p creates nested tree");
        CHECK(dg_path_mkdir_p(leaf, DG_PATH_SEP) == 0, "dg_path_mkdir_p idempotent on existing");
        CHECK(dg_path_exists(leaf) == 1 && dg_path_dir_exists(leaf) == 1 &&
              dg_path_file_exists(leaf) == 0, "dir_exists=1, file_exists=0 on directory");

        fp = fopen(fpath, "wb");
        CHECK(fp != NULL, "create probe file inside created dir");
        if (fp != NULL) {
            fputs("ok", fp);
            fclose(fp);
        }
        CHECK(dg_path_exists(fpath) == 1 && dg_path_file_exists(fpath) == 1 &&
              dg_path_dir_exists(fpath) == 0, "file_exists=1, dir_exists=0 on regular file");

        (void)remove(fpath);
        CHECK(dg_path_file_exists(fpath) == 0, "file_exists=0 after remove");
        CHECK(dg_path_rmdir(leaf) == 0 && dg_path_rmdir(mid) == 0 &&
              dg_path_rmdir(base) == 0 && dg_path_dir_exists(base) == 0,
              "rmdir cleans up nested dirs");

        free(fpath);
        free(leaf);
        free(mid);
        free(base);
        free(tmp);
    }

    /* 3. Wide mkdir_p_w + dir_exists_w + rmdir_w */
    wtmp = dg_path_get_temp_dir_w();
    if (wtmp != NULL) {
        wbase = dg_path_combine_w(wtmp, L"dgpath_ut_wroot", DG_PATH_SEP_W);
        wleaf = dg_path_combine_w(wbase, L"wsub", DG_PATH_SEP_W);
        CHECK(dg_path_mkdir_p_w(wleaf, DG_PATH_SEP_W) == 0 &&
              dg_path_dir_exists_w(wleaf) == 1 &&
              dg_path_file_exists_w(wleaf) == 0, "wide mkdir_p_w & dir_exists_w");
        CHECK(dg_path_rmdir_w(wleaf) == 0 && dg_path_rmdir_w(wbase) == 0 &&
              dg_path_dir_exists_w(wbase) == 0, "wide rmdir_w cleanup");
        free(wleaf);
        free(wbase);
        free(wtmp);
    }
}

static void test_unc_and_extended_paths(void)
{
    char *s;
    wchar_t *w;
    wchar_t *w2;
    size_t i;
    wchar_t *huge;
    size_t huge_len;

    /* Narrow & wide UNC detection */
    CHECK(dg_path_is_unc("\\\\server\\share\\file.txt", '\\') == 1, "is_unc standard");
    CHECK(dg_path_is_unc("\\\\?\\UNC\\server\\share\\file.txt", '\\') == 1, "is_unc extended");
    CHECK(dg_path_is_unc("\\\\?\\C:\\dir\\file.txt", '\\') == 0, "is_unc false on \\\\?\\C:\\");
    CHECK(dg_path_is_unc("C:\\dir\\file.txt", '\\') == 0, "is_unc false on drive path");
    CHECK(dg_path_is_unc("/usr/bin", '/') == 0, "is_unc false on POSIX");

    CHECK(dg_path_is_unc_w(L"\\\\server\\share\\dir", L'\\') == 1, "is_unc_w standard");
    CHECK(dg_path_is_unc_w(L"\\\\?\\UNC\\server\\share\\dir", L'\\') == 1, "is_unc_w extended");
    CHECK(dg_path_is_unc_w(L"\\\\?\\C:\\dir", L'\\') == 0, "is_unc_w false on \\\\?\\C:\\");

    /* UNC & extended root preservation in get_dir / remove_trailing_sep / combine */
    s = dg_path_remove_trailing_sep("\\\\server\\share\\", '\\');
    CHECK(s != NULL && strcmp(s, "\\\\server\\share\\") == 0, "remove_trailing_sep preserves UNC root");
    free(s);

    s = dg_path_get_dir("\\\\server\\share\\file.txt", '\\');
    CHECK(s != NULL && strcmp(s, "\\\\server\\share\\") == 0, "get_dir UNC root");
    free(s);

    w = dg_path_remove_trailing_sep_w(L"\\\\?\\C:\\", L'\\');
    CHECK(w != NULL && wc_eq(w, L"\\\\?\\C:\\"), "remove_trailing_sep_w preserves \\\\?\\C:\\");
    free(w);

    w = dg_path_remove_trailing_sep_w(L"\\\\?\\UNC\\srv\\sh\\", L'\\');
    CHECK(w != NULL && wc_eq(w, L"\\\\?\\UNC\\srv\\sh\\"), "remove_trailing_sep_w preserves \\\\?\\UNC\\srv\\sh\\");
    free(w);

    w = dg_path_get_dir_w(L"\\\\?\\UNC\\srv\\sh\\dir\\doc.txt", L'\\');
    CHECK(w != NULL && wc_eq(w, L"\\\\?\\UNC\\srv\\sh\\dir"), "get_dir_w extended UNC");
    free(w);

    w = dg_path_get_dir_w(L"\\\\?\\C:\\top.txt", L'\\');
    CHECK(w != NULL && wc_eq(w, L"\\\\?\\C:\\"), "get_dir_w extended drive root");
    free(w);

    w = dg_path_combine_w(L"\\\\?\\UNC\\srv\\sh", L"sub\\file.bin", L'\\');
    CHECK(w != NULL && wc_eq(w, L"\\\\?\\UNC\\srv\\sh\\sub\\file.bin"), "combine_w extended UNC");
    free(w);

    /* dg_path_from_extended_w works identically on Windows & POSIX */
    w = dg_path_from_extended_w(L"\\\\?\\C:\\Users\\alex\\doc.txt");
    CHECK(w != NULL && wc_eq(w, L"C:\\Users\\alex\\doc.txt"), "from_extended_w strips \\\\?\\");
    free(w);

    w = dg_path_from_extended_w(L"\\\\?\\UNC\\filesrv\\pub\\data.bin");
    CHECK(w != NULL && wc_eq(w, L"\\\\filesrv\\pub\\data.bin"), "from_extended_w converts \\\\?\\UNC\\");
    free(w);

#if defined(_WIN32) || defined(_WIN64)
    w = dg_path_to_extended_w(L"C:\\Users\\alex\\..\\bob\\.\\file.txt");
    CHECK(w != NULL && wc_eq(w, L"\\\\?\\C:\\Users\\bob\\file.txt"),
          "to_extended_w canonicalizes drive path");
    free(w);

    w = dg_path_to_extended_w(L"\\\\filesrv\\pub\\dir1\\..\\dir2\\doc.txt");
    CHECK(w != NULL && wc_eq(w, L"\\\\?\\UNC\\filesrv\\pub\\dir2\\doc.txt"),
          "to_extended_w canonicalizes UNC path");
    free(w);

    w = dg_path_to_extended_w(L"\\\\?\\C:\\already\\extended.txt");
    CHECK(w != NULL && wc_eq(w, L"\\\\?\\C:\\already\\extended.txt"),
          "to_extended_w idempotent on \\\\?\\");
    free(w);
#else
    w = dg_path_to_extended_w(L"/tmp/posix/path.txt");
    CHECK(w != NULL && wc_eq(w, L"/tmp/posix/path.txt"),
          "to_extended_w POSIX passthrough copy");
    free(w);
#endif

    /* 32,000-character wide path stress test (verifies no MAX_PATH fixed buffers) */
    huge = (wchar_t *)malloc(32100 * sizeof(wchar_t));
    CHECK(huge != NULL, "alloc 32K test path");
    if (huge != NULL) {
        size_t pos = 0;
        huge[pos++] = (wchar_t)'C';
        huge[pos++] = (wchar_t)':';
        huge[pos++] = (wchar_t)'\\';
        for (i = 0; i < 3190; i++) {
            huge[pos++] = (wchar_t)'d'; huge[pos++] = (wchar_t)'i';
            huge[pos++] = (wchar_t)'r'; huge[pos++] = (wchar_t)'0';
            huge[pos++] = (wchar_t)'1'; huge[pos++] = (wchar_t)'2';
            huge[pos++] = (wchar_t)'3'; huge[pos++] = (wchar_t)'4';
            huge[pos++] = (wchar_t)'5'; huge[pos++] = (wchar_t)'\\';
        }
        huge[pos++] = (wchar_t)'e'; huge[pos++] = (wchar_t)'n';
        huge[pos++] = (wchar_t)'d'; huge[pos++] = (wchar_t)'.';
        huge[pos++] = (wchar_t)'t'; huge[pos++] = (wchar_t)'x';
        huge[pos++] = (wchar_t)'t'; huge[pos]   = (wchar_t)0;
        huge_len = pos;

        w = dg_path_to_extended_w(huge);
        CHECK(w != NULL, "to_extended_w handles 32K wchar path");
        if (w != NULL) {
            w2 = dg_path_from_extended_w(w);
            CHECK(w2 != NULL && wc_eq(w2, huge) && huge_len > 31900,
                  "32K wchar path roundtrip through to_extended_w / from_extended_w");
            free(w2);
            free(w);
        }
        free(huge);
    }

#if defined(_WIN32) || defined(_WIN64)
    /* Real NTFS filesystem test exceeding MAX_PATH (> 320 wide characters) */
    {
        wchar_t *wtmp = dg_path_get_temp_dir_w();
        wchar_t *levels[12];
        wchar_t *fpath;
        wchar_t *ext_f;
        HANDLE hf;
        int d;
        int ok_build = 1;

        if (wtmp != NULL) {
            levels[0] = dg_path_combine_w(wtmp, L"dgpath_long_ut_root_0123456789", L'\\');
            for (d = 1; d < 12; d++) {
                levels[d] = dg_path_combine_w(levels[d - 1], L"nested_long_segment_0123456789", L'\\');
                if (levels[d] == NULL) {
                    ok_build = 0;
                }
            }
            fpath = dg_path_combine_w(levels[11], L"probe_beyond_max_path.txt", L'\\');
            if (ok_build && fpath != NULL) {
                size_t flen = 0;
                while (fpath[flen] != (wchar_t)0) flen++;
                CHECK(flen > 320, "Win32 long path exceeds MAX_PATH (260)");
                CHECK(dg_path_mkdir_p_w(levels[11], L'\\') == 0,
                      "Win32 dg_path_mkdir_p_w creates >320-char path");
                CHECK(dg_path_dir_exists_w(levels[11]) == 1 &&
                      dg_path_file_exists_w(levels[11]) == 0,
                      "Win32 dir_exists_w succeeds on >320-char path");

                ext_f = dg_path_to_extended_w(fpath);
                CHECK(ext_f != NULL, "to_extended_w for >320-char file");
                if (ext_f != NULL) {
                    hf = CreateFileW(ext_f, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                                     FILE_ATTRIBUTE_NORMAL, NULL);
                    CHECK(hf != INVALID_HANDLE_VALUE, "CreateFileW succeeds on >320-char extended path");
                    if (hf != INVALID_HANDLE_VALUE) {
                        DWORD wr = 0;
                        WriteFile(hf, "longok", 6, &wr, NULL);
                        CloseHandle(hf);
                    }
                    CHECK(dg_path_file_exists_w(fpath) == 1 &&
                          dg_path_exists_w(fpath) == 1,
                          "Win32 file_exists_w succeeds on >320-char path");
                    DeleteFileW(ext_f);
                    CHECK(dg_path_file_exists_w(fpath) == 0, "file_exists_w=0 after delete");
                    free(ext_f);
                }

                for (d = 11; d >= 0; d--) {
                    CHECK(dg_path_rmdir_w(levels[d]) == 0, "Win32 rmdir_w cleans >320-char level");
                }
                CHECK(dg_path_dir_exists_w(levels[0]) == 0, "Win32 >320-char tree fully removed");
            }
            free(fpath);
            for (d = 0; d < 12; d++) {
                free(levels[d]);
            }
            free(wtmp);
        }
    }
#endif
}

int main(void)
{
    test_narrow_path_ops();
    test_wide_path_ops();
    test_filesystem_and_user_dirs();
    test_unc_and_extended_paths();

    printf("Passed: %d, Failed: %d\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
