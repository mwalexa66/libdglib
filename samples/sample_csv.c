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
 * @file sample_csv.c
 * @brief Beginner walkthrough and benchmark for the RFC-4180 @c csv parser
 *        (SAX + tabular DOM + serializer).
 *
 * Demonstrates:
 *  - Optional CLI CSV file input (@c argv[1]) or built-in RFC-4180 aviation
 *    dataset (UTF-8 BOM, quoted commas, doubled quotes @c "", embedded
 *    multi-line fields, trailing empty columns).
 *  - Part 1: Zero-DOM streaming SAX parser (csv_sax_parse_str()), early abort
 *    (CSV_ERR_ABORTED), syntax error diagnostics, and TSV + comment dialect.
 *  - Part 2: Tabular DOM (csv_parse_str()), named-column lookups, typed
 *    long/double accessors, live mutation, and RFC-4180 round-trip via
 *    csv_to_sbuf().
 *  - Part 3: Head-to-head SAX vs DOM throughput benchmark.
 */

#include "libdglib.h"
#include "csv.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static const char *csv_builtin_lines[7] = {
    "\xEF\xBB\xBF" "icao,name,lat,lon,elev_ft,notes\r\n",
    "VTBS,\"Suvarnabhumi, Bangkok\",13.6811,100.7473,5,\"Main \"\"Hub\"\" Airport\"\r\n",
    "VTBD,\"Don Mueang, Bangkok\",13.9126,100.6068,9,\"Legacy\nMulti-line note\"\r\n",
    "VTSP,Phuket International,8.1132,98.3169,82,\r\n",
    "VTCC,Chiang Mai International,18.7668,98.9626,1036,Northern hub\r\n",
    "VTSM,\"Samui, Surat Thani\",9.5478,100.0623,64,\"Resort, tropical\"\r\n",
    NULL
};

static char *csv_load_input(const char *cli_path, size_t *out_len, int *from_file)
{
    if (cli_path != NULL) {
        FILE *fp = fopen(cli_path, "rb");
        if (fp != NULL) {
            long fsz;
            char *buf;
            if (fseek(fp, 0, SEEK_END) == 0 && (fsz = ftell(fp)) >= 0) {
                rewind(fp);
                buf = (char *)malloc((size_t)fsz + 1);
                if (buf != NULL) {
                    size_t nr = fread(buf, 1, (size_t)fsz, fp);
                    buf[nr] = '\0';
                    fclose(fp);
                    *out_len   = nr;
                    *from_file = 1;
                    return buf;
                }
            }
            fclose(fp);
        }
    }

    {
        sbuf *sb = sbuf_init(512);
        int i;
        char *out;

        if (sb == NULL) {
            return NULL;
        }
        for (i = 0; csv_builtin_lines[i] != NULL; i++) {
            sbuf_append_cstr(sb, csv_builtin_lines[i]);
        }
        out = (char *)malloc(sb->len + 1);
        if (out != NULL) {
            memcpy(out, sb->data, sb->len + 1);
            *out_len = sb->len;
        }
        sbuf_kill(sb);
        *from_file = 0;
        return out;
    }
}

static void csv_print_escaped(const char *s, size_t len, size_t max_chars)
{
    size_t i;

    putchar('"');
    for (i = 0; i < len && i < max_chars; i++) {
        if (s[i] == '\n') {
            fputs("\\n", stdout);
        } else if (s[i] == '\r') {
            fputs("\\r", stdout);
        } else {
            putchar((unsigned char)s[i]);
        }
    }
    if (len > max_chars) {
        fputs("...", stdout);
    }
    putchar('"');
}

/* =========================================================================
 * Part 1: Zero-DOM Streaming SAX Parser + Early Abort + Error + TSV Dialect
 * ========================================================================= */
typedef struct sax_stats {
    size_t rows;
    size_t fields;
    size_t quoted_fields;
    int    preview_limit;
    int    abort_after_row;
} sax_stats;

static int sax_on_row_start(void *ctx, size_t row_idx)
{
    sax_stats *st = (sax_stats *)ctx;
    if (st->preview_limit > 0 && (int)row_idx < st->preview_limit) {
        printf("  [row %lu] ", (unsigned long)row_idx);
    }
    return 0;
}

