#include "config.h"
typedef struct xml_sax_stats {
    size_t elements;
    size_t attributes;
    size_t text_nodes;
} xml_sax_stats;

static int sax_on_elem_start(void *ctx, const char *name, size_t len)
{
    (void)name;
    (void)len;
    ((xml_sax_stats *)ctx)->elements++;
    return 0;
}

static int sax_on_attr(void *ctx, const char *name, size_t nlen,
                       const char *val, size_t vlen)
{
    (void)name;
    (void)nlen;
    (void)val;
    (void)vlen;
    ((xml_sax_stats *)ctx)->attributes++;
    return 0;
}

static int sax_on_text(void *ctx, const char *text, size_t len)
{
    (void)text;
    (void)len;
    ((xml_sax_stats *)ctx)->text_nodes++;
    return 0;
}
void xml_test(void)
{
const char sample_xml[] =
        "\xEF\xBB\xBF"
        "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
        "<catalog name=\"C89 Libs &amp; Tools\">\n"
        "  <!-- Core containers -->\n"
        "  <module id=\"m1\" lang=\"ANSI C\">\n"
        "    <title>Red-Black Tree</title>\n"
        "    <notes><![CDATA[Height <= 2 * log2(n + 1)]]></notes>\n"
        "  </module>\n"
        "  <module id=\"m2\" lang=\"ANSI C\">\n"
        "    <title>DOM &amp; XML &#x2713;</title>\n"
        "  </module>\n"
        "</catalog>";

    dom_tree *doc;
    xml_node *root;
    xml_node *mod;
    xml_node *attr;
    xml_error err;
    xml_sax_callbacks sax_cb;
    xml_sax_stats stats;
    int rc;

    /* 1. DOM parsing (retaining comments inside root) */
    doc = xml_parse_str(sample_xml, sizeof(sample_xml) - 1,
                        XML_ENC_AUTO, XML_OPT_KEEP_COMMENTS, &err);
    if (doc == NULL) {
        printf("XML parse error at %lu:%lu -> %s\n",
               (unsigned long)err.line, (unsigned long)err.col, err.msg);
        return;
    }

    printf("DOM hierarchy (attributes as child nodes):\n");
    xml_dump_tree(doc, stdout);

    root = xml_root(doc);
    printf("\nCatalog name: %s\n", xml_get_attr_cstr(root, "name", ""));

    /* Walk <module> elements and their XML_ATTRIBUTE child nodes */
    for (mod = xml_first_child_elem(root);
         mod != NULL;
         mod = xml_next_sibling_elem(mod)) {
        printf("Element <%s> attrs:", sbuf_cstr(mod->name));
        for (attr = xml_first_attr(mod); attr != NULL; attr = xml_next_attr(attr)) {
            printf(" %s=\"%s\"", sbuf_cstr(attr->name), sbuf_cstr(attr->value));
        }
        printf(" -> title=\"%s\"\n",
               xml_elem_text_cstr(xml_find_elem(mod, "title"), ""));
    }

    /* Mutate attributes in place and re-serialize */
    mod = xml_first_child_elem(root);
    xml_set_attr(doc, mod, "status", "stable");
    xml_remove_attr(doc, mod, "lang");

    printf("\nSerialized XML:\n");
    xml_dump(doc, stdout, 1);

    /* 2. SAX streaming pass */
    memset(&sax_cb, 0, sizeof(sax_cb));
    memset(&stats, 0, sizeof(stats));
    sax_cb.on_elem_start = sax_on_elem_start;
    sax_cb.on_attr       = sax_on_attr;
    sax_cb.on_text       = sax_on_text;

    rc = xml_sax_parse_str(sample_xml, sizeof(sample_xml) - 1,
                           &sax_cb, &stats, XML_ENC_AUTO, XML_OPT_DEFAULT);
    if (rc == XML_OK) {
        printf("\nSAX summary: elements=%lu, attributes=%lu, text_nodes=%lu\n",
               (unsigned long)stats.elements,
               (unsigned long)stats.attributes,
               (unsigned long)stats.text_nodes);
    }

    xml_kill(doc);
    dom_pool_shutdown();
    sbuf_pool_shutdown();
}