/* stress_css.c
 * gcc -std=c89 -Wall -O0 -g -I ../src ../src/stress_css.c ../src/sbuf.c ../src/dom.c ../src/css.c -o stress_css
 * valgrind --leak-check=full --show-leak-kinds=all ./stress_css
 */
#include "libdglib.h"
#include "css.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { fprintf(stderr, "FAIL: %s\n", m); fails++; } } while (0)

int main(void)
{
    css_error err;
    dom_tree *doc;
    css_node *root;
    css_node *rule;
    sbuf *out;
    const char *css =
        "/* head */\n"
        "body { color: red; margin: 0 !important; }\n"
        "@media screen { div { font-size: 12px; } }\n"
        "h1, h2 { font-weight: bold; }\n";

    memset(&err, 0, sizeof(err));
    doc = css_parse_str(css, strlen(css), CSS_OPT_DEFAULT, &err);
    CHECK(doc != NULL, "parse");
    if (doc == NULL) {
        printf("CSS stress done. Failures: %d\n", fails);
        return 1;
    }

    root = css_root(doc);
    CHECK(root != NULL && root->type == CSS_STYLESHEET, "root");

    rule = css_find_rule(root, "body");
    CHECK(rule != NULL, "find body");
    if (rule) {
        CHECK(strcmp(css_get_prop(rule, "color", ""), "red") == 0, "get color");
        CHECK(css_set_prop(doc, rule, "background", "white", 0) != NULL, "set bg");
        CHECK(css_remove_prop(doc, rule, "margin") == 0, "rm margin");
    }

    CHECK(css_find_at_rule(root, "media", "screen") != NULL, "find media");
    CHECK(css_selector_list_match("h1, h2", "h2") == 1, "sel match");

    out = sbuf_init(0);
    CHECK(css_to_sbuf(doc, out, 1) == CSS_OK, "serialize");
    sbuf_kill(out);

    css_kill(doc);

    /* error path */
    doc = css_parse_str("body { color: red", 16, CSS_OPT_DEFAULT, &err);
    CHECK(doc == NULL && err.code == CSS_ERR_UNCLOSED, "unclosed");
	sbuf_pool_shutdown();
	dom_pool_shutdown();
    printf("CSS stress done. Failures: %d\n", fails);
    return fails ? 1 : 0;
}