static int sax_on_field(void *ctx, size_t row_idx, size_t col_idx,
                        const char *val, size_t len, int was_quoted)
{
    sax_stats *st = (sax_stats *)ctx;
    st->fields++;
    if (was_quoted) {
        st->quoted_fields++;
    }
    if (st->preview_limit > 0 && (int)row_idx < st->preview_limit) {
        if (col_idx > 0) {
            fputs(" | ", stdout);
        }
        csv_print_escaped(val, len, 26);
    }
    return 0;
}

static int sax_on_row_end(void *ctx, size_t row_idx, size_t col_count)
{
    sax_stats *st = (sax_stats *)ctx;
    st->rows++;
    if (st->preview_limit > 0 && (int)row_idx < st->preview_limit) {
        printf("  (%lu cols)\n", (unsigned long)col_count);
    }
    if (st->abort_after_row > 0 && (int)st->rows >= st->abort_after_row) {
        return 1;
    }
    return 0;
}

static int csv_part1_sax(const char *data, size_t len, const char *src_desc)
{
    csv_options opts;
    csv_sax_callbacks cb;
    csv_error err;
    sax_stats st;
    int rc;
    int ok;

    printf("=== Part 1: Streaming SAX Parser (Zero-DOM) ===\n");
    printf("Input source: %s (%lu bytes)\n", src_desc, (unsigned long)len);
    ok = 1;

    csv_options_default(&opts);
    memset(&cb, 0, sizeof(cb));
    cb.on_row_start = sax_on_row_start;
    cb.on_field     = sax_on_field;
    cb.on_row_end   = sax_on_row_end;

    memset(&st, 0, sizeof(st));
    st.preview_limit = 6;

    rc = csv_sax_parse_str(data, len, &opts, &cb, &st, &err);
    printf("SAX summary: rc=%d, rows=%lu, fields=%lu, quoted=%lu\n",
           rc, (unsigned long)st.rows, (unsigned long)st.fields,
           (unsigned long)st.quoted_fields);
    if (rc != CSV_OK || st.rows == 0) {
        ok = 0;
    }

    /* Early-abort demo after 2 rows */
    memset(&st, 0, sizeof(st));
    st.abort_after_row = 2;
    rc = csv_sax_parse_str(data, len, &opts, &cb, &st, &err);
    printf("SAX early-abort demo : rc=%d (expected %d), stopped at rows=%lu\n",
           rc, CSV_ERR_ABORTED, (unsigned long)st.rows);
    if (rc != CSV_ERR_ABORTED || st.rows != 2) {
        ok = 0;
    }

    /* Syntax error demo (unterminated quoted field) */
    {
        const char *bad = "a,b,c\n1,\"unterminated field,3\n";
        memset(&st, 0, sizeof(st));
        rc = csv_sax_parse_str(bad, strlen(bad), &opts, &cb, &st, &err);
        printf("SAX error demo       : rc=%d at line %lu, col %lu -> \"%s\"\n",
               rc, (unsigned long)err.line, (unsigned long)err.col, err.message);
        if (rc != CSV_ERR_SYNTAX || err.line != 2) {
            ok = 0;
        }
    }

    /* Custom dialect demo: TSV ('\t') with '#' comments and unquoted trim */
    {
        const char *tsv = "# Comment line ignored\n  VTBS \t Suvarnabhumi \t 5 \n  VTSP \t Phuket \t 82 \n";
        csv_options tsv_opts;
        csv_options_default(&tsv_opts);
        tsv_opts.delimiter     = '\t';
        tsv_opts.comment       = '#';
        tsv_opts.trim_unquoted = 1;
        memset(&st, 0, sizeof(st));
        rc = csv_sax_parse_str(tsv, strlen(tsv), &tsv_opts, &cb, &st, &err);
        printf("TSV+comment dialect  : rc=%d, rows=%lu, fields=%lu\n",
               rc, (unsigned long)st.rows, (unsigned long)st.fields);
        if (rc != CSV_OK || st.rows != 2 || st.fields != 6) {
            ok = 0;
        }
    }

    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 2: Tabular DOM, Named Lookup, Typed Accessors, Mutation & Round-Trip
 * ========================================================================= */
static int csv_part2_dom(const char *data, size_t len, int from_file)
{
    csv_options opts;
    csv_error err;
    csv_doc *doc;
    csv_doc *reparsed;
    sbuf *ser;
    size_t r;
    int ok;

    printf("\n=== Part 2: Tabular DOM, Named Lookup, Mutation & RFC-4180 Round-Trip ===\n");
    ok = 1;

    csv_options_default(&opts);
    opts.has_header = 1;

    doc = csv_parse_str(data, len, &opts, &err);
    if (doc == NULL) {
        printf("ERROR: csv_parse_str failed (rc=%d: %s)\n", err.code, err.message);
        return -1;
    }

    printf("DOM parsed: headers=%lu, data_rows=%lu\n",
           (unsigned long)csv_doc_header_count(doc),
           (unsigned long)csv_doc_row_count(doc));

    if (!from_file) {
        /* Inspect builtin aviation table by column name & typed getters */
        for (r = 0; r < csv_doc_row_count(doc); r++) {
            const char *icao  = csv_doc_get_by_name(doc, r, "icao");
            const char *name  = csv_doc_get_by_name(doc, r, "name");
            const char *notes = csv_doc_get_by_name(doc, r, "notes");
            double lat = 0.0;
            double lon = 0.0;
            long elev  = 0;

            csv_doc_get_double(doc, r, (size_t)csv_doc_col_index(doc, "lat"), &lat);
            csv_doc_get_double(doc, r, (size_t)csv_doc_col_index(doc, "lon"), &lon);
            csv_doc_get_long(doc, r, (size_t)csv_doc_col_index(doc, "elev_ft"), &elev);

            printf("  [%lu] %-4s | %-24s | (%7.4f, %8.4f) | %4ld ft | ",
                   (unsigned long)r, icao, name, lat, lon, elev);
            csv_print_escaped(notes, strlen(notes), 24);
            putchar('\n');
        }

        /* Verify escaped quote & embedded newline preserved verbatim */
        if (strcmp(csv_doc_get_by_name(doc, 0, "notes"), "Main \"Hub\" Airport") != 0 ||
            strcmp(csv_doc_get_by_name(doc, 1, "notes"), "Legacy\nMulti-line note") != 0 ||
            strcmp(csv_doc_get_by_name(doc, 2, "notes"), "") != 0) {
            ok = 0;
        }

        /* Live DOM mutation: add a row, update a cell, remove a row */
        {
            const char *new_row[6] = {
                "VTBU", "U-Tapao, Rayong", "12.6799", "101.0050", "42", "Eastern \"EEC\" Gateway"
            };
            if (csv_doc_add_row(doc, new_row, 6) != CSV_OK ||
                csv_doc_set_cell(doc, 2, 5, "Andaman Hub") != CSV_OK ||
                csv_doc_remove_row(doc, 4) != CSV_OK) {
                ok = 0;
            }
        }
    }

    /* Serialize to RFC-4180 via csv_to_sbuf() and re-parse to verify lossless round-trip */
    ser = sbuf_init(512);
    if (ser == NULL || csv_to_sbuf(doc, ser, 0) != CSV_OK) {
        sbuf_kill(ser);
        csv_doc_destroy(doc);
        return -1;
    }

    reparsed = csv_parse_str(ser->data, ser->len, &opts, &err);
    if (reparsed == NULL ||
        csv_doc_row_count(reparsed) != csv_doc_row_count(doc) ||
        csv_doc_header_count(reparsed) != csv_doc_header_count(doc)) {
        ok = 0;
    } else if (!from_file) {
        if (strcmp(csv_doc_get_by_name(reparsed, 4, "notes"), "Eastern \"EEC\" Gateway") != 0 ||
            strcmp(csv_doc_get_by_name(reparsed, 1, "notes"), "Legacy\nMulti-line note") != 0) {
            ok = 0;
        }
    }
    printf("RFC-4180 serialize + re-parse round-trip: %lu bytes, rows=%lu -> %s\n",
           (unsigned long)ser->len,
           (unsigned long)(reparsed ? csv_doc_row_count(reparsed) : 0),
           ok ? "OK" : "FAILED");

    sbuf_kill(ser);
    csv_doc_destroy(reparsed);
    csv_doc_destroy(doc);
    return ok ? 0 : -1;
}

/* =========================================================================
 * Part 3: SAX vs DOM Throughput Benchmark (2,000 rows x 20 iterations)
 * ========================================================================= */
static int bench_sax_field(void *ctx, size_t r, size_t c,
                           const char *val, size_t len, int q)
{
    size_t *acc = (size_t *)ctx;
    (void)r; (void)c; (void)val; (void)q;
    *acc += len;
    return 0;
}

static int csv_part3_benchmark(void)
{
    enum { N_ROWS = 2000, ITERS = 20 };
    sbuf *payload;
    csv_options opts;
    csv_sax_callbacks cb;
    csv_error err;
    unsigned long i;
    int it;
    dg_dt_u64 t0;
    double ms_sax;
    double ms_dom;
    double total_mb;
    size_t sax_bytes;
    size_t dom_rows;

    printf("\n=== Part 3: SAX vs DOM Throughput Benchmark (%d rows x %d iterations) ===\n",
           N_ROWS, ITERS);

    payload = sbuf_init(200000);
    if (payload == NULL) {
        return -1;
    }
    sbuf_append_cstr(payload, "id,icao,city,lat,lon,alt_ft,note\r\n");
    for (i = 0; i < (unsigned long)N_ROWS; i++) {
        char row[160];
        int n = sprintf(row, "%lu,WPT%04lu,\"City, Sector %lu\",13.%04lu,100.%04lu,%lu,\"Note \"\"#%lu\"\"\"\r\n",
                        i, i, i % 100UL, i % 10000UL, (i * 3UL) % 10000UL,
                        20000UL + (i % 20UL) * 1000UL, i);
        sbuf_append_mem(payload, row, (size_t)n);
    }

    total_mb = ((double)payload->len * (double)ITERS) / (1024.0 * 1024.0);
    csv_options_default(&opts);
    opts.has_header = 1;

    memset(&cb, 0, sizeof(cb));
    cb.on_field = bench_sax_field;

    /* SAX pass */
    sax_bytes = 0;
    t0 = dg_dt_tick_us64();
    for (it = 0; it < ITERS; it++) {
        csv_sax_parse_str(payload->data, payload->len, &opts, &cb, &sax_bytes, &err);
    }
    ms_sax = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    /* DOM pass (build + destroy) */
    dom_rows = 0;
    t0 = dg_dt_tick_us64();
    for (it = 0; it < ITERS; it++) {
        csv_doc *d = csv_parse_str(payload->data, payload->len, &opts, &err);
        if (d != NULL) {
            dom_rows += csv_doc_row_count(d);
            csv_doc_destroy(d);
        }
    }
    ms_dom = (double)(dg_dt_tick_us64() - t0) / 1000.0;

    printf("  Dataset: %.2f MiB total (%.1f KiB per parse)\n",
           total_mb, (double)payload->len / 1024.0);
    printf("  1. SAX (zero-DOM stream) : %7.3f ms | %6.2f MiB/s (field_bytes=%lu)\n",
           ms_sax, (ms_sax > 0.0) ? (total_mb * 1000.0 / ms_sax) : 0.0,
           (unsigned long)(sax_bytes & 0xFFFFFUL));
    printf("  2. DOM (build + destroy) : %7.3f ms | %6.2f MiB/s (rows=%lu)\n",
           ms_dom, (ms_dom > 0.0) ? (total_mb * 1000.0 / ms_dom) : 0.0,
           (unsigned long)dom_rows);
    if (ms_sax > 0.0) {
        printf("  SAX speedup over DOM     : %.2fx\n", ms_dom / ms_sax);
    }

    sbuf_kill(payload);
    return (dom_rows == (size_t)N_ROWS * (size_t)ITERS) ? 0 : -1;
}

int csv_test(int argc, char *argv[])
{
    dg_dt_u64 t_start_us;
    dg_dt_u64 t_start_ms;
    const char *cli_path;
    char *data;
    size_t len;
    int from_file;
    int rc;

    t_start_us = dg_dt_tick_us64();
    t_start_ms = dg_dt_tick_count64();

    cli_path = (argc > 1 && argv != NULL && argv[1] != NULL && argv[1][0] != '\0')
               ? argv[1] : NULL;

    len = 0;
    from_file = 0;
    data = csv_load_input(cli_path, &len, &from_file);
    if (data == NULL) {
        printf("ERROR: unable to load CSV input\n");
        return -1;
    }

    rc = 0;
    if (csv_part1_sax(data, len, from_file ? cli_path : "built-in RFC-4180 aviation table") != 0) {
        rc = -1;
    }
    if (rc == 0 && csv_part2_dom(data, len, from_file) != 0) {
        rc = -1;
    }
    if (rc == 0 && csv_part3_benchmark() != 0) {
        rc = -1;
    }

    free(data);
    sbuf_pool_shutdown();

    printf("\n[Benchmark] csv_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)(dg_dt_tick_us64() - t_start_us) / 1000.0,
           (unsigned long)(dg_dt_tick_count64() - t_start_ms));

    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return csv_test(argc, argv);
}
#endif
