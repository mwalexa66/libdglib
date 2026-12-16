#include "config.h"

static int sax_on_directive(void *ctx, const squid_file *file, size_t line_no,
                            const char *name, const sbuf * const *args, size_t argc,
                            const char *inline_comment)
{
    (void)ctx;
    printf("[SAX] %s:%lu -> %s (argc=%lu, arg0=%s%s%s)\n",
           sbuf_cstr(file->path), (unsigned long)line_no,
           name, (unsigned long)argc,
           argc > 0 ? sbuf_cstr(args[0]) : "<none>",
           inline_comment != NULL ? ", comment=" : "",
           inline_comment != NULL ? inline_comment : "");
    return 0;
}

int squid_conf_test(void)
{
    const char *sample_squid =
        "# Squid forward proxy configuration\n"
        "acl localnet src 10.0.0.0/8 # corporate RFC1918\n"
        "acl localnet src 192.168.0.0/16\n"
        "acl blocked_ext url_regex -i ^http://.*\\.exe$\n"
        "acl anchor_test url_regex http://example.com#section1\n"
        "\n"
        "http_access deny blocked_ext\n"
        "http_access allow localnet\n"
        "http_access deny all\n"
        "\n"
        "if ${process_number} = 1\n"
        "    http_port 3128\n"
        "else\n"
        "    http_port 3129\n"
        "endif\n";

    squid_sax_callbacks sax_cb;
    squid_conf *conf;
    squid_node *acl;
    squid_error err;
    sbuf *out;

    /* 1. Pure SAX streaming scan */
    memset(&sax_cb, 0, sizeof(sax_cb));
    sax_cb.on_directive = sax_on_directive;
    squid_sax_parse_str(sample_squid, strlen(sample_squid), ".",
                        &sax_cb, NULL, SQUID_OPT_INCLUDE_SUBTREE, &err);

    /* 2. DOM + O(1) htab index */
    conf = squid_parse_str(sample_squid, strlen(sample_squid), ".",
                           SQUID_OPT_INCLUDE_SUBTREE, &err);
    if (conf == NULL) {
        printf("Parse error in %s:%lu: %s\n", err.file, (unsigned long)err.line, err.msg);
        return 1;
    }

    printf("\n--- Squid DOM AST ---\n");
    squid_dump_tree(conf, stdout);

    /* 3. Walk all 'localnet' ACL definitions across all included files */
    printf("\n--- 'localnet' ACL Entries ---\n");
    for (acl = squid_find_acl(conf, "localnet");
         acl != NULL;
         acl = squid_next_acl(acl)) {
        const squid_file *src = squid_node_file(conf, acl);
        printf("acl %s %s %s (from %s:%lu)\n",
               squid_get_arg(acl, 0),
               squid_get_arg(acl, 1),
               squid_get_arg(acl, 2),
               sbuf_cstr(src->path),
               (unsigned long)acl->line_no);
    }

    /* 4. Round-trip serialize back to squid.conf format */
    out = sbuf_init(256);
    squid_to_sbuf(conf, NULL, out, 0);
    printf("\n--- Serialized Output ---\n%s", sbuf_cstr(out));

    sbuf_kill(out);
    squid_kill(conf);
    dom_pool_shutdown();
    sbuf_pool_shutdown();
    return 0;
}