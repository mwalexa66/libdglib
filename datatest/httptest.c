#include "config.h"

static int sax_on_directive(void *ctx, const httpd_file *file, size_t line_no,
                            const char *name, const sbuf * const *args, size_t argc)
{
    (void)ctx;
    printf("[SAX] %s:%lu -> %s (argc=%lu, arg0=%s)\n",
           sbuf_cstr(file->path), (unsigned long)line_no,
           name, (unsigned long)argc,
           argc > 0 ? sbuf_cstr(args[0]) : "<none>");
    return 0;
}

int http_test(void)
{
    const char *sample_conf =
        "# Main Apache server configuration\n"
        "ServerRoot \"/etc/httpd\"\n"
        "Listen 80\n"
        "\n"
        "<VirtualHost *:80>\n"
        "    ServerName example.com\n"
        "    DocumentRoot \"/var/www/html#v1\" # literal '#' preserved inside quotes\n"
        "    RewriteRule ^/anchor#top$ /index.html [R=301,L]\n"
        "</VirtualHost>\n";

    httpd_sax_callbacks sax_cb;
    httpd_conf *conf;
    httpd_node *match;
    httpd_error err;
    sbuf *out;

    /* 1. Pure SAX streaming mode (zero DOM allocations) */
    memset(&sax_cb, 0, sizeof(sax_cb));
    sax_cb.on_directive = sax_on_directive;
    httpd_sax_parse_str(sample_conf, strlen(sample_conf), ".",
                        &sax_cb, NULL, HTTPD_OPT_INCLUDE_SUBTREE, &err);

    /* 2. DOM + O(1) htab index mode (use HTTPD_OPT_INCLUDE_FLATTEN to splice inline) */
    conf = httpd_parse_str(sample_conf, strlen(sample_conf), ".",
                           HTTPD_OPT_INCLUDE_SUBTREE, &err);
    if (conf == NULL) {
        printf("Parse error in %s:%lu: %s\n", err.file, (unsigned long)err.line, err.msg);
        return 1;
    }

    printf("\n--- DOM AST ---\n");
    httpd_dump_tree(conf, stdout);

    /* 3. O(1) indexed query across all files & scopes */
    printf("\n--- Indexed 'ServerName' Matches ---\n");
    for (match = httpd_find_first(conf, "ServerName");
         match != NULL;
         match = httpd_next_match(match)) {
        const httpd_file *src = httpd_node_file(conf, match);
        const char *new_host[] = { "api.example.com" };

        printf("Found ServerName = %s in %s at line %lu\n",
               httpd_get_arg(match, 0), sbuf_cstr(src->path),
               (unsigned long)match->line_no);

        /* Mutate in place; marks owning file dirty */
        httpd_set_directive_args(conf, match, new_host, 1);
    }

    /* 4. Round-trip serialize back to httpd.conf format */
    out = sbuf_init(256);
    httpd_to_sbuf(conf, NULL, out, 0);
    printf("\n--- Serialized Output ---\n%s", sbuf_cstr(out));

    sbuf_kill(out);
    httpd_kill(conf);
    dom_pool_shutdown();
    sbuf_pool_shutdown();
    return 0;
}