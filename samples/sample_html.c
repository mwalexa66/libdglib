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
 * @file sample_html.c
 * @brief Beginner tutorial & benchmark for the libdglib SAX/DOM HTML parser
 *        and RFC 3986 URI / crawler toolkit.
 *
 * Demonstrates:
 *  - Part 1: Streaming HTML SAX parsing -- maintaining an explicit tag-path
 *            stack inside @c user_ctx across start/attr/text/comment/script/
 *            style/link/image/stylesheet callbacks, one-shot SAX extractors
 *            (@c html_sax_extract_links / @c images / @c stylesheets), and
 *            early abort (@c HTML_ERR_ABORTED).
 *  - Part 2: Hierarchical HTML DOM parsing -- building @c html_doc with
 *            automatic URL resolution, @c dom_traverse() stats, O(1)
 *            @c html_get_element_by_id(), indexed resource lists
 *            (links/images/CSS/JS), inline JS/CSS inspection, compact vs
 *            pretty serialization via @c html_to_sbuf(), plus RFC 3986 URI
 *            normalization and @c html_crawl_set deduplication.
 *  - Part 3: Head-to-head SAX vs DOM throughput benchmark (ms & MB/s).
 *
 * Usage:
 *   sample_html [path/to/page.html]
 *   (Uses a built-in HTML5 document when no file path is provided.)
 */

#include "libdglib.h"
#include "html.h"
#include "dom.h"
#include "sbuf.h"
#include "dgdatetime.h"
#include "samples.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define HTML_SAX_MAX_DEPTH  64
#define HTML_SAX_TAG_MAX    48
#define HTML_SAX_PATH_MAX   512
#define HTML_PREVIEW_LIMIT  26
#define HTML_RES_PREVIEW     6

