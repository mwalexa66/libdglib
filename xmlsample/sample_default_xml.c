/******************************************************************************
 * MIT License
 * Copyright (c) 1989-2026 Dogging God in Thailand
 *
 * Sample: Rebuild a complex FSX/BGLComp airport configuration XML (modeled on
 * AF2_VTBS.xml) completely from scratch into a libdglib XML DOM when the file
 * is missing from disk, save it as default.xml preserving the exact XML
 * prolog, comments, tab indentation, and attribute-per-line formatting, and
 * then load it back into a DOM to inspect the configuration.
 *
 * Strictly compliant with ANSI C (C89/C90).
 ******************************************************************************/

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "libdglib.h"
#include "default_xml_data.h"

#define BGL_XML_MAX_PROLOG 16
#define BGL_XML_MAX_DEPTH  32

/*
 * Full XML document container pairing libdglib's dom_tree (rooted at <FSData>)
 * with its prolog xml_node items (XML declaration PI and top-level comments).
 */
typedef struct bgl_xml_doc {
    xml_node *prolog[BGL_XML_MAX_PROLOG];
    size_t    prolog_count;
    dom_tree *tree;
} bgl_xml_doc;

/*
 * Free all prolog xml_node objects and the main dom_tree.
 */
static void bgl_xml_doc_kill(bgl_xml_doc *doc)
{
    size_t i;

    if (doc == NULL) {
        return;
    }
    for (i = 0; i < doc->prolog_count; ++i) {
        if (doc->prolog[i] != NULL) {
            xml_freenode(doc->prolog[i]);
            doc->prolog[i] = NULL;
        }
    }
    doc->prolog_count = 0;
    if (doc->tree != NULL) {
        xml_kill(doc->tree);
        doc->tree = NULL;
    }
}

/*
 * Append a detached prolog xml_node (XML_PI or XML_COMMENT) to doc.
 */
static int bgl_xml_doc_add_prolog(bgl_xml_doc *doc, xml_node *node)
{
    if (doc == NULL || node == NULL) {
        return -1;
    }
    if (doc->prolog_count >= BGL_XML_MAX_PROLOG) {
        xml_freenode(node);
        return -1;
    }
    doc->prolog[doc->prolog_count++] = node;
    return 0;
}

/*
 * Build the complete FSData/Airport XML DOM from scratch using the blueprint
 * tables in default_xml_data.c.
 */
static int build_default_xml_dom(bgl_xml_doc *doc)
{
    xml_node *stack[BGL_XML_MAX_DEPTH];
    size_t i;
    size_t j;

    if (doc == NULL) {
        return -1;
    }

    memset(doc, 0, sizeof(*doc));
    memset(stack, 0, sizeof(stack));

    doc->tree = dom_init();
    if (doc->tree == NULL) {
        return -1;
    }

    for (i = 0; i < g_default_xml_node_count; ++i) {
        const default_xml_node_spec *spec = &g_default_xml_nodes[i];
        xml_node *node = NULL;

        if (spec->kind == DXML_PI) {
            node = xml_new_pi(spec->name, spec->text);
        } else if (spec->kind == DXML_COMMENT) {
            node = xml_new_comment(spec->text);
        } else if (spec->kind == DXML_ELEMENT) {
            node = xml_new_element(spec->name);
        } else {
            bgl_xml_doc_kill(doc);
            return -1;
        }

        if (node == NULL) {
            bgl_xml_doc_kill(doc);
            return -1;
        }

        /* Prolog nodes (depth < 0) precede the document root element. */
        if (spec->depth < 0) {
            if (bgl_xml_doc_add_prolog(doc, node) != 0) {
                bgl_xml_doc_kill(doc);
                return -1;
            }
            continue;
        }

        if (spec->depth >= BGL_XML_MAX_DEPTH) {
            xml_freenode(node);
            bgl_xml_doc_kill(doc);
            return -1;
        }

        if (spec->depth == 0) {
            if (dom_set_root(doc->tree, node) == NULL) {
                xml_freenode(node);
                bgl_xml_doc_kill(doc);
                return -1;
            }
        } else {
            xml_node *parent = stack[spec->depth - 1];
            if (parent == NULL || dom_append_child(doc->tree, parent, node) == NULL) {
                xml_freenode(node);
                bgl_xml_doc_kill(doc);
                return -1;
            }
        }

        if (spec->kind == DXML_ELEMENT) {
            stack[spec->depth] = node;

            /* Attach all attributes in exact declaration order. */
            for (j = 0; j < spec->attr_count; ++j) {
                const default_xml_attr_spec *aspec =
                    &g_default_xml_attrs[spec->first_attr + j];
                if (xml_set_attr(doc->tree, node, aspec->name, aspec->value) == NULL) {
                    bgl_xml_doc_kill(doc);
                    return -1;
                }
            }

            /* Attach optional inline character data child (e.g. <Region>SA</Region>). */
            if (spec->text != NULL) {
                xml_node *tnode = xml_new_text(spec->text);
                if (tnode == NULL || dom_append_child(doc->tree, node, tnode) == NULL) {
                    if (tnode != NULL) {
                        xml_freenode(tnode);
                    }
                    bgl_xml_doc_kill(doc);
                    return -1;
                }
            }
        }
    }

    return 0;
}

