#include "config.h"

static int on_sax_link(void *ctx, html_res_type type,
                       const char *tag, const char *attr,
                       const char *url, size_t line)
{
    (void)ctx;
    (void)type;
    printf("[SAX LINK] line %lu: <%s %s=\"%s\">\n",
           (unsigned long)line, tag, attr, url);
    return 0;
}
int html_test(void)
{
    const char sample_html[] =
        "<!DOCTYPE html>\n"
        "<html>\n"
        "<head>\n"
        "  <meta charset=\"utf-8\">\n"
        "  <base href=\"https://example.com/docs/guide/\">\n"
        "  <link rel=\"stylesheet\" href=\"/assets/css/theme.css\">\n"
        "  <script id=\"boot-js\">if (a < b && c > d) { initApp('v1'); }</script>\n"
        "</head>\n"
        "<body>\n"
        "  <!-- Navigation bar -->\n"
        "  <p>Welcome to <a href=\"../tutorial/intro.html?ref=nav#top\">Intro</a></p>\n"
        "  <img src=\"images/logo.png\" srcset=\"images/logo@2x.png 2x, https://cdn.example.com/hero.webp 4x\">\n"
        "</body>\n"
        "</html>\n";

    html_doc *doc;
    html_error err;
    html_crawl_set *crawler;
    html_uri *scope_uri;
    html_uri *cand_uri;
    const html_resource *res;
    html_node *script_node;
    sbuf *local_path;
    sbuf *rel_link;
    sbuf *rendered;

    /* 1. Fast zero-DOM SAX link extraction */
    html_sax_extract_links(sample_html, sizeof(sample_html) - 1, on_sax_link, NULL);

    /* 2. Parse into pool-backed DOM with base URL resolution */
    doc = html_parse_str(sample_html, sizeof(sample_html) - 1,
                         "https://example.com/", HTML_OPT_DEFAULT, &err);
    if (doc == NULL) {
        printf("Parse failed: %s\n", err.msg);
        return 1;
    }

    printf("\n--- DOM Hierarchy ---\n");
    html_dump_tree(doc, stdout);

    /* 3. Inspect extracted links, images, and stylesheets + wget mirror paths */
    crawler = html_crawl_set_init();
    scope_uri = html_uri_init();
    cand_uri = html_uri_init();
    local_path = sbuf_init(128);
    rel_link = sbuf_init(128);

    html_uri_parse(scope_uri, "https://example.com/docs/");

    printf("\n--- Stylesheets (%lu) ---\n", (unsigned long)doc->style_count);
    for (res = html_doc_stylesheets(doc); res != NULL; res = res->next_type) {
        printf("  CSS: %s -> %s\n", sbuf_cstr(res->url), sbuf_cstr(res->resolved_url));
    }

    printf("\n--- Images (%lu) ---\n", (unsigned long)doc->image_count);
    for (res = html_doc_images(doc); res != NULL; res = res->next_type) {
        printf("  IMG (%s): %s -> %s\n",
               sbuf_cstr(res->attr), sbuf_cstr(res->url), sbuf_cstr(res->resolved_url));
    }

    printf("\n--- Hyperlinks (%lu) & wget Mirror Paths ---\n",
           (unsigned long)doc->link_count);
    for (res = html_doc_links(doc); res != NULL; res = res->next_type) {
        const char *resolved = sbuf_cstr(res->resolved_url);

        html_uri_parse(cand_uri, resolved);
        html_uri_normalize(cand_uri);

        if (html_uri_is_fetchable(cand_uri) &&
            html_crawl_set_mark_visited(crawler, resolved) == 1) {
            html_uri_to_local_path(cand_uri, "./mirror", "index.html", local_path);
            html_uri_make_relative("mirror/example.com/docs/guide/index.html",
                                   sbuf_cstr(local_path), rel_link);
            printf("  LINK: %s\n    in_scope=%d | local=%s | rel_rewrite=%s\n",
                   resolved,
                   html_uri_is_in_scope(scope_uri, cand_uri),
                   sbuf_cstr(local_path),
                   sbuf_cstr(rel_link));
        }
    }

    /* 4. Extract, edit, and round-trip reparse inline JavaScript */
    script_node = html_get_element_by_id(doc, "boot-js");
    if (script_node != NULL) {
        printf("\nOriginal JS: %s\n", html_script_get_code(script_node));
        html_script_set_code(doc, script_node, "initApp('v2-patched');");
    }

    rendered = sbuf_init(512);
    html_to_sbuf(doc, rendered, 1);
    printf("\n--- Round-Tripped Modified HTML ---\n%s", sbuf_cstr(rendered));

    sbuf_kill(rendered);
    sbuf_kill(rel_link);
    sbuf_kill(local_path);
    html_uri_kill(cand_uri);
    html_uri_kill(scope_uri);
    html_crawl_set_kill(crawler);
    html_kill(doc);
    dom_pool_shutdown();
    sbuf_pool_shutdown();
    return 0;
}