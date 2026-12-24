/******************************************************************************
 * MIT License
 * Copyright (c) 1989-2026 Dogging God in Thailand
 *
 * Beginner sample: Build an XML DOM tree completely in memory using libdglib
 * (no prolog) and dump it to stdout in both pretty-printed and raw compact
 * formats.
 *
 * Target XML structure:
 *   <root>
 *     <entry>
 *       <id>ID1</id>
 *       <values date="Today" skip="1"/>
 *       <services>
 *         <service name="https">
 *           <port>8080</port>
 *         </service>
 *       </services>
 *     </entry>
 *     <entry>
 *       <id>ID2</id>
 *       <values date="Today" skip="0"/>
 *       <services>
 *         <service name="http">
 *           <port>80</port>
 *         </service>
 *       </services>
 *     </entry>
 *   </root>
 *
 * Strictly compliant with ANSI C (C89/C90).
 ******************************************************************************/

#include <stdio.h>
#include "libdglib.h"

/*
 * Helper: create <tag>text</tag> and append it to parent.
 * Returns the new element node, or NULL on allocation failure.
 */
static xml_node *append_text_elem(dom_tree *doc, xml_node *parent,
                                  const char *tag, const char *text)
{
    xml_node *elem;
    xml_node *tnode;

    elem = xml_new_element(tag);
    if (elem == NULL) {
        return NULL;
    }
    if (dom_append_child(doc, parent, elem) == NULL) {
        xml_freenode(elem);
        return NULL;
    }

    tnode = xml_new_text(text);
    if (tnode == NULL) {
        return NULL;
    }
    if (dom_append_child(doc, elem, tnode) == NULL) {
        xml_freenode(tnode);
        return NULL;
    }

    return elem;
}

/*
 * Helper: append one <entry> subtree under <root>.
 */
static int add_entry(dom_tree *doc, xml_node *root,
                     const char *id_str, const char *date_str,
                     const char *skip_str, const char *service_name,
                     const char *port_str)
{
    xml_node *entry;
    xml_node *values;
    xml_node *services;
    xml_node *service;

    /* <entry> */
    entry = xml_new_element("entry");
    if (entry == NULL || dom_append_child(doc, root, entry) == NULL) {
        if (entry != NULL) {
            xml_freenode(entry);
        }
        return -1;
    }

    /*   <id>...</id> */
    if (append_text_elem(doc, entry, "id", id_str) == NULL) {
        return -1;
    }

    /*   <values date="..." skip="..."/> */
    values = xml_new_element("values");
    if (values == NULL || dom_append_child(doc, entry, values) == NULL) {
        if (values != NULL) {
            xml_freenode(values);
        }
        return -1;
    }
    if (xml_set_attr(doc, values, "date", date_str) == NULL ||
        xml_set_attr(doc, values, "skip", skip_str) == NULL) {
        return -1;
    }

    /*   <services> */
    services = xml_new_element("services");
    if (services == NULL || dom_append_child(doc, entry, services) == NULL) {
        if (services != NULL) {
            xml_freenode(services);
        }
        return -1;
    }

    /*     <service name="..."> */
    service = xml_new_element("service");
    if (service == NULL || dom_append_child(doc, services, service) == NULL) {
        if (service != NULL) {
            xml_freenode(service);
        }
        return -1;
    }
    if (xml_set_attr(doc, service, "name", service_name) == NULL) {
        return -1;
    }

    /*       <port>...</port> */
    if (append_text_elem(doc, service, "port", port_str) == NULL) {
        return -1;
    }

    return 0;
}

int main(void)
{
    dom_tree *doc;
    xml_node *root;
    xml_node *comment;

    /* Initialize default C RTL allocator (required for static builds; no-op after DLL/SO load). */
    dg_alloc_init();

    /* 1. Create an empty DOM tree. */
    doc = dom_init();
    if (doc == NULL) {
        fprintf(stderr, "Error: dom_init() failed.\n");
        return 1;
    }

    /* 2. Create the <root> element and attach it as the DOM root. */
    root = xml_new_element("root");
    if (root == NULL || dom_set_root(doc, root) == NULL) {
        if (root != NULL) {
            xml_freenode(root);
        }
        xml_kill(doc);
        dglib_shutdown();
        fprintf(stderr, "Error: failed to create root element.\n");
        return 1;
    }

    /* Optional: attach a comment inside <root> (no XML prolog needed). */
    comment = xml_new_comment(" config file for services ");
    if (comment == NULL || dom_append_child(doc, root, comment) == NULL) {
        if (comment != NULL) {
            xml_freenode(comment);
        }
        xml_kill(doc);
        dglib_shutdown();
        fprintf(stderr, "Error: failed to append comment.\n");
        return 1;
    }

    /* 3. Populate the two <entry> nodes. */
    if (add_entry(doc, root, "ID1", "Today", "1", "https", "8080") != 0 ||
        add_entry(doc, root, "ID2", "Today", "0", "http",  "80")   != 0) {
        xml_kill(doc);
        dglib_shutdown();
        fprintf(stderr, "Error: failed to build XML entries.\n");
        return 1;
    }

    /* 4. Dump to stdout in pretty-printed format (pretty = 1). */
    printf("=== Pretty Print ===\n");
    if (xml_dump(doc, stdout, 1) != XML_OK) {
        fprintf(stderr, "Error: xml_dump (pretty) failed.\n");
    }

    /* 5. Dump to stdout in raw compact format (pretty = 0). */
    printf("\n=== Raw Print ===\n");
    if (xml_dump(doc, stdout, 0) != XML_OK) {
        fprintf(stderr, "Error: xml_dump (raw) failed.\n");
    }
    putchar('\n');

    /* 6. Clean up all DOM nodes and library memory pools. */
    xml_kill(doc);
    dglib_shutdown();

    return 0;
}
