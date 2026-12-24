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
 * @file sample_sbuf.c
 * @brief Beginner guide to effortless, leak-free string manipulation using the
 *        slab-pooled dynamic string buffer (@c sbuf.c).
 *
 * Walkthrough:
 *  1. **Transparent Slab Pooling, Growth & Shrink-Back**: creates a pooled
 *     @c sbuf (< 256 bytes, @c sbuf_is_pooled() == 1), grows it past
 *     @c SBUF_POOL_BUF_SIZE so it promotes seamlessly to heap storage, then
 *     truncates and calls sbuf_shrink_to_fit() to demote it right back into
 *     the slab pool.
 *  2. **Safe Building & C89 Formatting**: demonstrates sbuf_append_cstr(),
 *     sbuf_append_char(), sbuf_append_int(), sbuf_append_uint(),
 *     sbuf_append_fmt(), self-safe sbuf_append_sbuf(), and embedded-NUL binary
 *     payloads via sbuf_from_mem() / sbuf_append_mem().
 *  3. **In-Place Editing & Slicing**: sbuf_trim(), sbuf_to_lower(),
 *     sbuf_to_upper(), sbuf_insert(), sbuf_erase(), sbuf_replace(),
 *     sbuf_clone(), and sbuf_substr().
 *  4. **Searching & Comparisons**: sbuf_cmp(), sbuf_cmp_cstr(),
 *     sbuf_starts_with(), sbuf_ends_with(), sbuf_find(), sbuf_rfind(),
 *     sbuf_find_char(), sbuf_rfind_char(), sbuf_strstr(), sbuf_strchr(),
 *     sbuf_strrchr(), sbuf_strpbrk(), sbuf_strspn(), and sbuf_strcspn().
 *  5. **Tokenizing, CSV Fields & Config Key=Value Parsing**: sbuf_next_token(),
 *     reentrant sbuf_strtok(), empty-field-preserving sbuf_next_field(),
 *     sbuf_split_kv(), plus optional file streaming via dg_getline_to_sbuf()
 *     when @c argv[1] is provided.
 *  6. **Zero-Leak Cleanup**: frees every @c sbuf with sbuf_kill() and releases
 *     the internal slab pool with sbuf_pool_shutdown().
 *
 * Build (Windows MinGW / static library):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= \
 *       -I ../src sample_sbuf.c ../lib/libdglib_static.a -lm -o sample_sbuf.exe
 * @endcode
 *
 * Build (Linux / Valgrind):
 * @code
 *   gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
 *       -I ../src sample_sbuf.c ../src/sbuf.c ../src/dggetline.c -o ./sample_sbuf
 *   valgrind --leak-check=full --show-leak-kinds=all \
 *            --track-origins=yes --error-exitcode=1 \
 *            ./sample_sbuf sample_guids.txt
 * @endcode
 */

#include "libdglib.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Part 1: Transparent slab pool allocation, heap promotion, and pool demotion */
static int demo_pool_lifecycle(void)
{
    sbuf *sb;
    int i;

    printf("=== Part 1: Embedded Slab Pool Lifecycle (Transparent Growth & Shrink) ===\n");

    sb = sbuf_from_cstr("Hello from the embedded slab pool!");
    if (sb == NULL) {
        return -1;
    }
    printf("Initial  : \"%s\"\n", sbuf_cstr(sb));
    printf("  len=%lu, cap=%lu, is_pooled=%d (served from %d-byte slab!)\n",
           (unsigned long)sbuf_len(sb),
           (unsigned long)sbuf_capacity(sb),
           sbuf_is_pooled(sb),
           SBUF_POOL_BUF_SIZE);

    /* Grow well past SBUF_POOL_BUF_SIZE (256 bytes) — automatic heap promotion */
    if (sbuf_reserve(sb, 400) != 0) {
        sbuf_kill(sb);
        return -1;
    }
    for (i = 0; i < 12; i++) {
        (void)sbuf_append_fmt(sb, " [chunk#%d]", i + 1);
    }
    printf("Grown    : len=%lu, cap=%lu, is_pooled=%d (promoted transparently to heap)\n",
           (unsigned long)sbuf_len(sb),
           (unsigned long)sbuf_capacity(sb),
           sbuf_is_pooled(sb));

    /* Truncate back below 256 bytes and shrink — automatic demotion back to pool! */
    sbuf_truncate(sb, 34);
    (void)sbuf_shrink_to_fit(sb);
    printf("Shrunk   : \"%s\"\n", sbuf_cstr(sb));
    printf("  len=%lu, cap=%lu, is_pooled=%d (demoted right back into slab pool!)\n",
           (unsigned long)sbuf_len(sb),
           (unsigned long)sbuf_capacity(sb),
           sbuf_is_pooled(sb));

    /* Clear keeps the warm pooled buffer ready for instant reuse */
    sbuf_clear(sb);
    printf("Cleared  : len=%lu, is_empty=%d, cap=%lu, is_pooled=%d\n\n",
           (unsigned long)sbuf_len(sb),
           sbuf_is_empty(sb),
           (unsigned long)sbuf_capacity(sb),
           sbuf_is_pooled(sb));

    sbuf_kill(sb);
    return 0;
}