/* Built-in fallback HTML5 page (short C89 literals <= 509 bytes each) */
static const char *g_builtin_html_lines[] = {
    "<!DOCTYPE html>\n",
    "<html lang=\"en\">\n",
    "<head>\n",
    "  <meta charset=\"UTF-8\">\n",
    "  <title>libdglib HTML5 &amp; Crawler Demo</title>\n",
    "  <link rel=\"stylesheet\" href=\"../css/theme.css\" media=\"screen\">\n",
    "  <style>body { font-family: sans-serif; color: #222; }</style>\n",
    "  <script src=\"/assets/app.js\"></script>\n",
    "</head>\n",
    "<body>\n",
    "  <!-- Navigation bar with relative and absolute links -->\n",
    "  <nav id=\"top-nav\">\n",
    "    <a href=\"getting-started.html\">Start</a>\n",
    "    <a href=\"../api/index.html#html\">API Docs</a>\n",
    "    <a href=\"https://example.org/ext\">External</a>\n",
    "  </nav>\n",
    "  <main id=\"content\">\n",
    "    <h1>Fast ANSI C89 HTML Parser</h1>\n",
    "    <p>Parses real-world markup, void tags, and entities cleanly.</p>\n",
    "    <img src=\"img/logo.png\" alt=\"Logo\">\n",
    "  </main>\n",
    "  <script>console.log('libdglib ready');</script>\n",
    "</body>\n",
    "</html>\n",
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

static char *build_fallback_html(size_t *out_len)
{
    sbuf *sb;
    size_t i;
    char *copy;

    *out_len = 0;
    sb = sbuf_init(1024);
    if (sb == NULL) {
        return NULL;
    }
    for (i = 0; g_builtin_html_lines[i] != NULL; i++) {
        if (sbuf_append_cstr(sb, g_builtin_html_lines[i]) != 0) {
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
 * PART 1: STREAMING HTML SAX STATE MACHINE (Beginner Tutorial)
 *
 * HTML SAX mirrors XML SAX, plus specialized fast-path hooks for web assets:
 *   - on_elem_start / on_attr / on_elem_open_end / on_elem_end maintain our
 *     explicit tag-path stack (void tags like <img> / <meta> also fire
 *     on_elem_end automatically so stack depth stays balanced).
 *   - on_script / on_style deliver raw JS/CSS bodies cleanly.
 *   - on_link / on_image / on_stylesheet fire directly on URL attributes!
 * ========================================================================== */

typedef struct html_sax_walker_ctx {
    char stack[HTML_SAX_MAX_DEPTH][HTML_SAX_TAG_MAX];
    size_t depth;
    size_t max_depth;

    size_t doctypes;
    size_t elements;
    size_t void_elems;
    size_t attributes;
    size_t text_nodes;
    size_t comments;
    size_t scripts;
    size_t styles;
    size_t links;
    size_t images;
    size_t stylesheets;
    size_t total_events;

    int print_events;
    size_t preview_limit;
    size_t printed;
} html_sax_walker_ctx;

static void sax_format_path(const html_sax_walker_ctx *c, char *out, size_t out_size)
{
    size_t i;
    size_t stored;

    if (c->depth == 0) {
        copy_trunc(out, out_size, "/", 1);
        return;
    }
    out[0] = '\0';
    stored = (c->depth < HTML_SAX_MAX_DEPTH) ? c->depth : HTML_SAX_MAX_DEPTH;
    for (i = 0; i < stored; i++) {
        append_trunc(out, out_size, "/");
        append_trunc(out, out_size, c->stack[i]);
    }
    if (c->depth > HTML_SAX_MAX_DEPTH) {
        append_trunc(out, out_size, "/...");
    }
}

static int sax_on_doctype(void *user_ctx, const char *doctype, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;
    char preview[44];

    (void)line;
    c->doctypes++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        copy_trunc(preview, sizeof(preview), doctype, doctype != NULL ? strlen(doctype) : 0);
        printf("  [SAX %2lu] %-28s <!DOCTYPE %s>\n",
               (unsigned long)(c->printed + 1), "/", preview);
        c->printed++;
    }
    return 0;
}

static int sax_on_elem_start(void *user_ctx, const char *tag, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;
    char path[HTML_SAX_PATH_MAX];

    (void)line;
    c->elements++;
    c->total_events++;
    if (c->depth < HTML_SAX_MAX_DEPTH) {
        copy_trunc(c->stack[c->depth], HTML_SAX_TAG_MAX, tag, tag != NULL ? strlen(tag) : 0);
    }
    c->depth++;
    if (c->depth > c->max_depth) {
        c->max_depth = c->depth;
    }

    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_path(c, path, sizeof(path));
        printf("  [SAX %2lu] %-28s <elem start>\n",
               (unsigned long)(c->printed + 1), path);
        c->printed++;
    }
    return 0;
}

static int sax_on_attr(void *user_ctx, const char *tag, const char *name,
                       const char *value, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;
    char path[HTML_SAX_PATH_MAX];
    char vprev[44];

    (void)tag;
    (void)line;
    c->attributes++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_path(c, path, sizeof(path));
        append_trunc(path, sizeof(path), "/@");
        append_trunc(path, sizeof(path), name != NULL ? name : "");
        copy_trunc(vprev, sizeof(vprev), value, value != NULL ? strlen(value) : 0);
        printf("  [SAX %2lu] %-28s = \"%s\"%s\n",
               (unsigned long)(c->printed + 1), path, vprev,
               (value != NULL && strlen(value) >= sizeof(vprev)) ? "..." : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_elem_open_end(void *user_ctx, const char *tag,
                                int is_void, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;

    (void)tag;
    (void)line;
    c->total_events++;
    if (is_void) {
        c->void_elems++;
    }
    return 0;
}

static int sax_on_elem_end(void *user_ctx, const char *tag, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;

    (void)tag;
    (void)line;
    c->total_events++;
    if (c->depth > 0) {
        c->depth--;
    }
    return 0;
}

static int sax_on_text(void *user_ctx, const char *text, size_t len, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;
    char path[HTML_SAX_PATH_MAX];
    char preview[44];

    (void)line;
    c->total_events++;
    if (is_all_ws(text, len)) {
        return 0;
    }
    c->text_nodes++;
    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_path(c, path, sizeof(path));
        copy_trunc(preview, sizeof(preview), text, len);
        printf("  [SAX %2lu] %-28s text() = \"%s\"%s\n",
               (unsigned long)(c->printed + 1), path, preview,
               (len >= sizeof(preview)) ? "..." : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_comment(void *user_ctx, const char *comment, size_t len, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;
    char path[HTML_SAX_PATH_MAX];
    char preview[40];

    (void)line;
    c->comments++;
    c->total_events++;
    if (c->print_events && c->printed < c->preview_limit) {
        sax_format_path(c, path, sizeof(path));
        copy_trunc(preview, sizeof(preview), comment, len);
        printf("  [SAX %2lu] %-28s <!--%s%s-->\n",
               (unsigned long)(c->printed + 1), path, preview,
               (len >= sizeof(preview)) ? "..." : "");
        c->printed++;
    }
    return 0;
}

static int sax_on_script(void *user_ctx, const char *src, const char *type,
                         const char *code, size_t code_len, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;

    (void)src;
    (void)type;
    (void)code;
    (void)code_len;
    (void)line;
    c->scripts++;
    c->total_events++;
    return 0;
}

static int sax_on_style(void *user_ctx, const char *code, size_t code_len, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;

    (void)code;
    (void)code_len;
    (void)line;
    c->styles++;
    c->total_events++;
    return 0;
}

static int sax_on_link(void *user_ctx, const char *tag, const char *attr,
                       const char *url, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;

    (void)tag;
    (void)attr;
    (void)url;
    (void)line;
    c->links++;
    return 0;
}

static int sax_on_image(void *user_ctx, const char *tag, const char *attr,
                        const char *url, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;

    (void)tag;
    (void)attr;
    (void)url;
    (void)line;
    c->images++;
    return 0;
}

static int sax_on_stylesheet(void *user_ctx, const char *href,
                             const char *media, size_t line)
{
    html_sax_walker_ctx *c = (html_sax_walker_ctx *)user_ctx;

    (void)href;
    (void)media;
    (void)line;
    c->stylesheets++;
    return 0;
}

/* One-shot SAX resource extractor counter callback */
static int count_extracted_res(void *user_ctx, html_res_type type,
                               const char *tag, const char *attr,
                               const char *url, size_t line)
{
    (void)type;
    (void)tag;
    (void)attr;
    (void)url;
    (void)line;
    (*(size_t *)user_ctx)++;
    return 0;
}

/* Early-abort SAX callback stopping on the first hyperlink */
typedef struct html_abort_ctx {
    char first_url[64];
    int found;
} html_abort_ctx;

static int abort_on_first_link(void *user_ctx, html_res_type type,
                               const char *tag, const char *attr,
                               const char *url, size_t line)
{
    html_abort_ctx *a = (html_abort_ctx *)user_ctx;

    (void)type;
    (void)tag;
    (void)attr;
    (void)line;
    copy_trunc(a->first_url, sizeof(a->first_url), url, url != NULL ? strlen(url) : 0);
    a->found = 1;
    return 1; /* Non-zero aborts immediately with HTML_ERR_ABORTED */
}

/* ==========================================================================
 * PART 2: DOM TRAVERSAL & RESOURCE LIST INSPECTION
 * ========================================================================== */

typedef struct html_dom_stats {
    size_t total_nodes;
    size_t elements;
    size_t attributes;
    size_t text_nodes;
    size_t comments;
    size_t doctypes;
} html_dom_stats;

static int html_dom_count_visitor(void *node_ptr, void *user_ctx)
{
    const html_node *n = (const html_node *)node_ptr;
    html_dom_stats *st = (html_dom_stats *)user_ctx;

    st->total_nodes++;
    switch (n->type) {
        case HTML_ELEMENT:   st->elements++;   break;
        case HTML_ATTRIBUTE: st->attributes++; break;
        case HTML_TEXT:      st->text_nodes++; break;
        case HTML_COMMENT:   st->comments++;   break;
        case HTML_DOCTYPE:   st->doctypes++;   break;
        case HTML_DOCUMENT:
        case HTML_CDATA:
            break;
    }
    return 0;
}

static void print_res_list(const char *label, const html_resource *head, size_t count)
{
    const html_resource *r;
    size_t shown = 0;

    printf("  %-11s (%lu):", label, (unsigned long)count);
    if (count == 0) {
        printf(" (none)\n");
        return;
    }
    printf("\n");
    for (r = head; r != NULL && shown < HTML_RES_PREVIEW; r = r->next_type) {
        printf("    <%s %s=\"%s\">",
               r->tag != NULL ? sbuf_cstr(r->tag) : "",
               r->attr != NULL ? sbuf_cstr(r->attr) : "",
               r->url != NULL ? sbuf_cstr(r->url) : "");
        if (r->resolved_url != NULL && sbuf_len(r->resolved_url) > 0) {
            printf("  ->  %s", sbuf_cstr(r->resolved_url));
        }
        printf("\n");
        shown++;
    }
    if (count > HTML_RES_PREVIEW) {
        printf("    ... (%lu more omitted)\n", (unsigned long)(count - HTML_RES_PREVIEW));
    }
}

/* Minimal zero-overhead SAX callbacks for pure throughput benchmarking */
static int bench_on_elem(void *ctx, const char *tag, size_t line)
{
    (void)tag;
    (void)line;
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_attr(void *ctx, const char *tag, const char *n,
                         const char *v, size_t line)
{
    (void)tag;
    (void)n;
    (void)v;
    (void)line;
    (*(size_t *)ctx)++;
    return 0;
}

static int bench_on_text(void *ctx, const char *t, size_t l, size_t line)
{
    (void)t;
    (void)l;
    (void)line;
    (*(size_t *)ctx)++;
    return 0;
}

/* --------------------------------------------------------------------------
 * Public modular entry point
 * -------------------------------------------------------------------------- */

int html_test(int argc, char *argv[])
{
    const char *input_file = (argc >= 2) ? argv[1] : NULL;
    const char *base_url = "https://docs.example.com/guide/index.html";
    const int dom_opts = HTML_OPT_STRIP_WHITESPACE | HTML_OPT_RESOLVE_URLS;
    char *html_buf = NULL;
    size_t html_len = 0;

    html_sax_callbacks sax_cb;
    html_sax_walker_ctx sax_ctx;
    int sax_rc;
    html_doc *doc = NULL;
    html_error herr;
    html_dom_stats dom_st;

    dg_dt_u64 t0_ms;
    dg_dt_u64 t0_us;
    dg_dt_u64 stage_us;
    dg_dt_u64 dt_ms;
    dg_dt_u64 dt_us;
    int rc = 0;

    t0_ms = dg_dt_tick_count64();
    t0_us = dg_dt_tick_us64();

    if (input_file != NULL) {
        html_buf = slurp_file(input_file, &html_len);
        if (html_buf == NULL) {
            fprintf(stderr, "Error: cannot read HTML file \"%s\".\n", input_file);
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: file \"%s\" (%lu bytes)\n\n",
               input_file, (unsigned long)html_len);
    } else {
        html_buf = build_fallback_html(&html_len);
        if (html_buf == NULL) {
            fprintf(stderr, "Error: out of memory building fallback HTML.\n");
            dom_pool_shutdown();
            sbuf_pool_shutdown();
            return -1;
        }
        printf("Input source: built-in sample HTML5 (%lu bytes; pass an .html file as argv[1] to parse yours)\n\n",
               (unsigned long)html_len);
    }

    /* ======================================================================
     * PART 1: STREAMING HTML SAX PARSER & ONE-SHOT RESOURCE EXTRACTORS
     * ====================================================================== */
    printf("=== Part 1: Streaming HTML SAX Parser (Zero-DOM Tag Stack) ===\n");
    memset(&sax_cb, 0, sizeof(sax_cb));
    sax_cb.on_doctype       = sax_on_doctype;
    sax_cb.on_elem_start    = sax_on_elem_start;
    sax_cb.on_attr          = sax_on_attr;
    sax_cb.on_elem_open_end = sax_on_elem_open_end;
    sax_cb.on_elem_end      = sax_on_elem_end;
    sax_cb.on_text          = sax_on_text;
    sax_cb.on_comment       = sax_on_comment;
    sax_cb.on_script        = sax_on_script;
    sax_cb.on_style         = sax_on_style;
    sax_cb.on_link          = sax_on_link;
    sax_cb.on_image         = sax_on_image;
    sax_cb.on_stylesheet    = sax_on_stylesheet;

    memset(&sax_ctx, 0, sizeof(sax_ctx));
    sax_ctx.print_events  = 1;
    sax_ctx.preview_limit = HTML_PREVIEW_LIMIT;

    stage_us = dg_dt_tick_us64();
    if (input_file != NULL) {
        sax_rc = html_sax_parse_file(input_file, &sax_cb, &sax_ctx, HTML_OPT_DEFAULT);
    } else {
        sax_rc = html_sax_parse_str(html_buf, html_len, &sax_cb, &sax_ctx, HTML_OPT_DEFAULT);
    }
    stage_us = dg_dt_tick_us64() - stage_us;

    if (sax_rc != HTML_OK) {
        fprintf(stderr, "HTML SAX parse failed (code=%d).\n", sax_rc);
        rc = -1;
    } else {
        size_t sax_links = 0, sax_imgs = 0, sax_css = 0;
        html_abort_ctx ab;
        int abort_rc;

        printf("SAX summary (%.3f ms): events=%lu, max_depth=%lu\n",
               (double)stage_us / 1000.0,
               (unsigned long)sax_ctx.total_events,
               (unsigned long)sax_ctx.max_depth);
        printf("  elements=%lu (void=%lu), attrs=%lu, text=%lu, comments=%lu, scripts=%lu, styles=%lu\n",
               (unsigned long)sax_ctx.elements,
               (unsigned long)sax_ctx.void_elems,
               (unsigned long)sax_ctx.attributes,
               (unsigned long)sax_ctx.text_nodes,
               (unsigned long)sax_ctx.comments,
               (unsigned long)sax_ctx.scripts,
               (unsigned long)sax_ctx.styles);

        /* One-shot SAX resource extractors */
        (void)html_sax_extract_links(html_buf, html_len, count_extracted_res, &sax_links);
        (void)html_sax_extract_images(html_buf, html_len, count_extracted_res, &sax_imgs);
        (void)html_sax_extract_stylesheets(html_buf, html_len, count_extracted_res, &sax_css);
        printf("One-shot SAX extractors: links=%lu, images=%lu, stylesheets=%lu\n",
               (unsigned long)sax_links, (unsigned long)sax_imgs, (unsigned long)sax_css);

        /* Early-abort demo on first hyperlink */
        {
            const char *probe_html = "<a href=\"/first\">1</a><a href=\"/second\">2</a>";
            memset(&ab, 0, sizeof(ab));
            abort_rc = html_sax_extract_links(probe_html, strlen(probe_html),
                                              abort_on_first_link, &ab);
            printf("[Synthetic test] SAX early-abort: rc=%d (HTML_ERR_ABORTED=%d), first_url=\"%s\"\n\n",
                   abort_rc, HTML_ERR_ABORTED, ab.first_url);
        }
    }

    /* ======================================================================
     * PART 2: HIERARCHICAL HTML DOM, RESOURCES, JS/CSS & URI/CRAWLER TOOLKIT
     * ====================================================================== */
    if (rc == 0) {
        printf("=== Part 2: Hierarchical HTML DOM, Resources & URI Toolkit ===\n");
        memset(&herr, 0, sizeof(herr));
        stage_us = dg_dt_tick_us64();
        if (input_file != NULL) {
            doc = html_parse_file(input_file, base_url, dom_opts, &herr);
        } else {
            doc = html_parse_str(html_buf, html_len, base_url, dom_opts, &herr);
        }
        stage_us = dg_dt_tick_us64() - stage_us;

        if (doc == NULL) {
            fprintf(stderr, "HTML DOM parse failed (code=%d): %s\n", herr.code, herr.msg);
            rc = -1;
        }
    }

    if (rc == 0 && doc != NULL) {
        html_node *root = html_root(doc);
        html_node *title_el;
        html_node *body_el;
        html_node *style_el;
        sbuf *txt_sb;
        sbuf *js_sb;
        sbuf *compact_out;
        sbuf *pretty_out;
        int js_blocks;

        memset(&dom_st, 0, sizeof(dom_st));
        if (root != NULL) {
            (void)dom_traverse(root, DOM_TRAVERSE_PRE, html_dom_count_visitor, &dom_st);
        }

        printf("DOM built in %.3f ms: dom_size=%lu (base=%s)\n",
               (double)stage_us / 1000.0,
               (unsigned long)dom_size(doc->tree),
               base_url);
        printf("DOM traverse tally : elements=%lu, attrs=%lu, text=%lu, comments=%lu, doctypes=%lu\n",
               (unsigned long)dom_st.elements,
               (unsigned long)dom_st.attributes,
               (unsigned long)dom_st.text_nodes,
               (unsigned long)dom_st.comments,
               (unsigned long)dom_st.doctypes);
        printf("SAX vs DOM elements: %s (SAX=%lu, DOM=%lu)\n",
               (sax_ctx.elements == dom_st.elements) ? "MATCH" : "DIFF",
               (unsigned long)sax_ctx.elements, (unsigned long)dom_st.elements);

        /* Title & inner text extraction */
        title_el = html_find_elem(root, "title");
        if (title_el != NULL) {
            txt_sb = sbuf_init(64);
            if (txt_sb != NULL && html_inner_text(title_el, txt_sb) == HTML_OK) {
                printf("Page <title>       : \"%s\"\n", sbuf_cstr(txt_sb));
            }
            sbuf_kill(txt_sb);
        }

        /* O(1) ID index test (live attribute update keeps id_index synced) */
        body_el = html_find_elem(root, "body");
        if (body_el != NULL) {
            const char *existing_id = html_get_attr_cstr(body_el, "id", NULL);
            if (existing_id != NULL) {
                printf("O(1) getElementById(\"%s\") -> %s\n",
                       existing_id,
                       (html_get_element_by_id(doc, existing_id) == body_el) ? "FOUND" : "MISS");
            } else {
                (void)html_set_attr(doc, body_el, "id", "_dg_body_probe");
                printf("O(1) getElementById(\"_dg_body_probe\") -> %s",
                       (html_get_element_by_id(doc, "_dg_body_probe") == body_el) ? "FOUND" : "MISS");
                (void)html_remove_attr(doc, body_el, "id");
                printf(" -> after remove: %s\n",
                       (html_get_element_by_id(doc, "_dg_body_probe") == NULL) ? "NULL" : "STILL PRESENT");
            }
        }

        /* Indexed resource lists with RFC 3986 resolved absolute URLs */
        printf("\nIndexed DOM resource lists:\n");
        print_res_list("Links", html_doc_links(doc), doc->link_count);
        print_res_list("Images", html_doc_images(doc), doc->image_count);
        print_res_list("Stylesheets", html_doc_stylesheets(doc), doc->style_count);
        print_res_list("Scripts", html_doc_scripts(doc), doc->script_count);

        /* Inline CSS & JS inspection */
        style_el = html_find_elem(root, "style");
        if (style_el != NULL) {
            char cprev[48];
            const char *css = html_style_get_code(style_el);
            copy_trunc(cprev, sizeof(cprev), css, strlen(css));
            printf("Inline <style>     : \"%s\"%s\n",
                   cprev, (strlen(css) >= sizeof(cprev)) ? "..." : "");
        }
        js_sb = sbuf_init(128);
        if (js_sb != NULL) {
            js_blocks = html_doc_get_all_js(doc, js_sb, "\n");
            printf("Inline <script>    : %d block(s), %lu total bytes\n",
                   js_blocks, (unsigned long)sbuf_len(js_sb));
            sbuf_kill(js_sb);
        }

        /* Compact vs pretty serialization */
        compact_out = sbuf_init(256);
        pretty_out  = sbuf_init(256);
        if (compact_out != NULL && pretty_out != NULL) {
            if (html_to_sbuf(doc, compact_out, 0) == HTML_OK &&
                html_to_sbuf(doc, pretty_out, 1) == HTML_OK) {
                printf("Serialization      : compact=%lu bytes, pretty=%lu bytes\n",
                       (unsigned long)sbuf_len(compact_out),
                       (unsigned long)sbuf_len(pretty_out));
            }
        }
        sbuf_kill(compact_out);
        sbuf_kill(pretty_out);

        /* RFC 3986 URI resolver + wget-style crawler deduplication demo */
        {
            sbuf *resolved = sbuf_init(128);
            sbuf *local_p  = sbuf_init(128);
            sbuf *rel_p    = sbuf_init(128);
            html_uri *u    = html_uri_init();
            html_crawl_set *cs = html_crawl_set_init();

            if (resolved != NULL && local_p != NULL && rel_p != NULL &&
                u != NULL && cs != NULL) {
                int v1, v2;
                (void)html_uri_resolve_str(base_url, "../api/index.html#html", resolved);
                (void)html_uri_parse(u, sbuf_cstr(resolved));
                (void)html_uri_normalize(u);
                (void)html_uri_to_local_path(u, "./mirror", "index.html", local_p);
                (void)html_uri_make_relative("./mirror/docs.example.com/guide/index.html",
                                             sbuf_cstr(local_p), rel_p);
                v1 = html_crawl_set_mark_visited(cs, sbuf_cstr(resolved));
                v2 = html_crawl_set_mark_visited(cs, sbuf_cstr(resolved));
                printf("\nURI & Crawler toolkit:\n");
                printf("  resolve(\"../api/index.html#html\") -> %s\n", sbuf_cstr(resolved));
                printf("  local mirror path                 -> %s\n", sbuf_cstr(local_p));
                printf("  offline relative rewrite          -> %s\n", sbuf_cstr(rel_p));
                printf("  crawl_set mark_visited()          -> first=%d (new), second=%d (dup)\n",
                       v1, v2);
            }
            html_crawl_set_kill(cs);
            html_uri_kill(u);
            sbuf_kill(rel_p);
            sbuf_kill(local_p);
            sbuf_kill(resolved);
        }

        /* Visual DOM tree dump for compact pages */
        if (dom_size(doc->tree) <= 55) {
            printf("\nDOM tree diagram (html_dump_tree):\n");
            html_dump_tree(doc, stdout);
        }
        printf("\n");

        html_kill(doc);
        doc = NULL;
    }

    /* ======================================================================
     * PART 3: SAX VS DOM IN-MEMORY THROUGHPUT BENCHMARK
     * ====================================================================== */
    if (rc == 0 && html_len > 0) {
        size_t iters;
        size_t k;
        size_t sax_sink = 0;
        size_t dom_sink = 0;
        html_sax_callbacks bench_cb;
        dg_dt_u64 sax_t0_ms, sax_t0_us, sax_dt_ms, sax_dt_us;
        dg_dt_u64 dom_t0_ms, dom_t0_us, dom_dt_ms, dom_dt_us;
        double sax_ms, dom_ms;
        double total_mb;

        iters = (size_t)(4194304UL / (unsigned long)(html_len > 0 ? html_len : 1));
        if (iters < 3) {
            iters = 3;
        } else if (iters > 500) {
            iters = 500;
        }
        total_mb = ((double)html_len * (double)iters) / (1024.0 * 1024.0);

        printf("=== Part 3: SAX vs DOM Benchmark (%lu iterations x %lu bytes = %.2f MB) ===\n",
               (unsigned long)iters, (unsigned long)html_len, total_mb);

        memset(&bench_cb, 0, sizeof(bench_cb));
        bench_cb.on_elem_start = bench_on_elem;
        bench_cb.on_attr       = bench_on_attr;
        bench_cb.on_text       = bench_on_text;

        /* Benchmark 1: Streaming SAX */
        sax_t0_ms = dg_dt_tick_count64();
        sax_t0_us = dg_dt_tick_us64();
        for (k = 0; k < iters; k++) {
            if (html_sax_parse_str(html_buf, html_len, &bench_cb, &sax_sink,
                                   HTML_OPT_DEFAULT) != HTML_OK) {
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
            html_doc *d = html_parse_str(html_buf, html_len, base_url, dom_opts, NULL);
            if (d == NULL) {
                rc = -1;
                break;
            }
            dom_sink += dom_size(d->tree);
            html_kill(d);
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

    free(html_buf);

    /* Release internal dom & sbuf slab pools cleanly (0 Valgrind leaks) */
    dom_pool_shutdown();
    sbuf_pool_shutdown();

    dt_ms = dg_dt_tick_count64() - t0_ms;
    dt_us = dg_dt_tick_us64() - t0_us;
    printf("\n[Benchmark] html_test elapsed: %.3f ms (%lu ms tick)\n",
           (double)dt_us / 1000.0, (unsigned long)dt_ms);
    return rc;
}

#ifndef MODULE
int main(int argc, char *argv[])
{
    dg_alloc_init();
    return html_test(argc, argv);
}
#endif