/*
 * Append N tab characters to out.
 */
static int append_tabs(sbuf *out, int depth)
{
    int i;

    for (i = 0; i < depth; ++i) {
        if (sbuf_append_char(out, '\t') != 0) {
            return -1;
        }
    }
    return 0;
}

/*
 * Append XML-escaped text or attribute value to out.
 * Matches FSX Planner / AF2_VTBS.xml convention (&, <, >, and " inside attrs).
 */
static int append_escaped(sbuf *out, const char *s, int in_attr)
{
    const char *p;

    if (s == NULL) {
        return 0;
    }

    for (p = s; *p != '\0'; ++p) {
        int rc = 0;
        switch (*p) {
            case '&':
                rc = sbuf_append_cstr(out, "&amp;");
                break;
            case '<':
                rc = sbuf_append_cstr(out, "&lt;");
                break;
            case '>':
                rc = sbuf_append_cstr(out, "&gt;");
                break;
            case '"':
                if (in_attr) {
                    rc = sbuf_append_cstr(out, "&quot;");
                } else {
                    rc = sbuf_append_char(out, '"');
                }
                break;
            default:
                rc = sbuf_append_char(out, *p);
                break;
        }
        if (rc != 0) {
            return -1;
        }
    }
    return 0;
}

/*
 * Return the first non-attribute child of elem, or NULL if elem has no content.
 */
static xml_node *first_content_child(const xml_node *elem)
{
    xml_node *child;

    for (child = (xml_node *)dom_first_child(elem);
         child != NULL;
         child = (xml_node *)dom_next_sibling(child)) {
        if (child->type != XML_ATTRIBUTE) {
            return child;
        }
    }
    return NULL;
}

/*
 * Return the next non-attribute sibling following node, or NULL.
 */
static xml_node *next_content_sibling(const xml_node *node)
{
    xml_node *sib;

    for (sib = (xml_node *)dom_next_sibling(node);
         sib != NULL;
         sib = (xml_node *)dom_next_sibling(sib)) {
        if (sib->type != XML_ATTRIBUTE) {
            return sib;
        }
    }
    return NULL;
}

/*
 * Serialize a single xml_node recursively in FSX Planner / BGLComp format:
 *   - Tab indentation per nesting level
 *   - One attribute per line, indented one tab deeper than the element tag
 *   - Inline single-text elements: <Region>SA</Region>
 *   - Self-closing empty elements: <Vertex\n\tlat="..."\n\tlon="..."/>
 *   - Full support for XML_COMMENT, XML_PI, and XML_CDATA nodes
 */
