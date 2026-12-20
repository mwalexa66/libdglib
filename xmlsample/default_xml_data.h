/******************************************************************************
 * MIT License
 * Copyright (c) 1989-2026 Dogging God in Thailand
 *
 * Declarative blueprint tables for rebuilding the default FSX/BGLComp XML
 * document (modeled on AF2_VTBS.xml / SAEZ airport configuration) from scratch
 * using the libdglib XML DOM API.
 *
 * Strictly compliant with ANSI C (C89/C90).
 ******************************************************************************/

#ifndef DEFAULT_XML_DATA_H
#define DEFAULT_XML_DATA_H

#include <stddef.h>

typedef enum default_xml_kind {
    DXML_PI = 0,       /* XML declaration / processing instruction: <?name text?> */
    DXML_COMMENT,      /* XML comment: <!--text--> */
    DXML_ELEMENT       /* XML element with optional attributes and text child */
} default_xml_kind;

typedef struct default_xml_attr_spec {
    const char *name;
    const char *value;
} default_xml_attr_spec;

typedef struct default_xml_node_spec {
    int kind;              /* default_xml_kind */
    int depth;             /* -1 for prolog nodes, 0 for root, 1..N for descendants */
    const char *name;      /* PI target or element tag (NULL for DXML_COMMENT) */
    const char *text;      /* PI data, comment body, or inline text (NULL if none) */
    size_t first_attr;     /* starting index in g_default_xml_attrs[] */
    size_t attr_count;     /* attribute count in g_default_xml_attrs[] */
} default_xml_node_spec;

extern const default_xml_attr_spec g_default_xml_attrs[];
extern const size_t g_default_xml_attr_count;

extern const default_xml_node_spec g_default_xml_nodes[];
extern const size_t g_default_xml_node_count;

#endif /* DEFAULT_XML_DATA_H */