/* Part 2: Safe string building, C89 formatting, self-append, and binary NULs */
static int demo_building_and_binary(void)
{
    sbuf *msg;
    sbuf *tag;
    sbuf *bin;
    ssize_t nul_pos;

    printf("=== Part 2: Building, Formatting & Binary (Embedded-NUL) Support ===\n");

    msg = sbuf_init(0);
    tag = sbuf_from_cstr("OK");
    if (msg == NULL || tag == NULL) {
        sbuf_kill(msg);
        sbuf_kill(tag);
        return -1;
    }

    (void)sbuf_append_cstr(msg, "Flight ");
    (void)sbuf_append_fmt(msg, "%s-%d ", "TG", 201);
    (void)sbuf_append_cstr(msg, "alt=");
    (void)sbuf_append_int(msg, 35000L);
    (void)sbuf_append_cstr(msg, "ft sqwk=");
    (void)sbuf_append_uint(msg, 4217UL);
    (void)sbuf_append_char(msg, ' ');
    (void)sbuf_append_char(msg, '[');
    (void)sbuf_append_sbuf(msg, tag);
    (void)sbuf_append_char(msg, ']');
    printf("Built    : \"%s\" (is_pooled=%d)\n", sbuf_cstr(msg), sbuf_is_pooled(msg));

    /* Self-append is explicitly safe (no aliasing bugs!) */
    (void)sbuf_append_char(tag, '-');
    (void)sbuf_append_sbuf(tag, tag);
    printf("Self-add : \"%s\"\n", sbuf_cstr(tag));

    /* Binary safety: embedded NUL bytes are preserved intact */
    bin = sbuf_from_mem("KEY", 3);
    if (bin != NULL) {
        (void)sbuf_append_mem(bin, "\0VALUE\0", 7);
        nul_pos = sbuf_find_char(bin, '\0', 0);
        printf("Binary   : len=%lu bytes, first embedded '\\0' at index=%ld, part1=\"%s\", part2=\"%s\"\n\n",
               (unsigned long)sbuf_len(bin),
               (long)nul_pos,
               sbuf_cstr(bin),
               sbuf_data(bin) + (size_t)nul_pos + 1);
        sbuf_kill(bin);
    }

    sbuf_kill(tag);
    sbuf_kill(msg);
    return 0;
}

/* Part 3: In-place mutation (trim, case, insert, erase, replace) and slicing */
static int demo_editing_and_slicing(void)
{
    sbuf *sb;
    sbuf *copy;
    sbuf *slice;
    int replaced;

    printf("=== Part 3: In-Place Editing, Find/Replace & Slicing ===\n");

    sb = sbuf_from_cstr("   \t  foo_bar, foo_baz, FOO_end  \r\n");
    if (sb == NULL) {
        return -1;
    }

    sbuf_trim(sb);
    printf("Trimmed  : \"%s\"\n", sbuf_cstr(sb));

    sbuf_to_lower(sb);
    printf("Lower    : \"%s\"\n", sbuf_cstr(sb));

    replaced = sbuf_replace(sb, "foo_", "dg_");
    printf("Replaced : \"%s\" (%d occurrences of \"foo_\" -> \"dg_\")\n",
           sbuf_cstr(sb), replaced);

    (void)sbuf_insert(sb, 0, "[PREFIX] ");
    printf("Inserted : \"%s\"\n", sbuf_cstr(sb));

    (void)sbuf_erase(sb, 0, 9); /* Remove "[PREFIX] " */
    printf("Erased   : \"%s\"\n", sbuf_cstr(sb));

    copy = sbuf_clone(sb);
    slice = sbuf_substr(sb, 8, 6); /* "dg_baz" */
    if (copy != NULL && slice != NULL) {
        sbuf_to_upper(slice);
        printf("Substr   : \"%s\" (uppercased slice, original untouched: \"%s\")\n",
               sbuf_cstr(slice), sbuf_cstr(copy));
    }

    /* Left/right trim, in-place BASIC slicing (left/right/mid), and justification */
    {
        sbuf *jt = sbuf_from_cstr("   VTBS-GOMES-VTSP   ");
        if (jt != NULL) {
            sbuf_left_trim(jt);
            sbuf_right_trim(jt);
            sbuf_mid(jt, 5, 5); /* "GOMES" */
            (void)sbuf_center(jt, 9);
            printf("Center   : \"%s\" (len=%lu)\n", sbuf_cstr(jt), (unsigned long)sbuf_len(jt));
            sbuf_trim(jt);
            sbuf_left(jt, 3); /* "GOM" */
            (void)sbuf_left_justify(jt, 6);
            printf("LJustify : \"%s\" | ", sbuf_cstr(jt));
            sbuf_trim(jt);
            sbuf_right(jt, 2); /* "OM" */
            (void)sbuf_right_justify(jt, 6);
            printf("RJustify: \"%s\"\n", sbuf_cstr(jt));
            sbuf_kill(jt);
        }
    }
    printf("\n");

    sbuf_kill(slice);
    sbuf_kill(copy);
    sbuf_kill(sb);
    return 0;
}