static int serialize_node(const xml_node *node, sbuf *out, int depth,
                          const char *eol)
{
    xml_node *attr;
    xml_node *first_child;
    xml_node *child;

    if (node == NULL) {
        return 0;
    }

    switch (node->type) {
        case XML_PI:
            if (append_tabs(out, depth) != 0 ||
                sbuf_append_cstr(out, "<?") != 0 ||
                sbuf_append_cstr(out, (node->name != NULL) ? sbuf_cstr(node->name) : "") != 0) {
                return -1;
            }
            if (node->value != NULL && sbuf_len(node->value) > 0) {
                if (sbuf_append_char(out, ' ') != 0 ||
                    sbuf_append_cstr(out, sbuf_cstr(node->value)) != 0) {
                    return -1;
                }
            }
            if (sbuf_append_cstr(out, "?>") != 0 ||
                sbuf_append_cstr(out, eol) != 0) {
                return -1;
            }
            return 0;

        case XML_COMMENT:
            if (append_tabs(out, depth) != 0 ||
                sbuf_append_cstr(out, "<!--") != 0 ||
                sbuf_append_cstr(out, (node->value != NULL) ? sbuf_cstr(node->value) : "") != 0 ||
                sbuf_append_cstr(out, "-->") != 0 ||
                sbuf_append_cstr(out, eol) != 0) {
                return -1;
            }
            return 0;

        case XML_CDATA:
            if (append_tabs(out, depth) != 0 ||
                sbuf_append_cstr(out, "<![CDATA[") != 0 ||
                sbuf_append_cstr(out, (node->value != NULL) ? sbuf_cstr(node->value) : "") != 0 ||
                sbuf_append_cstr(out, "]]>") != 0 ||
                sbuf_append_cstr(out, eol) != 0) {
                return -1;
            }
            return 0;

        case XML_TEXT:
            if (append_tabs(out, depth) != 0 ||
                append_escaped(out, (node->value != NULL) ? sbuf_cstr(node->value) : "", 0) != 0 ||
                sbuf_append_cstr(out, eol) != 0) {
                return -1;
            }
            return 0;

        case XML_ELEMENT:
            if (append_tabs(out, depth) != 0 ||
                sbuf_append_char(out, '<') != 0 ||
                sbuf_append_cstr(out, (node->name != NULL) ? sbuf_cstr(node->name) : "") != 0) {
                return -1;
            }

            /* Emit each attribute on its own indented line. */
            for (attr = xml_first_attr(node); attr != NULL; attr = xml_next_attr(attr)) {
                if (sbuf_append_cstr(out, eol) != 0 ||
                    append_tabs(out, depth + 1) != 0 ||
                    sbuf_append_cstr(out, (attr->name != NULL) ? sbuf_cstr(attr->name) : "") != 0 ||
                    sbuf_append_cstr(out, "=\"") != 0 ||
                    append_escaped(out, (attr->value != NULL) ? sbuf_cstr(attr->value) : "", 1) != 0 ||
                    sbuf_append_char(out, '"') != 0) {
                    return -1;
                }
            }

            first_child = first_content_child(node);
            if (first_child == NULL) {
                /* Empty element: self-close immediately. */
                if (sbuf_append_cstr(out, "/>") != 0 ||
                    sbuf_append_cstr(out, eol) != 0) {
                    return -1;
                }
                return 0;
            }

            /* Single text child (e.g. <Region>SA</Region>): keep inline. */
            if (first_child->type == XML_TEXT &&
                next_content_sibling(first_child) == NULL) {
                if (sbuf_append_char(out, '>') != 0 ||
                    append_escaped(out, (first_child->value != NULL) ? sbuf_cstr(first_child->value) : "", 0) != 0 ||
                    sbuf_append_cstr(out, "</") != 0 ||
                    sbuf_append_cstr(out, (node->name != NULL) ? sbuf_cstr(node->name) : "") != 0 ||
                    sbuf_append_char(out, '>') != 0 ||
                    sbuf_append_cstr(out, eol) != 0) {
                    return -1;
                }
                return 0;
            }

            /* Element with child elements/comments/mixed children. */
            if (sbuf_append_char(out, '>') != 0 ||
                sbuf_append_cstr(out, eol) != 0) {
                return -1;
            }

            for (child = first_child; child != NULL; child = next_content_sibling(child)) {
                if (serialize_node(child, out, depth + 1, eol) != 0) {
                    return -1;
                }
            }

            if (append_tabs(out, depth) != 0 ||
                sbuf_append_cstr(out, "</") != 0 ||
                sbuf_append_cstr(out, (node->name != NULL) ? sbuf_cstr(node->name) : "") != 0 ||
                sbuf_append_char(out, '>') != 0 ||
                sbuf_append_cstr(out, eol) != 0) {
                return -1;
            }
            return 0;

        default:
            return 0;
    }
}

