/* stress_html.c
 * gcc -std=c89 -Wall -O0 -g -I../src stress_html.c \
 *     ../src/sbuf.c ../src/dom.c ../src/htab.c ../src/bitset.c \
 *     ../src/mpool.c ../src/html.c -o stress_html
 * valgrind --leak-check=full --show-leak-kinds=all ./stress_html
 */
#include "libdglib.h"
#include "html.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { fprintf(stderr, "FAIL: %s\n", m); fails++; } } while (0)

int main(void)
{
    /* URI */
    {
        html_uri *u = html_uri_init();
        sbuf *out = sbuf_init(0);
        CHECK(u != NULL, "uri init");
        if (u) {
            CHECK(html_uri_parse(u, "https://ex.com/a/b?x=1#f") == HTML_OK, "parse");
            CHECK(html_uri_compose(u, out, 1) == HTML_OK, "compose");
            CHECK(html_uri_normalize(u) == HTML_OK, "normalize");
            html_uri_kill(u);
        }
        sbuf_kill(out);
    }

    /* encode / decode */
    {
        sbuf *e = sbuf_init(0);
        sbuf *d = sbuf_init(0);
        CHECK(html_uri_encode("a b", 3, e, 1) == HTML_OK, "enc");
        CHECK(html_uri_decode(sbuf_cstr(e), sbuf_len(e), d) == HTML_OK, "dec");
        sbuf_kill(e);
        sbuf_kill(d);
    }

    /* query */
    {
        html_uri *u = html_uri_init();
        sbuf *val = sbuf_init(0);
        if (u) {
            html_uri_parse(u, "https://ex.com/?a=1");
            CHECK(html_uri_set_query_param(u, "b", "2") == HTML_OK, "set q");
            CHECK(html_uri_get_query_param(u, "b", val) == 0, "get q");
            CHECK(html_uri_remove_query_param(u, "a") == 0, "rm q");
            html_uri_kill(u);
        }
        sbuf_kill(val);
    }

    /* local path */
    {
        html_uri *u = html_uri_init();
        sbuf *p = sbuf_init(0);
        if (u) {
            html_uri_parse(u, "https://ex.com/dir/");
            CHECK(html_uri_to_local_path(u, "./mirror", "index.html", p) == HTML_OK, "local");
            html_uri_kill(u);
        }
        sbuf_kill(p);
    }

    /* resolve */
    {
        sbuf *out = sbuf_init(0);
        CHECK(html_uri_resolve_str("https://ex.com/a/b", "../c", out) == HTML_OK, "resolve");
        sbuf_kill(out);
    }

    /* crawl set */
    {
        html_crawl_set *cs = html_crawl_set_init();
        CHECK(cs != NULL, "crawl init");
        if (cs) {
            CHECK(html_crawl_set_is_type_allowed(cs, HTML_RES_LINK) == 1, "allows");
            html_crawl_set_allow_type(cs, HTML_RES_IMAGE, 0);
            CHECK(html_crawl_set_is_type_allowed(cs, HTML_RES_IMAGE) == 0, "disallow");
            CHECK(html_crawl_set_mark_visited(cs, "https://ex.com/") == 1, "mark");
            CHECK(html_crawl_set_has_visited(cs, "https://ex.com/") == 1, "visited");
            CHECK(html_crawl_set_mark_visited(cs, "https://ex.com/") == 0, "dup");
            html_crawl_set_kill(cs);
        }
    }
	sbuf_pool_shutdown();
    printf("HTML stress done. Failures: %d\n", fails);
    return fails ? 1 : 0;
}