/* Part 4: Comparisons, prefix/suffix tests, and pointer/index search APIs */
static int demo_searching(void)
{
    sbuf *path = sbuf_from_cstr("/var/log/libdglib/server_2026.log");
    sbuf *other = sbuf_from_cstr("/var/log/libdglib/server_2026.log");
    const char *p_slash;
    const char *p_digit;

    if (path == NULL || other == NULL) {
        sbuf_kill(path);
        sbuf_kill(other);
        return -1;
    }

    printf("=== Part 4: Comparisons, Prefix/Suffix & Search Helpers ===\n");
    printf("Path     : \"%s\"\n", sbuf_cstr(path));
    printf("  sbuf_cmp(path, other)         = %d\n", sbuf_cmp(path, other));
    printf("  sbuf_cmp_cstr(path, \"/var\")   = %d\n", sbuf_cmp_cstr(path, "/var"));
    printf("  starts_with(\"/var/log/\")      = %d, ends_with(\".log\") = %d\n",
           sbuf_starts_with(path, "/var/log/"),
           sbuf_ends_with(path, ".log"));
    printf("  sbuf_find(\"log\", 0)           = %ld, sbuf_rfind(\"log\") = %ld\n",
           (long)sbuf_find(path, "log", 0),
           (long)sbuf_rfind(path, "log"));
    printf("  sbuf_find_char('/', 1)        = %ld, sbuf_rfind_char('/') = %ld\n",
           (long)sbuf_find_char(path, '/', 1),
           (long)sbuf_rfind_char(path, '/'));

    p_slash = sbuf_strrchr(path, '/');
    p_digit = sbuf_strpbrk(path, "0123456789");
    printf("  sbuf_strstr(\"libdglib\")       = \"%s\"\n",
           sbuf_strstr(path, "libdglib") != NULL ? sbuf_strstr(path, "libdglib") : "(null)");
    printf("  sbuf_strchr('s')              = \"%s\"\n",
           sbuf_strchr(path, 's') != NULL ? sbuf_strchr(path, 's') : "(null)");
    printf("  basename (sbuf_strrchr('/')+1)= \"%s\"\n",
           (p_slash != NULL) ? (p_slash + 1) : "");
    printf("  first digit (sbuf_strpbrk)    = \"%s\"\n",
           (p_digit != NULL) ? p_digit : "(none)");
    printf("  strspn(\"/var\")=%lu, strcspn(\"0123456789\")=%lu\n\n",
           (unsigned long)sbuf_strspn(path, "/var"),
           (unsigned long)sbuf_strcspn(path, "0123456789"));

    sbuf_kill(other);
    sbuf_kill(path);
    return 0;
}