/*
 * Serialize the complete bgl_xml_doc (prolog + root DOM tree) to a file on disk.
 */
static int bgl_xml_write_file(const bgl_xml_doc *doc, const char *filename,
                              int use_lf, size_t *out_bytes)
{
    const char *eol = use_lf ? "\n" : "\r\n";
    sbuf *buf;
    FILE *fp;
    size_t i;
    size_t len;

    if (doc == NULL || doc->tree == NULL || filename == NULL) {
        return -1;
    }

    buf = sbuf_init(163840UL);
    if (buf == NULL) {
        return -1;
    }

    for (i = 0; i < doc->prolog_count; ++i) {
        if (serialize_node(doc->prolog[i], buf, 0, eol) != 0) {
            sbuf_kill(buf);
            return -1;
        }
    }

    if (serialize_node(xml_root(doc->tree), buf, 0, eol) != 0) {
        sbuf_kill(buf);
        return -1;
    }

    fp = fopen(filename, "wb");
    if (fp == NULL) {
        sbuf_kill(buf);
        return -1;
    }

    len = sbuf_len(buf);
    if (len > 0 && fwrite(sbuf_cstr(buf), 1, len, fp) != len) {
        fclose(fp);
        sbuf_kill(buf);
        return -1;
    }

    if (fclose(fp) != 0) {
        sbuf_kill(buf);
        return -1;
    }

    if (out_bytes != NULL) {
        *out_bytes = len;
    }
    sbuf_kill(buf);
    return 0;
}

/*
 * Count direct child elements of parent matching tag_name (or all child
 * elements when tag_name is NULL).
 */
static size_t count_child_elems(const xml_node *parent, const char *tag_name)
{
    xml_node *child;
    size_t count = 0;

    if (parent == NULL) {
        return 0;
    }
    for (child = xml_first_child_elem(parent);
         child != NULL;
         child = xml_next_sibling_elem(child)) {
        if (tag_name == NULL ||
            (child->name != NULL && sbuf_cmp_cstr(child->name, tag_name) == 0)) {
            ++count;
        }
    }
    return count;
}

/*
 * Recursively count descendant elements matching tag_name inside subtree root.
 */
static size_t count_descendant_elems(const xml_node *node, const char *tag_name)
{
    xml_node *child;
    size_t total = 0;

    if (node == NULL) {
        return 0;
    }
    for (child = xml_first_child_elem(node);
         child != NULL;
         child = xml_next_sibling_elem(child)) {
        if (tag_name == NULL ||
            (child->name != NULL && sbuf_cmp_cstr(child->name, tag_name) == 0)) {
            ++total;
        }
        total += count_descendant_elems(child, tag_name);
    }
    return total;
}

/*
 * Load the XML file from disk into a libdglib DOM and print a config summary.
 */
