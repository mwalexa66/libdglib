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
 * @file sample_xml.c
 * @brief Beginner tutorial & benchmark for the libdglib SAX and DOM XML parser.
 *
 * Demonstrates:
 *  - Part 1: Streaming SAX parsing -- maintaining an explicit XPath element
 *            stack inside @c user_ctx so callbacks know the full tag hierarchy
 *            (e.g. @c /flightplan/route/waypoint/@icao) with zero DOM
 *            allocations, plus early abort (@c XML_ERR_ABORTED) and tag
 *            mismatch diagnostics (@c XML_ERR_TAG_MISMATCH).
 *  - Part 2: Hierarchical DOM parsing -- loading the same XML into a
 *            @c dom_tree, traversing all node kinds (@c XML_ELEMENT,
 *            @c XML_ATTRIBUTE, @c XML_TEXT, @c XML_CDATA, @c XML_COMMENT,
 *            @c XML_PI), navigating attributes and child elements, live
 *            attribute mutation (@c xml_set_attr / @c xml_remove_attr),
 *            tree diagram dump (@c xml_dump_tree), and compact vs pretty
 *            serialization via @c xml_to_sbuf().
 *  - Part 3: Head-to-head SAX vs DOM throughput benchmark (ms & MB/s).
 *
 * Usage:
 *   sample_xml [path/to/file.xml]
 *   (Uses a built-in XML document when no file path is provided.)
 */

#include "libdglib.h"
#include "xml.h"
#include "dom.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define XML_SAX_MAX_DEPTH  64
#define XML_SAX_TAG_MAX    64
#define XML_SAX_PATH_MAX   512
#define XML_PREVIEW_LIMIT  26
#define XML_DOM_PREVIEW    10