/* Part 5: Non-destructive tokenization, CSV fields, key=val split, optional file */
static int demo_tokenizing_and_parsing(const char *opt_filename)
{
    sbuf *route;
    sbuf *route_mut;
    sbuf *csv;
    sbuf *cfg;
    sbuf *tok;
    sbuf *key;
    sbuf *val;
    size_t cursor;
    size_t idx;
    char *raw_tok;

    printf("=== Part 5: Tokenizing, CSV Splitting & Key/Value Parsing ===\n");

    route = sbuf_from_cstr("  VTBS   BKK   V16   GOMES  DCT   SRT  ");
    csv   = sbuf_from_cstr("VTBS,,V16,GOMES,,VTSP");
    cfg   = sbuf_from_cstr("  max_connections = 4096  ");
    tok   = sbuf_init(0);
    key   = sbuf_init(0);
    val   = sbuf_init(0);

    if (route == NULL || csv == NULL || cfg == NULL ||
        tok == NULL || key == NULL || val == NULL) {
        sbuf_kill(route);
        sbuf_kill(csv);
        sbuf_kill(cfg);
        sbuf_kill(tok);
        sbuf_kill(key);
        sbuf_kill(val);
        return -1;
    }

    /* 5A. Non-destructive multi-delimiter tokenizer (reusing one pooled `tok`) */
    printf("sbuf_next_token() [non-destructive]: ");
    cursor = 0;
    idx = 0;
    while (sbuf_next_token(route, " \t", &cursor, tok) == 1) {
        printf("[%lu:%s] ", (unsigned long)idx, sbuf_cstr(tok));
        idx++;
    }
    printf("\n");

    /* 5B. Reentrant destructive sbuf_strtok() on a clone */
    route_mut = sbuf_clone(route);
    if (route_mut != NULL) {
        printf("sbuf_strtok()     [in-place clone] : ");
        cursor = 0;
        while ((raw_tok = sbuf_strtok(route_mut, " \t", &cursor)) != NULL) {
            printf("<%s> ", raw_tok);
        }
        printf("\n");
        sbuf_kill(route_mut);
    }

    /* 5C. CSV field splitter preserving empty fields between consecutive commas */
    printf("sbuf_next_field() [CSV empty-safe] : ");
    cursor = 0;
    idx = 0;
    while (sbuf_next_field(csv, ',', &cursor, tok) == 1) {
        printf("[%lu:\"%s\"] ", (unsigned long)idx, sbuf_cstr(tok));
        idx++;
    }
    printf("\n");

    /* 5D. Configuration line key/value splitter */
    if (sbuf_split_kv(cfg, '=', key, val) == 0) {
        printf("sbuf_split_kv()   [\"%s\"] -> key=\"%s\", val=\"%s\"\n",
               sbuf_cstr(cfg), sbuf_cstr(key), sbuf_cstr(val));
    }

    /* 5E. Optional: stream lines from argv[1] into a single reused pooled sbuf */
    if (opt_filename != NULL && opt_filename[0] != '\0') {
        FILE *fp = fopen(opt_filename, "rb");
        if (fp != NULL) {
            sbuf *line = sbuf_init(0);
            size_t count = 0;
            if (line != NULL) {
                printf("\nStreaming '%s' via dg_getline_to_sbuf() (reusing 1 pooled sbuf):\n",
                       opt_filename);
                while (dg_getline_to_sbuf(line, fp) >= 0) {
                    sbuf_trim(line);
                    if (sbuf_is_empty(line)) {
                        continue;
                    }
                    cursor = 0;
                    if (sbuf_next_token(line, " \t", &cursor, val) == 1 &&
                        sbuf_next_token(line, " \t", &cursor, key) == 1) {
                        (void)sbuf_replace(key, "{", "");
                        (void)sbuf_replace(key, "}", "");
                        printf("  [%lu] key=%s  val=%s  (line pooled=%d)\n",
                               (unsigned long)(count + 1),
                               sbuf_cstr(key),
                               sbuf_cstr(val),
                               sbuf_is_pooled(line));
                        count++;
                    }
                }
                sbuf_kill(line);
            }
            fclose(fp);
        } else {
            fprintf(stderr, "Warning: could not open optional file '%s'\n", opt_filename);
        }
    }

    sbuf_kill(val);
    sbuf_kill(key);
    sbuf_kill(tok);
    sbuf_kill(cfg);
    sbuf_kill(csv);
    sbuf_kill(route);
    return 0;
}

int sbuf_test(int argc, char *argv[])
{
    const char *opt_file = (argc >= 2) ? argv[1] : NULL;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (demo_pool_lifecycle() != 0 ||
        demo_building_and_binary() != 0 ||
        demo_editing_and_slicing() != 0 ||
        demo_searching() != 0 ||
        demo_tokenizing_and_parsing(opt_file) != 0) {
        rc = -1;
    }

    /* Release all internal sbuf slab pool chunks cleanly (0 Valgrind leaks) */
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] sbuf_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return sbuf_test(argc, argv);
}
#endif