static int load_and_inspect_config(const char *filename, int verbose)
{
    xml_error err;
    dom_tree *doc;
    xml_node *root;
    xml_node *airport;
    xml_node *region;
    xml_node *services;
    xml_node *aprons;
    xml_node *edge_lights;
    xml_node *fence;
    xml_node *node;
    size_t total_elems;

    memset(&err, 0, sizeof(err));
    doc = xml_parse_file(filename, XML_ENC_AUTO,
                         XML_OPT_KEEP_COMMENTS | XML_OPT_KEEP_PI, &err);
    if (doc == NULL) {
        fprintf(stderr, "Error: failed to parse '%s' (code=%d, line=%lu, col=%lu): %s\n",
                filename, err.code, (unsigned long)err.line,
                (unsigned long)err.col, err.msg);
        return -1;
    }

    root = xml_root(doc);
    if (root == NULL) {
        fprintf(stderr, "Error: '%s' has no root element.\n", filename);
        xml_kill(doc);
        return -1;
    }

    total_elems = 1UL + count_descendant_elems(root, NULL);
    printf("\nLoaded XML DOM from '%s' (%lu elements parsed)\n",
           filename, (unsigned long)total_elems);
    printf("  Root: <%s version=\"%s\">\n",
           (root->name != NULL) ? sbuf_cstr(root->name) : "",
           xml_get_attr_cstr(root, "version", "?"));

    airport = xml_find_elem(root, "Airport");
    if (airport != NULL) {
        region      = xml_find_elem(airport, "Region");
        services    = xml_find_elem(airport, "Services");
        aprons      = xml_find_elem(airport, "Aprons");
        edge_lights = xml_find_elem(airport, "ApronEdgeLights");
        fence       = xml_find_elem(airport, "BoundaryFence");

        printf("  Airport: %s - %s (%s, %s, Region=%s)\n",
               xml_get_attr_cstr(airport, "ident", "?"),
               xml_get_attr_cstr(airport, "name", "?"),
               xml_get_attr_cstr(airport, "city", "?"),
               xml_get_attr_cstr(airport, "country", "?"),
               (region != NULL) ? xml_elem_text_cstr(region, "?") : "?");
        printf("  Position: lat=%s, lon=%s, alt=%s, magvar=%s\n",
               xml_get_attr_cstr(airport, "lat", "?"),
               xml_get_attr_cstr(airport, "lon", "?"),
               xml_get_attr_cstr(airport, "alt", "?"),
               xml_get_attr_cstr(airport, "magvar", "?"));
        printf("  Summary:\n");
        printf("    Fuels           : %lu\n", (unsigned long)count_child_elems(services, "Fuel"));
        printf("    Aprons          : %lu (%lu vertices)\n",
               (unsigned long)count_child_elems(aprons, "Apron"),
               (unsigned long)count_descendant_elems(aprons, "Vertex"));
        printf("    EdgeLights      : %lu (%lu vertices)\n",
               (unsigned long)count_child_elems(edge_lights, "EdgeLights"),
               (unsigned long)count_descendant_elems(edge_lights, "Vertex"));
        printf("    BoundaryFence   : %lu vertices\n",
               (unsigned long)count_child_elems(fence, "Vertex"));
        printf("    Jetways         : %lu\n", (unsigned long)count_child_elems(airport, "Jetway"));
        printf("    Runways         : %lu (ILS=%lu, VASI=%lu)\n",
               (unsigned long)count_child_elems(airport, "Runway"),
               (unsigned long)count_descendant_elems(airport, "Ils"),
               (unsigned long)count_descendant_elems(airport, "Vasi"));
        printf("    Starts          : %lu\n", (unsigned long)count_child_elems(airport, "Start"));
        printf("    TaxiwayPoints   : %lu\n", (unsigned long)count_child_elems(airport, "TaxiwayPoint"));
        printf("    TaxiwayParkings : %lu\n", (unsigned long)count_child_elems(airport, "TaxiwayParking"));
        printf("    TaxiNames       : %lu\n", (unsigned long)count_child_elems(airport, "TaxiName"));
        printf("    TaxiwayPaths    : %lu\n", (unsigned long)count_child_elems(airport, "TaxiwayPath"));
        printf("    TaxiwaySigns    : %lu\n", (unsigned long)count_child_elems(airport, "TaxiwaySign"));
        printf("    Approaches      : %lu (%lu transitions, %lu legs)\n",
               (unsigned long)count_child_elems(airport, "Approach"),
               (unsigned long)count_descendant_elems(airport, "Transition"),
               (unsigned long)count_descendant_elems(airport, "Leg"));
        printf("    Comms           : %lu\n", (unsigned long)count_child_elems(airport, "Com"));
        printf("    Airport NDBs    : %lu\n", (unsigned long)count_child_elems(airport, "Ndb"));
        printf("    Top-level Navs  : Markers=%lu, VOR=%lu, SceneryObjects=%lu\n",
               (unsigned long)count_child_elems(root, "Marker"),
               (unsigned long)count_child_elems(root, "Vor"),
               (unsigned long)count_child_elems(root, "SceneryObject"));

        if (verbose) {
            printf("\n  Runways detail:\n");
            for (node = xml_first_child_elem(airport);
                 node != NULL;
                 node = xml_next_sibling_elem(node)) {
                if (node->name != NULL && sbuf_cmp_cstr(node->name, "Runway") == 0) {
                    printf("    RWY %s: surface=%s length=%s width=%s heading=%s\n",
                           xml_get_attr_cstr(node, "number", "?"),
                           xml_get_attr_cstr(node, "surface", "?"),
                           xml_get_attr_cstr(node, "length", "?"),
                           xml_get_attr_cstr(node, "width", "?"),
                           xml_get_attr_cstr(node, "heading", "?"));
                }
            }
            printf("  Com frequencies:\n");
            for (node = xml_first_child_elem(airport);
                 node != NULL;
                 node = xml_next_sibling_elem(node)) {
                if (node->name != NULL && sbuf_cmp_cstr(node->name, "Com") == 0) {
                    printf("    %-10s %s MHz (%s)\n",
                           xml_get_attr_cstr(node, "type", "?"),
                           xml_get_attr_cstr(node, "frequency", "?"),
                           xml_get_attr_cstr(node, "name", "?"));
                }
            }
        }
    }

    xml_kill(doc);
    return 0;
}

