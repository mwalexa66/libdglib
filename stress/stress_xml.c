/* stress_xml.c
 * gcc -std=c89 -Wall -O0 -g -I ../src stress_xml.c ../src/sbuf.c ../src/dom.c ../src/xml.c -o stress_xml
 * valgrind --leak-check=full --show-leak-kinds=all ./stress_xml
 */
#include "libdglib.h"
#include "xml.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { fprintf(stderr, "FAIL: %s\n", m); fails++; } } while (0)

static int on_any(void *ctx) { (void)ctx; return 0; }
static int on_name(void *ctx, const char *n, size_t l) { (void)ctx; (void)n; (void)l; return 0; }
static int on_attr(void *ctx, const char *n, size_t nl, const char *v, size_t vl)
{ (void)ctx; (void)n; (void)nl; (void)v; (void)vl; return 0; }
static int on_text(void *ctx, const char *t, size_t l) { (void)ctx; (void)t; (void)l; return 0; }

static void test_sax(const char *xml, int enc, int expect_ok)
{
    xml_sax_callbacks cb;
    int rc;
    memset(&cb, 0, sizeof(cb));
    cb.on_elem_start = on_name;
    cb.on_attr = on_attr;
    cb.on_elem_end = on_name;
    cb.on_text = on_text;
    cb.on_comment = on_text;
    cb.on_cdata = on_text;
    cb.on_pi = (int (*)(void *, const char *, size_t, const char *, size_t))on_any;

    rc = xml_sax_parse_str(xml, strlen(xml), &cb, NULL, enc, XML_OPT_DEFAULT);
    if (expect_ok) CHECK(rc == XML_OK, xml);
    else CHECK(rc < 0, xml);
}

static void test_dom(const char *xml, int enc, int expect_ok)
{
    xml_error err;
    dom_tree *doc;
    memset(&err, 0, sizeof(err));
    doc = xml_parse_str(xml, strlen(xml), enc, XML_OPT_KEEP_COMMENTS | XML_OPT_KEEP_PI, &err);
    if (expect_ok) {
        CHECK(doc != NULL, xml);
        if (doc) {
            sbuf *out = sbuf_init(0);
            CHECK(xml_to_sbuf(doc, out, 0) == XML_OK, "to_sbuf");
            sbuf_kill(out);
            xml_kill(doc);
        }
    } else {
        CHECK(doc == NULL, xml);
    }
}

int main(void)
{
    /* happy */
    test_sax("<r/>", XML_ENC_UTF8, 1);
    test_sax("<r></r>", XML_ENC_UTF8, 1);
    test_sax("<r a=\"1\" b='2'/>", XML_ENC_UTF8, 1);
    test_sax("<r>&lt;&amp;&gt;</r>", XML_ENC_UTF8, 1);
    test_sax("<r>&#65;&#x42;</r>", XML_ENC_UTF8, 1);
    test_sax("<r><![CDATA[a<b>&c]]></r>", XML_ENC_UTF8, 1);
    test_sax("<r><!-- c --><?pi data?><c/></r>", XML_ENC_UTF8, 1);
    test_sax("<?xml version=\"1.0\"?><r/>", XML_ENC_UTF8, 1);

    /* UTF-8 / AUTO (the bug) */
    test_sax("<r>\xC3\xA9</r>", XML_ENC_UTF8, 1);          /* é */
    test_sax("<r>\x80</r>", XML_ENC_AUTO, 1);               /* lone high → ANSI */
    test_sax("<r>\xC3\x28</r>", XML_ENC_AUTO, 1);           /* invalid, must not drop */
    test_sax("<r>\xE0\x80\x80</r>", XML_ENC_AUTO, 1);       /* overlong, must not drop */
    test_sax("<r>\xC3</r>", XML_ENC_UTF8, 0);               /* truncated strict */

    /* errors */
    test_sax("", XML_ENC_UTF8, 0);
    test_sax("<r>", XML_ENC_UTF8, 0);
    test_sax("<r></x>", XML_ENC_UTF8, 0);
    test_sax("<r a=1/>", XML_ENC_UTF8, 0);
    test_sax("<r>&foo;</r>", XML_ENC_UTF8, 0);
    test_sax("<r>&#x110000;</r>", XML_ENC_UTF8, 0);
    test_sax("<r><![CDATA[unterminated</r>", XML_ENC_UTF8, 0);

    /* DOM */
    test_dom("<r a=\"v\">text</r>", XML_ENC_UTF8, 1);
    test_dom("<r><!--c--><c/></r>", XML_ENC_UTF8, 1);
    test_dom("<bad", XML_ENC_UTF8, 0);

    /* mutation */
    {
        dom_tree *doc = xml_parse_str("<r/>", 4, XML_ENC_UTF8, 0, NULL);
        xml_node *root;
        CHECK(doc != NULL, "parse empty");
        root = xml_root(doc);
        CHECK(xml_set_attr(doc, root, "a", "1") != NULL, "set_attr");
        CHECK(xml_get_attr(root, "a") != NULL, "get_attr");
        CHECK(xml_remove_attr(doc, root, "a") == 0, "rm_attr");
        xml_kill(doc);
    }

    printf("XML stress done. Failures: %d\n", fails);
    return fails ? 1 : 0;
}