/* Built-in fallback XML (short C89 string literals <= 509 bytes each) */
static const char *g_builtin_xml_lines[] = {
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n",
    "<flightplan id=\"FP-001\" status=\"active\">\n",
    "  <!-- Sample Thailand domestic route with entities & CDATA -->\n",
    "  <?nav-hint cycle=\"2603\"?>\n",
    "  <aircraft reg=\"HS-DGL\" type=\"A320\"/>\n",
    "  <route origin=\"VTBS\" dest=\"VTSP\">\n",
    "    <waypoint icao=\"BKK\" alt_ft=\"5000\">Suvarnabhumi &amp; TMA</waypoint>\n",
    "    <waypoint icao=\"GOMES\" airway=\"V16\" alt_ft=\"28000\">Gulf Entry</waypoint>\n",
    "    <waypoint icao=\"SRT\" airway=\"DCT\" alt_ft=\"28000\">Surat Thani VOR</waypoint>\n",
    "    <waypoint icao=\"ALEP\" airway=\"V14\" alt_ft=\"12000\">Phuket Arrival</waypoint>\n",
    "  </route>\n",
    "  <remarks><![CDATA[Cleared direct <SRT> when traffic & weather permit.]]></remarks>\n",
    "</flightplan>\n",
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

/* Check whether a text chunk consists solely of ASCII whitespace */
static int is_all_ws(const char *s, size_t len)
{
    size_t i;

    for (i = 0; i < len; i++) {
        char ch = s[i];
        if (ch != ' ' && ch != '\t' && ch != '\r' && ch != '\n') {
            return 0;
        }
    }
    return 1;
}

/* Load an entire file into a malloc'd buffer for in-memory benchmarking */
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

static char *build_fallback_xml(size_t *out_len)
{
    sbuf *sb;
    size_t i;
    char *copy;

    *out_len = 0;
    sb = sbuf_init(512);
    if (sb == NULL) {
        return NULL;
    }
    for (i = 0; g_builtin_xml_lines[i] != NULL; i++) {
        if (sbuf_append_cstr(sb, g_builtin_xml_lines[i]) != 0) {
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
 * PART 1: STREAMING XML SAX STATE MACHINE (Beginner Tutorial)
 *
 * XML SAX fires events in document order without building a tree:
 *   1. on_elem_start("<tag")    -> push "tag" onto our XPath stack
 *   2. on_attr("k", "v")        -> attribute belongs to stack[depth - 1]
 *   3. on_elem_open_end(">")    -> opening tag finished (note is_self_closing)
 *   4. on_text / on_cdata / ... -> child content inside stack[depth - 1]
 *   5. on_elem_end("</tag>")    -> pop stack[depth - 1]
 * ========================================================================== */

typedef struct xml_sax_walker_ctx {
    /* Explicit element tag stack for XPath reconstruction */
    char stack[XML_SAX_MAX_DEPTH][XML_SAX_TAG_MAX];
    size_t depth;
    size_t max_depth;

    /* Counters */
    size_t elements;
    size_t self_closing;
    size_t attributes;
    size_t text_nodes;
    size_t cdata_nodes;
    size_t comments;
    size_t pis;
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
} xml_sax_walker_ctx;

/* Render current XPath from element stack (e.g. "/flightplan/route/waypoint") */
static void sax_format_xpath(const xml_sax_walker_ctx *c, char *out, size_t out_size)
{
    size_t i;
    size_t stored;

    if (c->depth == 0) {
        copy_trunc(out, out_size, "/", 1);
        return;
    }
    out[0] = '\0';
    stored = (c->depth < XML_SAX_MAX_DEPTH) ? c->depth : XML_SAX_MAX_DEPTH;
    for (i = 0; i < stored; i++) {
        append_trunc(out, out_size, "/");
        append_trunc(out, out_size, c->stack[i]);
    }
    if (c->depth > XML_SAX_MAX_DEPTH) {
        append_trunc(out, out_size, "/...");
    }
}

static int sax_on_elem_start(void *user_ctx, const char *name, size_t name_len)
{
    xml_sax_walker_ctx *c = (xml_sax_walker_ctx *)user_ctx;
    char xpath[XML_SAX_PATH_MAX];

    c->elements++;
    c->total_events++;
    if (c->depth < XML_SAX_MAX_DEPTH) {
        copy_trunc(c->stack[c->depth], XML_SAX_TAG_MAX, name, name_len);
    }
    c->depth++;
    if (c->depth > c->max_depth) {
        c->max_depth = c->depth;
    }

    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_xpath(c, xpath, sizeof(xpath));
        printf("  [SAX %2lu] %-32s <element start>\n",
               (unsigned long)(c->printed + 1), xpath);
        c->printed++;
    }
    return 0;
}

static int sax_on_attr(void *user_ctx, const char *name, size_t name_len,
                       const char *val, size_t val_len)
{
    xml_sax_walker_ctx *c = (xml_sax_walker_ctx *)user_ctx;
    char xpath[XML_SAX_PATH_MAX];
    char aname[48];
    char aval[48];

    c->attributes++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_xpath(c, xpath, sizeof(xpath));
        copy_trunc(aname, sizeof(aname), name, name_len);
        copy_trunc(aval, sizeof(aval), val, val_len);
        append_trunc(xpath, sizeof(xpath), "/@");
        append_trunc(xpath, sizeof(xpath), aname);
        printf("  [SAX %2lu] %-32s = \"%s\"%s (attr)\n",
               (unsigned long)(c->printed + 1), xpath, aval,
               (val_len >= sizeof(aval)) ? "..." : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_elem_open_end(void *user_ctx, const char *name, size_t name_len,
                                int is_self_closing)
{
    xml_sax_walker_ctx *c = (xml_sax_walker_ctx *)user_ctx;

    (void)name;
    (void)name_len;
    c->total_events++;
    if (is_self_closing) {
        c->self_closing++;
    }
    return 0;
}

static int sax_on_elem_end(void *user_ctx, const char *name, size_t name_len)
{
    xml_sax_walker_ctx *c = (xml_sax_walker_ctx *)user_ctx;

    (void)name;
    (void)name_len;
    c->total_events++;
    if (c->depth > 0) {
        c->depth--;
    }
    return 0;
}

static int sax_on_text(void *user_ctx, const char *text, size_t len)
{
    xml_sax_walker_ctx *c = (xml_sax_walker_ctx *)user_ctx;
    char xpath[XML_SAX_PATH_MAX];
    char preview[48];

    c->total_events++;
    if (is_all_ws(text, len)) {
        return 0;
    }
    c->text_nodes++;

    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_xpath(c, xpath, sizeof(xpath));
        copy_trunc(preview, sizeof(preview), text, len);
        printf("  [SAX %2lu] %-32s text() = \"%s\"%s\n",
               (unsigned long)(c->printed + 1), xpath, preview,
               (len >= sizeof(preview)) ? "..." : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_cdata(void *user_ctx, const char *data, size_t len)
{
    xml_sax_walker_ctx *c = (xml_sax_walker_ctx *)user_ctx;
    char xpath[XML_SAX_PATH_MAX];
    char preview[48];

    c->cdata_nodes++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_xpath(c, xpath, sizeof(xpath));
        copy_trunc(preview, sizeof(preview), data, len);
        printf("  [SAX %2lu] %-32s <![CDATA[\"%s\"%s]]>\n",
               (unsigned long)(c->printed + 1), xpath, preview,
               (len >= sizeof(preview)) ? "..." : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_comment(void *user_ctx, const char *text, size_t len)
{
    xml_sax_walker_ctx *c = (xml_sax_walker_ctx *)user_ctx;
    char xpath[XML_SAX_PATH_MAX];
    char preview[44];

    c->comments++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_xpath(c, xpath, sizeof(xpath));
        copy_trunc(preview, sizeof(preview), text, len);
        printf("  [SAX %2lu] %-32s <!--%s%s-->\n",
               (unsigned long)(c->printed + 1), xpath, preview,
               (len >= sizeof(preview)) ? "..." : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_pi(void *user_ctx, const char *target, size_t target_len,
                     const char *data, size_t data_len)
{
    xml_sax_walker_ctx *c = (xml_sax_walker_ctx *)user_ctx;
    char xpath[XML_SAX_PATH_MAX];
    char tbuf[32];
    char dbuf[36];

    c->pis++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_xpath(c, xpath, sizeof(xpath));
        copy_trunc(tbuf, sizeof(tbuf), target, target_len);
        copy_trunc(dbuf, sizeof(dbuf), data, data_len);
        printf("  [SAX %2lu] %-32s <?%s %s?>\n",
               (unsigned long)(c->printed + 1), xpath, tbuf, dbuf);
        c->printed++;
    }
    return 0;
}

static void sax_on_error(void *user_ctx, int err_code, size_t line, size_t col,
                         const char *msg)
{
    xml_sax_walker_ctx *c = (xml_sax_walker_ctx *)user_ctx;

    c->had_error = 1;
    c->err_code = err_code;
    c->err_line = line;
    c->err_col = col;
    copy_trunc(c->err_msg, sizeof(c->err_msg), msg, msg != NULL ? strlen(msg) : 0);
}

/* --------------------------------------------------------------------------
 * SAX Early-Abort Demo: stop parsing immediately when target tag/attr matches
 * -------------------------------------------------------------------------- */

typedef struct xml_find_ctx {
    const char *target_attr;
    char found_val[64];
    int found;
    size_t events_seen;
} xml_find_ctx;

static int xml_find_on_attr(void *user_ctx, const char *name, size_t name_len,
                            const char *val, size_t val_len)
{
    xml_find_ctx *f = (xml_find_ctx *)user_ctx;

    f->events_seen++;
    if (strlen(f->target_attr) == name_len &&
        memcmp(name, f->target_attr, name_len) == 0) {
        copy_trunc(f->found_val, sizeof(f->found_val), val, val_len);
        f->found = 1;
        return 1; /* Abort SAX stream immediately with XML_ERR_ABORTED */
    }
    return 0;
}

/* ==========================================================================
 * PART 2: DOM TREE TRAVERSAL & INSPECTION
 * ========================================================================== */

typedef struct xml_dom_stats {
    size_t total_nodes;
    size_t elements;
    size_t attributes;
    size_t text_nodes;
    size_t cdata_nodes;
    size_t comments;
    size_t pis;
} xml_dom_stats;

static int xml_dom_count_visitor(void *node_ptr, void *user_ctx)
{
    const xml_node *n = (const xml_node *)node_ptr;
    xml_dom_stats *st = (xml_dom_stats *)user_ctx;

    st->total_nodes++;
    switch (n->type) {
        case XML_ELEMENT:   st->elements++;    break;
        case XML_ATTRIBUTE: st->attributes++;  break;
        case XML_TEXT:      st->text_nodes++;  break;
        case XML_CDATA:     st->cdata_nodes++; break;
        case XML_COMMENT:   st->comments++;    break;
        case XML_PI:        st->pis++;         break;
    }
    return 0;
}

/* Minimal zero-overhead SAX callbacks for pure throughput benchmarking */
static int bench_on_elem(void *ctx, const char *name, size_t len)
{
    (void)name;
    (void)len;
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_attr(void *ctx, const char *n, size_t nl,
                         const char *v, size_t vl)
{
    (void)n;
    (void)nl;
    (void)v;
    (void)vl;
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_text(void *ctx, const char *t, size_t l)
{
    (void)t;
    (void)l;
    (*(size_t *)ctx)++;
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int xml_test(int argc, char *argv[])
{
    const char *input_file = (argc >= 2) ? argv[1] : NULL;
    const int parse_opts = XML_OPT_KEEP_COMMENTS | XML_OPT_KEEP_PI;
    char *xml_buf = NULL;
    size_t xml_len = 0;

    xml_sax_callbacks sax_cb;
    xml_sax_walker_ctx sax_ctx;
    int sax_rc;
    dom_tree *doc = NULL;
    xml_error xerr;
    xml_node *root;
    xml_dom_stats dom_st;

    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 stage_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (input_file != NULL) {
        xml_buf = slurp_file(input_file, &xml_len);
        if (xml_buf == NULL) {
            fprintf(stderr, "Error: cannot read XML file \"%s\".\n", input_file);
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: file \"%s\" (%lu bytes)\n\n",
               input_file, (unsigned long)xml_len);
    } else {
        xml_buf = build_fallback_xml(&xml_len);
        if (xml_buf == NULL) {
            fprintf(stderr, "Error: out of memory building fallback XML.\n");
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: built-in sample XML (%lu bytes; pass an .xml file as argv[1] to parse yours)\n\n",
               (unsigned long)xml_len);
    }

    /* ======================================================================
     * PART 1: STREAMING XML SAX PARSER
     * ====================================================================== */
    printf("=== Part 1: Streaming XML SAX Parser (Zero-DOM XPath Stack) ===\n");
    memset(&sax_cb, 0, sizeof(sax_cb));
    sax_cb.on_elem_start    = sax_on_elem_start;
    sax_cb.on_attr          = sax_on_attr;
    sax_cb.on_elem_open_end = sax_on_elem_open_end;
    sax_cb.on_elem_end      = sax_on_elem_end;
    sax_cb.on_text          = sax_on_text;
    sax_cb.on_cdata         = sax_on_cdata;
    sax_cb.on_comment       = sax_on_comment;
    sax_cb.on_pi            = sax_on_pi;
    sax_cb.on_error         = sax_on_error;

    memset(&sax_ctx, 0, sizeof(sax_ctx));
    sax_ctx.print_events  = 1;
    sax_ctx.preview_limit = XML_PREVIEW_LIMIT;

    stage_us = dg_dt_tick_us64();
    if (input_file != NULL) {
        sax_rc = xml_sax_parse_file(input_file, &sax_cb, &sax_ctx,
                                    XML_ENC_AUTO, parse_opts);
    } else {
        sax_rc = xml_sax_parse_str(xml_buf, xml_len, &sax_cb, &sax_ctx,
                                   XML_ENC_AUTO, parse_opts);
    }
    stage_us = dg_dt_tick_us64() - stage_us;

    if (sax_rc != XML_OK) {
        fprintf(stderr, "SAX parse failed (code=%d) at line %lu, col %lu: %s\n",
                sax_rc, (unsigned long)sax_ctx.err_line,
                (unsigned long)sax_ctx.err_col, sax_ctx.err_msg);
        rc = -1;
    } else {
        size_t total_printable = sax_ctx.elements + sax_ctx.attributes +
                                 sax_ctx.text_nodes + sax_ctx.cdata_nodes +
                                 sax_ctx.comments + sax_ctx.pis;
        if (total_printable > sax_ctx.preview_limit) {
            printf("  ... (%lu more events omitted from preview)\n",
                   (unsigned long)(total_printable - sax_ctx.preview_limit));
        }
        printf("SAX summary (%.3f ms): events=%lu, max_depth=%lu\n",
               (double)stage_us / 1000.0,
               (unsigned long)sax_ctx.total_events,
               (unsigned long)sax_ctx.max_depth);
        printf("  elements=%lu (self_closing=%lu), attrs=%lu, text=%lu, cdata=%lu, comments=%lu, pi=%lu\n",
               (unsigned long)sax_ctx.elements,
               (unsigned long)sax_ctx.self_closing,
               (unsigned long)sax_ctx.attributes,
               (unsigned long)sax_ctx.text_nodes,
               (unsigned long)sax_ctx.cdata_nodes,
               (unsigned long)sax_ctx.comments,
               (unsigned long)sax_ctx.pis);
    }

    /* Demonstrate SAX early-abort & tag-mismatch diagnostics on inline XML */
    if (rc == 0) {
        const char *abort_xml =
            "<list><item id=\"1\"/><item target=\"HIT_EARLY\"/><item id=\"3\"/></list>";
        const char *bad_xml = "<root><open></wrong></root>";
        xml_sax_callbacks find_cb;
        xml_find_ctx find_ctx;
        xml_sax_walker_ctx err_ctx;
        int abort_rc;
        int err_rc;

        memset(&find_cb, 0, sizeof(find_cb));
        find_cb.on_attr = xml_find_on_attr;
        memset(&find_ctx, 0, sizeof(find_ctx));
        find_ctx.target_attr = "target";

        abort_rc = xml_sax_parse_str(abort_xml, strlen(abort_xml),
                                     &find_cb, &find_ctx, XML_ENC_UTF8, XML_OPT_DEFAULT);
        printf("[Synthetic test] SAX early-abort : rc=%d (XML_ERR_ABORTED=%d), found=%d (\"%s\") after %lu attrs\n",
               abort_rc, XML_ERR_ABORTED, find_ctx.found, find_ctx.found_val,
               (unsigned long)find_ctx.events_seen);

        memset(&err_ctx, 0, sizeof(err_ctx));
        err_rc = xml_sax_parse_str(bad_xml, strlen(bad_xml),
                                   &sax_cb, &err_ctx, XML_ENC_UTF8, XML_OPT_DEFAULT);
        printf("[Synthetic test] SAX bad XML     : rc=%d (TAG_MISMATCH=%d) at line %lu, col %lu -> \"%s\"\n\n",
               err_rc, XML_ERR_TAG_MISMATCH,
               (unsigned long)err_ctx.err_line,
               (unsigned long)err_ctx.err_col, err_ctx.err_msg);
    }

    /* ======================================================================
     * PART 2: HIERARCHICAL XML DOM PARSER & MUTATION
     * ====================================================================== */
    if (rc == 0) {
        printf("=== Part 2: Hierarchical XML DOM Parser (dom_tree + sbuf) ===\n");
        memset(&xerr, 0, sizeof(xerr));
        stage_us = dg_dt_tick_us64();
        if (input_file != NULL) {
            doc = xml_parse_file(input_file, XML_ENC_AUTO, parse_opts, &xerr);
        } else {
            doc = xml_parse_str(xml_buf, xml_len, XML_ENC_AUTO, parse_opts, &xerr);
        }
        stage_us = dg_dt_tick_us64() - stage_us;

        if (doc == NULL) {
            fprintf(stderr, "DOM parse failed (code=%d) at line %lu, col %lu: %s\n",
                    xerr.code, (unsigned long)xerr.line,
                    (unsigned long)xerr.col, xerr.msg);
            rc = -1;
        }
    }

    if (rc == 0 && doc != NULL) {
        xml_node *attr;
        xml_node *child;
        size_t shown = 0;
        sbuf *compact_out;
        sbuf *pretty_out;

        root = xml_root(doc);
        memset(&dom_st, 0, sizeof(dom_st));
        if (root != NULL) {
            (void)dom_traverse(root, DOM_TRAVERSE_PRE, xml_dom_count_visitor, &dom_st);
        }

        printf("DOM built in %.3f ms: dom_size=%lu, root=<%s>\n",
               (double)stage_us / 1000.0,
               (unsigned long)dom_size(doc),
               (root != NULL && root->name != NULL) ? sbuf_cstr(root->name) : "");
        printf("DOM traverse tally  : elements=%lu, attrs=%lu, text=%lu, cdata=%lu, comments=%lu, pi=%lu\n",
               (unsigned long)dom_st.elements,
               (unsigned long)dom_st.attributes,
               (unsigned long)dom_st.text_nodes,
               (unsigned long)dom_st.cdata_nodes,
               (unsigned long)dom_st.comments,
               (unsigned long)dom_st.pis);
        printf("SAX vs DOM integrity: %s (elements=%lu/%lu, attrs=%lu/%lu, cdata=%lu/%lu)\n",
               (sax_ctx.elements == dom_st.elements &&
                sax_ctx.attributes == dom_st.attributes &&
                sax_ctx.cdata_nodes == dom_st.cdata_nodes) ? "MATCH" : "DIFF",
               (unsigned long)sax_ctx.elements, (unsigned long)dom_st.elements,
               (unsigned long)sax_ctx.attributes, (unsigned long)dom_st.attributes,
               (unsigned long)sax_ctx.cdata_nodes, (unsigned long)dom_st.cdata_nodes);

        /* Inspect root attributes & direct child elements */
        if (root != NULL) {
            printf("\nRoot attributes:");
            attr = xml_first_attr(root);
            if (attr == NULL) {
                printf(" (none)");
            }
            while (attr != NULL) {
                printf(" %s=\"%s\"",
                       attr->name != NULL ? sbuf_cstr(attr->name) : "",
                       attr->value != NULL ? sbuf_cstr(attr->value) : "");
                attr = xml_next_attr(attr);
            }
            printf("\n");

            printf("Direct child elements (up to %d):\n", XML_DOM_PREVIEW);
            for (child = xml_first_child_elem(root);
                 child != NULL && shown < XML_DOM_PREVIEW;
                 child = xml_next_sibling_elem(child)) {
                const char *tag = (child->name != NULL) ? sbuf_cstr(child->name) : "";
                const char *txt = xml_elem_text_cstr(child, NULL);
                xml_node *first_a = xml_first_attr(child);
                printf("  [%lu] <%s>", (unsigned long)shown, tag);
                if (first_a != NULL) {
                    printf(" (first attr %s=\"%s\")",
                           sbuf_cstr(first_a->name), sbuf_cstr(first_a->value));
                }
                if (txt != NULL) {
                    char tprev[48];
                    copy_trunc(tprev, sizeof(tprev), txt, strlen(txt));
                    printf(" -> \"%s\"%s", tprev, (strlen(txt) >= sizeof(tprev)) ? "..." : "");
                }
                printf("\n");
                shown++;
            }

            /* Live DOM attribute mutation & lookup test */
            (void)xml_set_attr(doc, root, "_dg_verified", "yes");
            printf("DOM mutation test   : xml_get_attr_cstr(\"_dg_verified\") = \"%s\"",
                   xml_get_attr_cstr(root, "_dg_verified", "missing"));
            (void)xml_remove_attr(doc, root, "_dg_verified");
            printf(" -> after remove: \"%s\"\n",
                   xml_get_attr_cstr(root, "_dg_verified", "missing"));
        }

        /* Show ASCII DOM hierarchy diagram for compact documents */
        if (dom_size(doc) <= 50) {
            printf("\nDOM tree diagram (xml_dump_tree):\n");
            xml_dump_tree(doc, stdout);
        }

        /* Round-trip compact vs pretty serialization via xml_to_sbuf() */
        compact_out = sbuf_init(256);
        pretty_out  = sbuf_init(256);
        if (compact_out != NULL && pretty_out != NULL) {
            if (xml_to_sbuf(doc, compact_out, 0) == XML_OK &&
                xml_to_sbuf(doc, pretty_out, 1) == XML_OK) {
                printf("\nSerialization via xml_to_sbuf(): compact=%lu bytes, pretty=%lu bytes\n",
                       (unsigned long)sbuf_len(compact_out),
                       (unsigned long)sbuf_len(pretty_out));
            }
        }
        sbuf_kill(compact_out);
        sbuf_kill(pretty_out);

        /* Synthetic malformed XML diagnostic test */
        {
            const char *bad_dom = "<doc><unclosed></doc>";
            dom_tree *fail_doc;
            memset(&xerr, 0, sizeof(xerr));
            fail_doc = xml_parse_str(bad_dom, strlen(bad_dom),
                                     XML_ENC_UTF8, XML_OPT_DEFAULT, &xerr);
            printf("[Synthetic test] DOM bad XML     : doc=%s, code=%d at line %lu, col %lu -> \"%s\"\n\n",
                   fail_doc == NULL ? "NULL" : "NON-NULL",
                   xerr.code, (unsigned long)xerr.line,
                   (unsigned long)xerr.col, xerr.msg);
            if (fail_doc != NULL) {
                xml_kill(fail_doc);
            }
        }

        xml_kill(doc);
        doc = NULL;
    }

    /* ======================================================================
     * PART 3: SAX VS DOM IN-MEMORY THROUGHPUT BENCHMARK
     * ====================================================================== */
    if (rc == 0 && xml_len > 0) {
        size_t iters;
        size_t k;
        size_t sax_sink = 0;
        size_t dom_sink = 0;
        xml_sax_callbacks bench_cb;
        dg_dt_u64 sax_t0_ms, sax_t0_us, sax_dt_ms, sax_dt_us;
        dg_dt_u64 dom_t0_ms, dom_t0_us, dom_dt_ms, dom_dt_us;
        double sax_ms, dom_ms;
        double total_mb;

        iters = (size_t)(4194304UL / (unsigned long)(xml_len > 0 ? xml_len : 1));
        if (iters < 3) {
            iters = 3;
        } else if (iters > 500) {
            iters = 500;
        }
        total_mb = ((double)xml_len * (double)iters) / (1024.0 * 1024.0);

        printf("=== Part 3: SAX vs DOM Benchmark (%lu iterations x %lu bytes = %.2f MB) ===\n",
               (unsigned long)iters, (unsigned long)xml_len, total_mb);

        memset(&bench_cb, 0, sizeof(bench_cb));
        bench_cb.on_elem_start = bench_on_elem;
        bench_cb.on_attr       = bench_on_attr;
        bench_cb.on_text       = bench_on_text;

        /* Benchmark 1: Streaming SAX */
        sax_t0_ms = dg_dt_tick_count64();
        sax_t0_us = dg_dt_tick_us64();
        for (k = 0; k < iters; k++) {
            if (xml_sax_parse_str(xml_buf, xml_len, &bench_cb, &sax_sink,
                                  XML_ENC_AUTO, XML_OPT_DEFAULT) != XML_OK) {
                rc = -1;
                break;
            }
        }
        sax_dt_ms = dg_dt_tick_count64() - sax_t0_ms;
        sax_dt_us = dg_dt_tick_us64() - sax_t0_us;
        sax_ms = (double)sax_dt_us / 1000.0;

        /* Benchmark 2: DOM build + destroy */
        dom_t0_ms = dg_dt_tick_count64();
        dom_t0_us = dg_dt_tick_us64();
        for (k = 0; rc == 0 && k < iters; k++) {
            dom_tree *t = xml_parse_str(xml_buf, xml_len,
                                        XML_ENC_AUTO, XML_OPT_DEFAULT, NULL);
            if (t == NULL) {
                rc = -1;
                break;
            }
            dom_sink += dom_size(t);
            xml_kill(t);
        }
        dom_dt_ms = dg_dt_tick_count64() - dom_t0_ms;
        dom_dt_us = dg_dt_tick_us64() - dom_t0_us;
        dom_ms = (double)dom_dt_us / 1000.0;

        if (rc == 0) {
            printf("  SAX (zero-DOM stream) : %8.3f ms (%lu ms tick) | %7.2f MB/s (events=%lu)\n",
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

    free(xml_buf);

    /* Release internal dom & sbuf slab pools cleanly (0 Valgrind leaks) */
    dom_pool_shutdown();
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] xml_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return xml_test(argc, argv);
}
#endif