int main(int argc, char *argv[])
{
    const char *out_path = "default.xml";
    int force_rebuild = 0;
    int use_lf = 0;
    int verbose = 0;
    int rc;
    int longindex = 0;
    dg_getopt_data gopt;

    dgoption options[] = {
        { "output",  DG_REQUIRED_ARGUMENT, NULL, 'o', "Target XML config file (default: default.xml)" },
        { "force",   DG_NO_ARGUMENT,       NULL, 'f', "Rebuild and overwrite even if file exists" },
        { "lf",      DG_NO_ARGUMENT,       NULL, 256, "Use Unix LF line endings instead of CRLF" },
        { "verbose", DG_NO_ARGUMENT,       NULL, 'v', "Print runway and COM details after loading" },
        { "help",    DG_NO_ARGUMENT,       NULL, 'h', "Show this help message" },
        { NULL,      0,                    NULL, 0,   NULL }
    };

    dg_alloc_init();
    dg_getopt_init(&gopt);
    while ((rc = dg_getopt_long_r(argc, argv, "o:fvh", options, &longindex, &gopt)) != -1) {
        switch (rc) {
            case 'o':
                out_path = gopt.dg_optarg;
                break;
            case 'f':
                force_rebuild = 1;
                break;
            case 256:
                use_lf = 1;
                break;
            case 'v':
                verbose = 1;
                break;
            case 'h':
                dg_getopt_print_help(stdout, "sample_default_xml", "[OPTIONS]", options);
                dglib_shutdown();
                return 0;
            default:
                fprintf(stderr, "Run with --help for usage.\n");
                dglib_shutdown();
                return 1;
        }
    }

    printf("%s %s - XML Config DOM Auto-Rebuilder\n",
           libdglib_getname(NULL), libdglib_getversion(NULL));

    if (!dg_path_file_exists(out_path) || force_rebuild) {
        bgl_xml_doc doc;
        size_t bytes_written = 0;

        if (force_rebuild) {
            printf("Rebuilding '%s' from scratch (--force)...\n", out_path);
        } else {
            printf("Config file '%s' is missing from disk; rebuilding from scratch...\n",
                   out_path);
        }

        if (build_default_xml_dom(&doc) != 0) {
            fprintf(stderr, "Error: failed to construct XML DOM in memory.\n");
            dglib_shutdown();
            return 1;
        }

        printf("Constructed DOM: %lu prolog nodes, %lu total blueprint records, %lu attributes.\n",
               (unsigned long)doc.prolog_count,
               (unsigned long)g_default_xml_node_count,
               (unsigned long)g_default_xml_attr_count);

        if (bgl_xml_write_file(&doc, out_path, use_lf, &bytes_written) != 0) {
            fprintf(stderr, "Error: failed to write '%s'.\n", out_path);
            bgl_xml_doc_kill(&doc);
            dglib_shutdown();
            return 1;
        }

        printf("Saved '%s' (%lu bytes, FSX/BGLComp format with prolog & comments).\n",
               out_path, (unsigned long)bytes_written);
        bgl_xml_doc_kill(&doc);
    } else {
        printf("Config file '%s' already exists on disk; loading existing DOM (use -f to rebuild).\n",
               out_path);
    }

    if (load_and_inspect_config(out_path, verbose) != 0) {
        dglib_shutdown();
        return 1;
    }

    dglib_shutdown();
    return 0;
}
