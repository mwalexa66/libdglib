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
 * @file sample_json.c
 * @brief Beginner tutorial & benchmark for the libdglib SAX and DOM JSON parser.
 *
 * Demonstrates:
 *  - Part 1: Streaming SAX parsing -- how to build a tiny explicit path stack
 *            inside @c user_ctx so callbacks know the full JSONPath (e.g.
 *            @c $.items[1].name) without allocating a DOM tree, plus early
 *            abort (@c JSON_ERR_ABORTED) and syntax error diagnostics.
 *  - Part 2: Hierarchical DOM parsing -- loading the same JSON into a
 *            @c dom_tree, inspecting root/children via @c json_object_get(),
 *            @c json_array_get(), typed getters, @c dom_traverse() with
 *            @c user_ctx, tree verification against SAX counts, and compact
 *            vs pretty serialization via @c json_to_sbuf().
 *  - Part 3: Head-to-head SAX vs DOM parsing throughput benchmark (ms & MB/s).
 *
 * Usage:
 *   sample_json [path/to/file.json]
 *   (Runs on a built-in JSON document when no file path is provided.)
 */

#include "libdglib.h"
#include "json.h"
#include "dom.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SAX_MAX_PATH       64
#define SAX_EDGE_MAX       72
#define SAX_KEY_MAX        64
#define SAX_PATH_BUF_MAX   512
#define SAX_PREVIEW_LIMIT  24
#define DOM_CHILD_PREVIEW  10

/* --------------------------------------------------------------------------
 * Built-in fallback JSON (built from short C89 literals <= 509 chars each)
 * -------------------------------------------------------------------------- */

static const char *g_builtin_json_lines[] = {
    "{\n",
    "  \"service\": \"libdglib-telemetry\",\n",
    "  \"version\": 2,\n",
    "  \"active\": true,\n",
    "  \"notes\": null,\n",
    "  \"bounds\": { \"min_lat\": 7.88, \"max_lat\": 13.75, \"units\": \"deg\" },\n",
    "  \"stations\": [\n",
    "    { \"icao\": \"VTBS\", \"name\": \"Suvarnabhumi\", \"elev_ft\": 5, \"intl\": true },\n",
    "    { \"icao\": \"VTSP\", \"name\": \"Phuket\", \"elev_ft\": 82, \"intl\": true },\n",
    "    { \"icao\": \"VTSB\", \"name\": \"Surat Thani\", \"elev_ft\": 20, \"intl\": false }\n",
    "  ],\n",
    "  \"tags\": [ \"ansi-c89\", \"sax\", \"dom\", \"zero-deps\" ]\n",
    "}\n",
    NULL
};

