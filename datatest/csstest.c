#include "config.h"

int css_test(void)
{
	const char *sample_css =
        "/* Global theme tokens */\n"
        "@import url(\"reset.css\") screen;\n"
        ":root {\n"
        "  --bg-color: #1e1e2e; /* dark surface */\n"
        "  --accent: #89b4fa;\n"
        "}\n"
        "body, .container > main {\n"
        "  background: var(--bg-color) url(\"data:image/svg+xml;utf8,<svg/>\");\n"
        "  color: #cdd6f4 !important; /* primary text */\n"
        "}\n"
        "@media (max-width: 768px) {\n"
        "  /* Collapse sidebar on mobile */\n"
        "  .sidebar {\n"
        "    display: none;\n"
        "  }\n"
        "}\n";

    css_error err;
    dom_tree *sheet;
    css_node *root;
    css_node *rule;
    css_node *media;
    css_node *sidebar;
    sbuf *out;

    sheet = css_parse_str(sample_css, strlen(sample_css), CSS_OPT_DEFAULT, &err);
    if (sheet == NULL) {
        fprintf(stderr, "CSS error at %lu:%lu: %s\n",
                (unsigned long)err.line, (unsigned long)err.col, err.msg);
        return 1;
    }

    printf("=== DOM AST ===\n");
    css_dump_tree(sheet, stdout);

    /* Query & mutate rule while preserving its inline comment */
    root = css_root(sheet);
    rule = css_find_rule(root, ".container > main");
    if (rule != NULL) {
        printf("\nCurrent color: %s\n", css_get_prop(rule, "color", "inherit"));
        css_set_prop(sheet, rule, "color", "#ffffff", 1);
        css_set_prop(sheet, rule, "margin", "0 auto", 0);
    }

    /* Inspect nested @media rule */
    media = css_find_at_rule(root, "media", "768px");
    if (media != NULL) {
        sidebar = css_find_rule(media, ".sidebar");
        if (sidebar != NULL) {
            printf("Mobile .sidebar display: %s\n",
                   css_get_prop(sidebar, "display", "block"));
        }
    }

    /* Pretty and minified serialization */
    out = sbuf_init(256);
    css_to_sbuf(sheet, out, 1);
    printf("\n=== Pretty CSS ===\n%s", sbuf_cstr(out));

    sbuf_clear(out);
    css_to_sbuf(sheet, out, 0);
    printf("\n=== Minified CSS ===\n%s\n", sbuf_cstr(out));

    sbuf_kill(out);
    css_kill(sheet);
    dom_pool_shutdown();
    sbuf_pool_shutdown();
    return 0;
}