/* Safely copy up to dst_size-1 bytes into dst and NUL-terminate */
static void copy_trunc(char *dst, size_t dst_size, const char *src, size_t src_len)
{
    size_t n;

    if (dst == NULL || dst_size == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    n = src_len;
    if (n >= dst_size) {
        n = dst_size - 1;
    }
    if (n > 0) {
        memcpy(dst, src, n);
    }
    dst[n] = '\0';
}

/* Safely append a NUL-terminated string to dst within dst_size bytes */
static void append_trunc(char *dst, size_t dst_size, const char *src)
{
    size_t cur;
    size_t add;

    if (dst == NULL || dst_size == 0 || src == NULL) {
        return;
    }
    cur = strlen(dst);
    if (cur + 1 >= dst_size) {
        return;
    }
    add = strlen(src);
    if (add >= dst_size - cur) {
        add = dst_size - cur - 1;
    }
    if (add > 0) {
        memcpy(dst + cur, src, add);
    }
    dst[cur + add] = '\0';
}

/* Load an entire file into a malloc'd buffer (for in-memory SAX vs DOM benchmark) */
static char *slurp_file(const char *path, size_t *out_len)
{
    FILE *fp;
    long fsz;
    size_t len;
    char *buf;

    *out_len = 0;
    fp = fopen(path, "rb");
    if (fp == NULL) {
        return NULL;
    }
    if (fseek(fp, 0, SEEK_END) != 0) {
        fclose(fp);
        return NULL;
    }
    fsz = ftell(fp);
    if (fsz < 0) {
        fclose(fp);
        return NULL;
    }
    rewind(fp);

    len = (size_t)fsz;
    buf = (char *)malloc(len + 1);
    if (buf == NULL) {
        fclose(fp);
        return NULL;
    }
    if (len > 0 && fread(buf, 1, len, fp) != len) {
        free(buf);
        fclose(fp);
        return NULL;
    }
    buf[len] = '\0';
    fclose(fp);
    *out_len = len;
    return buf;
}

static char *build_fallback_json(size_t *out_len)
{
    sbuf *sb;
    size_t i;
    char *copy;

    *out_len = 0;
    sb = sbuf_init(512);
    if (sb == NULL) {
        return NULL;
    }
    for (i = 0; g_builtin_json_lines[i] != NULL; i++) {
        if (sbuf_append_cstr(sb, g_builtin_json_lines[i]) != 0) {
            sbuf_kill(sb);
            return NULL;
        }
    }
    *out_len = sbuf_len(sb);
    copy = (char *)malloc(*out_len + 1);
    if (copy != NULL) {
        memcpy(copy, sbuf_cstr(sb), *out_len + 1);
    }
    sbuf_kill(sb);
    return copy;
}

/* ==========================================================================
 * PART 1: STREAMING SAX STATE MACHINE (Beginner Tutorial)
 *
 * Unlike DOM, SAX never builds a tree in memory. It calls one handler per
 * token as bytes stream by. To know *where* a scalar belongs (e.g.
 * "$.stations[1].icao"), we maintain a small explicit container stack inside
 * our user_ctx struct:
 *   - Each open '{' or '[' pushes a frame recording its parent edge
 *     (".stations", "[1]", ...) and an element counter.
 *   - on_key() stashes the key name in pending_key.
 *   - The very next value or container consumes pending_key (if parent is an
 *     object) or formats "[count]" (if parent is an array).
 *   - Each '}' or ']' pops the top frame.
 * ========================================================================== */

typedef struct sax_frame {
    int is_array;                 /* 0 = object '{...}', 1 = array '[...]' */
    size_t count;                 /* Number of children seen in this frame */
    char edge[SAX_EDGE_MAX];      /* Path segment entering this container  */
} sax_frame;

typedef struct sax_walker_ctx {
    /* Explicit nesting stack */
    sax_frame stack[SAX_MAX_PATH];
    size_t depth;                 /* True nesting depth (may exceed SAX_MAX_PATH) */
    size_t max_depth;

    /* Pending object key set by on_key() and consumed by the next value */
    char pending_key[SAX_KEY_MAX];
    int has_pending_key;

    /* Telemetry counters */
    size_t objects;
    size_t arrays;
    size_t keys;
    size_t strings;
    size_t numbers;
    size_t ints;
    size_t floats;
    size_t bools;
    size_t nulls;
    size_t total_events;

    /* Preview printing controls */
    int print_events;
    size_t preview_limit;
    size_t printed;

    /* Error capture */
    int had_error;
    int err_code;
    size_t err_line;
    size_t err_col;
    char err_msg[128];
} sax_walker_ctx;

/* Compute the current edge segment and full JSONPath for an arriving value */
static void sax_begin_value(sax_walker_ctx *c,
                            char *path_out, size_t path_size,
                            char *edge_out, size_t edge_size)
{
    size_t i;
    size_t stored_depth;

    edge_out[0] = '\0';
    if (c->depth > 0 && c->depth <= SAX_MAX_PATH) {
        sax_frame *parent = &c->stack[c->depth - 1];
        if (parent->is_array) {
            sprintf(edge_out, "[%lu]", (unsigned long)parent->count);
        } else if (c->has_pending_key) {
            edge_out[0] = '.';
            copy_trunc(edge_out + 1, edge_size - 1,
                       c->pending_key, strlen(c->pending_key));
        }
        parent->count++;
    }
    c->has_pending_key = 0;

    if (!c->print_events || c->printed >= c->preview_limit) {
        path_out[0] = '\0';
        return;
    }

    copy_trunc(path_out, path_size, "$", 1);
    stored_depth = (c->depth < SAX_MAX_PATH) ? c->depth : SAX_MAX_PATH;
    for (i = 0; i < stored_depth; i++) {
        append_trunc(path_out, path_size, c->stack[i].edge);
    }
    if (c->depth > SAX_MAX_PATH) {
        append_trunc(path_out, path_size, "...");
    } else {
        append_trunc(path_out, path_size, edge_out);
    }
}

static int sax_on_object_start(void *user_ctx)
{
    sax_walker_ctx *c = (sax_walker_ctx *)user_ctx;
    char path[SAX_PATH_BUF_MAX];
    char edge[SAX_EDGE_MAX];

    c->objects++;
    c->total_events++;
    sax_begin_value(c, path, sizeof(path), edge, sizeof(edge));

    if (c->print_events && c->printed < c->preview_limit) {
        printf("  [SAX %2lu] %-28s -> { object start }\n",
               (unsigned long)(c->printed + 1), path);
        c->printed++;
    }

    if (c->depth < SAX_MAX_PATH) {
        c->stack[c->depth].is_array = 0;
        c->stack[c->depth].count = 0;
        copy_trunc(c->stack[c->depth].edge, SAX_EDGE_MAX, edge, strlen(edge));
    }
    c->depth++;
    if (c->depth > c->max_depth) {
        c->max_depth = c->depth;
    }
    return 0;
}

static int sax_on_object_end(void *user_ctx)
{
    sax_walker_ctx *c = (sax_walker_ctx *)user_ctx;

    c->total_events++;
    if (c->depth > 0) {
        c->depth--;
    }
    return 0;
}

static int sax_on_array_start(void *user_ctx)
{
    sax_walker_ctx *c = (sax_walker_ctx *)user_ctx;
    char path[SAX_PATH_BUF_MAX];
    char edge[SAX_EDGE_MAX];

    c->arrays++;
    c->total_events++;
    sax_begin_value(c, path, sizeof(path), edge, sizeof(edge));

    if (c->print_events && c->printed < c->preview_limit) {
        printf("  [SAX %2lu] %-28s -> [ array start ]\n",
               (unsigned long)(c->printed + 1), path);
        c->printed++;
    }

    if (c->depth < SAX_MAX_PATH) {
        c->stack[c->depth].is_array = 1;
        c->stack[c->depth].count = 0;
        copy_trunc(c->stack[c->depth].edge, SAX_EDGE_MAX, edge, strlen(edge));
    }
    c->depth++;
    if (c->depth > c->max_depth) {
        c->max_depth = c->depth;
    }
    return 0;
}

static int sax_on_array_end(void *user_ctx)
{
    sax_walker_ctx *c = (sax_walker_ctx *)user_ctx;

    c->total_events++;
    if (c->depth > 0) {
        c->depth--;
    }
    return 0;
}

static int sax_on_key(void *user_ctx, const char *key, size_t len)
{
    sax_walker_ctx *c = (sax_walker_ctx *)user_ctx;

    c->keys++;
    c->total_events++;
    /* Key arrives BEFORE its value; stash it until the next value callback */
    copy_trunc(c->pending_key, sizeof(c->pending_key), key, len);
    c->has_pending_key = 1;
    return 0;
}

static int sax_on_string(void *user_ctx, const char *val, size_t len)
{
    sax_walker_ctx *c = (sax_walker_ctx *)user_ctx;
    char path[SAX_PATH_BUF_MAX];
    char edge[SAX_EDGE_MAX];
    char preview[48];

    c->strings++;
    c->total_events++;
    sax_begin_value(c, path, sizeof(path), edge, sizeof(edge));

    if (c->print_events && c->printed < c->preview_limit) {
        copy_trunc(preview, sizeof(preview), val, len);
        printf("  [SAX %2lu] %-28s = \"%s\"%s (string, %lu bytes)\n",
               (unsigned long)(c->printed + 1), path, preview,
               (len >= sizeof(preview)) ? "..." : "", (unsigned long)len);
        c->printed++;
    }
    return 0;
}

static int sax_on_number(void *user_ctx, const char *raw, size_t len,
                         double num_val, long int_val, int is_int)
{
    sax_walker_ctx *c = (sax_walker_ctx *)user_ctx;
    char path[SAX_PATH_BUF_MAX];
    char edge[SAX_EDGE_MAX];

    (void)raw;
    (void)len;

    c->numbers++;
    if (is_int) {
        c->ints++;
    } else {
        c->floats++;
    }
    c->total_events++;
    sax_begin_value(c, path, sizeof(path), edge, sizeof(edge));

    if (c->print_events && c->printed < c->preview_limit) {
        if (is_int) {
            printf("  [SAX %2lu] %-28s = %ld (int)\n",
                   (unsigned long)(c->printed + 1), path, int_val);
        } else {
            printf("  [SAX %2lu] %-28s = %.6g (float)\n",
                   (unsigned long)(c->printed + 1), path, num_val);
        }
        c->printed++;
    }
    return 0;
}

static int sax_on_bool(void *user_ctx, int val)
{
    sax_walker_ctx *c = (sax_walker_ctx *)user_ctx;
    char path[SAX_PATH_BUF_MAX];
    char edge[SAX_EDGE_MAX];

    c->bools++;
    c->total_events++;
    sax_begin_value(c, path, sizeof(path), edge, sizeof(edge));

    if (c->print_events && c->printed < c->preview_limit) {
        printf("  [SAX %2lu] %-28s = %s (bool)\n",
               (unsigned long)(c->printed + 1), path, val ? "true" : "false");
        c->printed++;
    }
    return 0;
}

static int sax_on_null(void *user_ctx)
{
    sax_walker_ctx *c = (sax_walker_ctx *)user_ctx;
    char path[SAX_PATH_BUF_MAX];
    char edge[SAX_EDGE_MAX];

    c->nulls++;
    c->total_events++;
    sax_begin_value(c, path, sizeof(path), edge, sizeof(edge));

    if (c->print_events && c->printed < c->preview_limit) {
        printf("  [SAX %2lu] %-28s = null\n",
               (unsigned long)(c->printed + 1), path);
        c->printed++;
    }
    return 0;
}

static void sax_on_error(void *user_ctx, int err_code, size_t line, size_t col,
                         const char *msg)
{
    sax_walker_ctx *c = (sax_walker_ctx *)user_ctx;

    c->had_error = 1;
    c->err_code = err_code;
    c->err_line = line;
    c->err_col = col;
    copy_trunc(c->err_msg, sizeof(c->err_msg), msg, msg != NULL ? strlen(msg) : 0);
}

/* --------------------------------------------------------------------------
 * SAX Early-Abort Demo: stop parsing the instant we locate a target key!
 * -------------------------------------------------------------------------- */

typedef struct sax_find_ctx {
    const char *target_key;
    int match_next;
    int found;
    char found_val[64];
    size_t events_seen;
} sax_find_ctx;

static int find_on_key(void *user_ctx, const char *key, size_t len)
{
    sax_find_ctx *f = (sax_find_ctx *)user_ctx;

    f->events_seen++;
    if (strlen(f->target_key) == len && memcmp(key, f->target_key, len) == 0) {
        f->match_next = 1;
    } else {
        f->match_next = 0;
    }
    return 0;
}

static int find_on_string(void *user_ctx, const char *val, size_t len)
{
    sax_find_ctx *f = (sax_find_ctx *)user_ctx;

    f->events_seen++;
    if (f->match_next) {
        copy_trunc(f->found_val, sizeof(f->found_val), val, len);
        f->found = 1;
        return 1; /* Non-zero return aborts SAX immediately (JSON_ERR_ABORTED) */
    }
    return 0;
}

/* ==========================================================================
 * PART 2: DOM TREE TRAVERSAL & INSPECTION
 * ========================================================================== */

typedef struct dom_stats_ctx {
    size_t total_nodes;
    size_t objects;
    size_t arrays;
    size_t strings;
    size_t numbers;
    size_t bools;
    size_t nulls;
} dom_stats_ctx;

static int dom_count_visitor(void *node_ptr, void *user_ctx)
{
    const json_node *jn = (const json_node *)node_ptr;
    dom_stats_ctx *st = (dom_stats_ctx *)user_ctx;

    st->total_nodes++;
    switch (jn->type) {
        case JSON_OBJECT: st->objects++; break;
        case JSON_ARRAY:  st->arrays++;  break;
        case JSON_STRING: st->strings++; break;
        case JSON_NUMBER: st->numbers++; break;
        case JSON_BOOL:   st->bools++;   break;
        case JSON_NULL:   st->nulls++;   break;
    }
    return 0;
}

static const char *json_type_name(json_type t)
{
    switch (t) {
        case JSON_OBJECT: return "object";
        case JSON_ARRAY:  return "array";
        case JSON_STRING: return "string";
        case JSON_NUMBER: return "number";
        case JSON_BOOL:   return "bool";
        case JSON_NULL:   return "null";
    }
    return "unknown";
}

/* Print a compact single-line summary of a json_node using typed getters */
static void print_dom_child_summary(size_t idx, const json_node *jn)
{
    char preview[48];
    const char *s;

    printf("  [%lu] ", (unsigned long)idx);
    if (jn->key != NULL) {
        printf("\"%s\": ", sbuf_cstr(jn->key));
    }
    switch (jn->type) {
        case JSON_OBJECT:
            printf("{object, %lu direct children}\n",
                   (unsigned long)dom_child_count(jn));
            break;
        case JSON_ARRAY:
            printf("[array, %lu elements]\n",
                   (unsigned long)dom_child_count(jn));
            break;
        case JSON_STRING:
            s = json_get_cstr(jn, "");
            copy_trunc(preview, sizeof(preview), s, strlen(s));
            printf("\"%s\"%s (string)\n",
                   preview, (strlen(s) >= sizeof(preview)) ? "..." : "");
            break;
        case JSON_NUMBER:
            if (jn->is_int) {
                printf("%ld (int)\n", json_get_int(jn, 0));
            } else {
                printf("%.6g (float)\n", json_get_num(jn, 0.0));
            }
            break;
        case JSON_BOOL:
            printf("%s (bool)\n", json_get_bool(jn, 0) ? "true" : "false");
            break;
        case JSON_NULL:
            printf("null\n");
            break;
    }
}

/* Minimal zero-overhead SAX counter callback used for the pure speed benchmark */
static int bench_on_obj(void *ctx)
{
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_arr(void *ctx)
{
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_str(void *ctx, const char *val, size_t len)
{
    (void)val;
    (void)len;
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_num(void *ctx, const char *raw, size_t len,
                        double d, long l, int is_int)
{
    (void)raw;
    (void)len;
    (void)d;
    (void)l;
    (void)is_int;
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_bool(void *ctx, int v)
{
    (void)v;
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_null(void *ctx)
{
    (*(size_t *)ctx)++;
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int json_test(int argc, char *argv[])
{
    const char *input_file = (argc >= 2) ? argv[1] : NULL;
    char *json_buf = NULL;
    size_t json_len = 0;

    json_sax_callbacks sax_cb;
    sax_walker_ctx sax_ctx;
    int sax_rc;
    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 stage_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;

    dom_tree *doc = NULL;
    json_error jerr;
    json_node *root;
    dom_stats_ctx dom_st;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (input_file != NULL) {
        json_buf = slurp_file(input_file, &json_len);
        if (json_buf == NULL) {
            fprintf(stderr, "Error: cannot read JSON file \"%s\".\n", input_file);
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: file \"%s\" (%lu bytes)\n\n",
               input_file, (unsigned long)json_len);
    } else {
        json_buf = build_fallback_json(&json_len);
        if (json_buf == NULL) {
            fprintf(stderr, "Error: out of memory building fallback JSON.\n");
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: built-in sample JSON (%lu bytes; pass a .json file as argv[1] to parse yours)\n\n",
               (unsigned long)json_len);
    }

    /* ======================================================================
     * PART 1: STREAMING SAX PARSER
     * ====================================================================== */
    printf("=== Part 1: Streaming SAX Parser (Zero-DOM State Machine) ===\n");
    memset(&sax_cb, 0, sizeof(sax_cb));
    sax_cb.on_object_start = sax_on_object_start;
    sax_cb.on_object_end   = sax_on_object_end;
    sax_cb.on_array_start  = sax_on_array_start;
    sax_cb.on_array_end    = sax_on_array_end;
    sax_cb.on_key          = sax_on_key;
    sax_cb.on_string       = sax_on_string;
    sax_cb.on_number       = sax_on_number;
    sax_cb.on_bool         = sax_on_bool;
    sax_cb.on_null         = sax_on_null;
    sax_cb.on_error        = sax_on_error;

    memset(&sax_ctx, 0, sizeof(sax_ctx));
    sax_ctx.print_events  = 1;
    sax_ctx.preview_limit = SAX_PREVIEW_LIMIT;

    stage_us = dg_dt_tick_us64();
    if (input_file != NULL) {
        sax_rc = json_sax_parse_file(input_file, NULL, &sax_cb, &sax_ctx, JSON_ENC_AUTO);
    } else {
        sax_rc = json_sax_parse_str(json_buf, json_len, &sax_cb, &sax_ctx, JSON_ENC_AUTO);
    }
    stage_us = dg_dt_tick_us64() - stage_us;

    if (sax_rc != JSON_OK) {
        fprintf(stderr, "SAX parse failed (code=%d) at line %lu, col %lu: %s\n",
                sax_rc, (unsigned long)sax_ctx.err_line,
                (unsigned long)sax_ctx.err_col, sax_ctx.err_msg);
        rc = -1;
    } else {
        size_t total_values = sax_ctx.objects + sax_ctx.arrays + sax_ctx.strings +
                              sax_ctx.numbers + sax_ctx.bools + sax_ctx.nulls;
        if (total_values > sax_ctx.preview_limit) {
            printf("  ... (%lu more values omitted from preview)\n",
                   (unsigned long)(total_values - sax_ctx.preview_limit));
        }
        printf("SAX summary (%.3f ms): events=%lu, values=%lu, max_depth=%lu\n",
               (double)stage_us / 1000.0,
               (unsigned long)sax_ctx.total_events,
               (unsigned long)total_values,
               (unsigned long)sax_ctx.max_depth);
        printf("  objects=%lu, arrays=%lu, keys=%lu, strings=%lu, numbers=%lu (int=%lu, float=%lu), bools=%lu, nulls=%lu\n",
               (unsigned long)sax_ctx.objects,
               (unsigned long)sax_ctx.arrays,
               (unsigned long)sax_ctx.keys,
               (unsigned long)sax_ctx.strings,
               (unsigned long)sax_ctx.numbers,
               (unsigned long)sax_ctx.ints,
               (unsigned long)sax_ctx.floats,
               (unsigned long)sax_ctx.bools,
               (unsigned long)sax_ctx.nulls);
    }

    /* Demonstrate SAX early abort & error diagnostics on small inline snippets */
    if (rc == 0) {
        const char *abort_json =
            "{\"first\":\"skip\",\"target\":\"FOUND_EARLY\",\"tail\":[1,2,3,4,5]}";
        const char *bad_json = "{\"ok\": 1, \"broken\": [1, 2, ]}";
        json_sax_callbacks find_cb;
        sax_find_ctx find_ctx;
        sax_walker_ctx err_ctx;
        int abort_rc;
        int err_rc;

        memset(&find_cb, 0, sizeof(find_cb));
        find_cb.on_key    = find_on_key;
        find_cb.on_string = find_on_string;
        memset(&find_ctx, 0, sizeof(find_ctx));
        find_ctx.target_key = "target";

        abort_rc = json_sax_parse_str(abort_json, strlen(abort_json),
                                      &find_cb, &find_ctx, JSON_ENC_UTF8);
        printf("[Synthetic test] SAX early-abort : rc=%d (JSON_ERR_ABORTED=%d), found=%d (\"%s\") after %lu events\n",
               abort_rc, JSON_ERR_ABORTED, find_ctx.found, find_ctx.found_val,
               (unsigned long)find_ctx.events_seen);

        memset(&err_ctx, 0, sizeof(err_ctx));
        err_rc = json_sax_parse_str(bad_json, strlen(bad_json),
                                    &sax_cb, &err_ctx, JSON_ENC_UTF8);
        printf("[Synthetic test] SAX bad JSON    : rc=%d at line %lu, col %lu -> \"%s\"\n\n",
               err_rc, (unsigned long)err_ctx.err_line,
               (unsigned long)err_ctx.err_col, err_ctx.err_msg);
    }

    /* ======================================================================
     * PART 2: HIERARCHICAL DOM PARSER
     * ====================================================================== */
    if (rc == 0) {
        printf("=== Part 2: Hierarchical DOM Parser (dom_tree + sbuf) ===\n");
        memset(&jerr, 0, sizeof(jerr));
        stage_us = dg_dt_tick_us64();
        if (input_file != NULL) {
            doc = json_parse_file(input_file, NULL, JSON_ENC_AUTO, &jerr);
        } else {
            doc = json_parse_str(json_buf, json_len, JSON_ENC_AUTO, &jerr);
        }
        stage_us = dg_dt_tick_us64() - stage_us;

        if (doc == NULL) {
            fprintf(stderr, "DOM parse failed (code=%d) at line %lu, col %lu: %s\n",
                    jerr.code, (unsigned long)jerr.line,
                    (unsigned long)jerr.col, jerr.msg);
            rc = -1;
        }
    }

    if (rc == 0 && doc != NULL) {
        dom_iter it;
        json_node *child;
        size_t shown = 0;
        size_t total_children;
        sbuf *compact_out;
        sbuf *pretty_out;

        root = json_root(doc);
        memset(&dom_st, 0, sizeof(dom_st));
        if (root != NULL) {
            (void)dom_traverse(root, DOM_TRAVERSE_PRE, dom_count_visitor, &dom_st);
        }

        printf("DOM built in %.3f ms: dom_size=%lu, root type=%s\n",
               (double)stage_us / 1000.0,
               (unsigned long)dom_size(doc),
               root != NULL ? json_type_name(root->type) : "none");
        printf("DOM traverse tally  : objects=%lu, arrays=%lu, strings=%lu, numbers=%lu, bools=%lu, nulls=%lu\n",
               (unsigned long)dom_st.objects,
               (unsigned long)dom_st.arrays,
               (unsigned long)dom_st.strings,
               (unsigned long)dom_st.numbers,
               (unsigned long)dom_st.bools,
               (unsigned long)dom_st.nulls);

        /* Cross-check SAX value count vs DOM node count */
        {
            size_t sax_values = sax_ctx.objects + sax_ctx.arrays + sax_ctx.strings +
                                sax_ctx.numbers + sax_ctx.bools + sax_ctx.nulls;
            printf("SAX vs DOM integrity: %s (SAX values=%lu, DOM nodes=%lu)\n",
                   (sax_values == dom_st.total_nodes) ? "MATCH" : "MISMATCH",
                   (unsigned long)sax_values,
                   (unsigned long)dom_st.total_nodes);
        }

        /* Inspect direct children of root via dom_iter_children + getters */
        if (root != NULL && (root->type == JSON_OBJECT || root->type == JSON_ARRAY)) {
            total_children = dom_child_count(root);
            printf("\nTop-level children (showing up to %d of %lu):\n",
                   DOM_CHILD_PREVIEW, (unsigned long)total_children);
            dom_iter_children(&it, root);
            while ((child = (json_node *)dom_iter_next(&it)) != NULL &&
                   shown < DOM_CHILD_PREVIEW) {
                print_dom_child_summary(shown, child);
                shown++;
            }

            /* Show direct lookup API (json_object_get / json_array_get) */
            if (root->type == JSON_OBJECT) {
                const json_node *first_ch = (const json_node *)dom_first_child(root);
                if (first_ch != NULL && first_ch->key != NULL) {
                    const char *k = sbuf_cstr(first_ch->key);
                    json_node *hit = json_object_get(root, k);
                    printf("json_object_get(root, \"%s\") -> %s (type=%s)\n",
                           k, (hit == first_ch) ? "FOUND" : "MISS",
                           hit != NULL ? json_type_name(hit->type) : "none");
                }
            } else if (root->type == JSON_ARRAY && total_children > 0) {
                json_node *elem0 = json_array_get(root, 0);
                printf("json_array_get(root, 0) -> %s (type=%s)\n",
                       elem0 != NULL ? "FOUND" : "MISS",
                       elem0 != NULL ? json_type_name(elem0->type) : "none");
            }
        }

        /* Show visual tree dump on small documents */
        if (dom_size(doc) <= 40) {
            printf("\nDOM tree diagram (json_dump_tree):\n");
            json_dump_tree(doc, stdout);
        }

        /* Round-trip serialization into sbuf (compact vs pretty) */
        compact_out = sbuf_init(256);
        pretty_out  = sbuf_init(256);
        if (compact_out != NULL && pretty_out != NULL) {
            if (json_to_sbuf(doc, compact_out, 0) == JSON_OK &&
                json_to_sbuf(doc, pretty_out, 1) == JSON_OK) {
                printf("\nSerialization via json_to_sbuf(): compact=%lu bytes, pretty=%lu bytes\n",
                       (unsigned long)sbuf_len(compact_out),
                       (unsigned long)sbuf_len(pretty_out));
            }
        }
        sbuf_kill(compact_out);
        sbuf_kill(pretty_out);

        /* Demonstrate DOM error reporting on malformed JSON */
        {
            const char *bad_dom = "{ \"key\": \"unterminated";
            dom_tree *fail_doc;
            memset(&jerr, 0, sizeof(jerr));
            fail_doc = json_parse_str(bad_dom, strlen(bad_dom), JSON_ENC_UTF8, &jerr);
            printf("[Synthetic test] DOM bad JSON    : doc=%s, code=%d at line %lu, col %lu -> \"%s\"\n\n",
                   fail_doc == NULL ? "NULL" : "NON-NULL",
                   jerr.code, (unsigned long)jerr.line,
                   (unsigned long)jerr.col, jerr.msg);
            if (fail_doc != NULL) {
                json_kill(fail_doc);
            }
        }

        json_kill(doc);
        doc = NULL;
    }

    /* ======================================================================
     * PART 3: SAX VS DOM IN-MEMORY THROUGHPUT BENCHMARK
     * ====================================================================== */
    if (rc == 0 && json_len > 0) {
        size_t iters;
        size_t k;
        size_t sax_sink = 0;
        size_t dom_sink = 0;
        json_sax_callbacks bench_cb;
        dg_dt_u64 sax_t0_ms, sax_t0_us, sax_dt_ms, sax_dt_us;
        dg_dt_u64 dom_t0_ms, dom_t0_us, dom_dt_ms, dom_dt_us;
        double sax_ms, dom_ms;
        double total_mb;

        /* Pick an iteration count proportional to input size (~4 MB target) */
        iters = (size_t)(4194304UL / (unsigned long)(json_len > 0 ? json_len : 1));
        if (iters < 3) {
            iters = 3;
        } else if (iters > 500) {
            iters = 500;
        }
        total_mb = ((double)json_len * (double)iters) / (1024.0 * 1024.0);

        printf("=== Part 3: SAX vs DOM Benchmark (%lu iterations x %lu bytes = %.2f MB) ===\n",
               (unsigned long)iters, (unsigned long)json_len, total_mb);

        memset(&bench_cb, 0, sizeof(bench_cb));
        bench_cb.on_object_start = bench_on_obj;
        bench_cb.on_array_start  = bench_on_arr;
        bench_cb.on_string       = bench_on_str;
        bench_cb.on_number       = bench_on_num;
        bench_cb.on_bool         = bench_on_bool;
        bench_cb.on_null         = bench_on_null;

        /* Benchmark 1: Streaming SAX */
        sax_t0_ms = dg_dt_tick_count64();
        sax_t0_us = dg_dt_tick_us64();
        for (k = 0; k < iters; k++) {
            if (json_sax_parse_str(json_buf, json_len,
                                   &bench_cb, &sax_sink, JSON_ENC_AUTO) != JSON_OK) {
                rc = -1;
                break;
            }
        }
        sax_dt_ms = dg_dt_tick_count64() - sax_t0_ms;
        sax_dt_us = dg_dt_tick_us64() - sax_t0_us;
        sax_ms = (double)sax_dt_us / 1000.0;

        /* Benchmark 2: DOM build + teardown */
        dom_t0_ms = dg_dt_tick_count64();
        dom_t0_us = dg_dt_tick_us64();
        for (k = 0; rc == 0 && k < iters; k++) {
            dom_tree *t = json_parse_str(json_buf, json_len, JSON_ENC_AUTO, NULL);
            if (t == NULL) {
                rc = -1;
                break;
            }
            dom_sink += dom_size(t);
            json_kill(t);
        }
        dom_dt_ms = dg_dt_tick_count64() - dom_t0_ms;
        dom_dt_us = dg_dt_tick_us64() - dom_t0_us;
        dom_ms = (double)dom_dt_us / 1000.0;

        if (rc == 0) {
            printf("  SAX (zero-DOM stream) : %8.3f ms (%lu ms tick) | %7.2f MB/s (values=%lu)\n",
                   sax_ms, (unsigned long)sax_dt_ms,
                   (sax_ms > 0.0) ? (total_mb / (sax_ms / 1000.0)) : 0.0,
                   (unsigned long)sax_sink);
            printf("  DOM (build + destroy) : %8.3f ms (%lu ms tick) | %7.2f MB/s (nodes=%lu)\n",
                   dom_ms, (unsigned long)dom_dt_ms,
                   (dom_ms > 0.0) ? (total_mb / (dom_ms / 1000.0)) : 0.0,
                   (unsigned long)dom_sink);
            if (sax_ms > 0.0) {
                printf("  SAX speedup over DOM  : %.2fx\n", dom_ms / sax_ms);
            }
        }
    }

    free(json_buf);

    /* Release internal dom & sbuf slab pools cleanly (0 Valgrind leaks) */
    dom_pool_shutdown();
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] json_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return json_test(argc, argv);
}
#endif
