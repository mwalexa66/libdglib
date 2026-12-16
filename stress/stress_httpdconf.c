/* stress_httpconf.c
 * gcc -std=c89 -Wall -O0 -g -I../src stress_httpdconf.c ../src/sbuf.c ../src/dom.c ../src/htab.c ../src/httpconf.c -o stress_httpconf
 * valgrind --leak-check=full --show-leak-kinds=all ./stress_httpconf
 */
#include "libdglib.h"
#include <stdio.h>
#include <string.h>

static int fails = 0;
#define CHECK(c, m) do { if (!(c)) { fprintf(stderr, "FAIL: %s\n", m); fails++; } } while (0)

int main(void)
{
    httpd_error err;
    httpd_conf *conf;
    httpd_node *root;
    httpd_node *n;
    sbuf *out;
    const char *src =
        "ServerRoot /usr/local/apache2\n"
        "Listen 80\n"
        "<VirtualHost *:80>\n"
        "    ServerName example.com\n"
        "    DocumentRoot /var/www\n"
        "</VirtualHost>\n"
        "# comment\n"
        "\n";

    memset(&err, 0, sizeof(err));
    conf = httpd_parse_str(src, strlen(src), ".", HTTPD_OPT_NO_INCLUDES, &err);
    CHECK(conf != NULL, "parse");
    if (conf == NULL) {
        printf("httpconf stress done. Failures: %d\n", fails);
        return 1;
    }

    root = httpd_root(conf);
    CHECK(root != NULL && root->type == HTTPD_ROOT, "root");

    n = httpd_find_first(conf, "Listen");
    CHECK(n != NULL && n->type == HTTPD_DIRECTIVE, "find Listen");
    if (n) {
        CHECK(strcmp(httpd_get_arg(n, 0), "80") == 0, "arg");
    }

    n = httpd_find_first(conf, "VirtualHost");
    CHECK(n != NULL && n->type == HTTPD_SECTION, "find VH");

    out = sbuf_init(0);
    CHECK(httpd_to_sbuf(conf, NULL, out, 0) == HTTPD_OK, "serialize");
    sbuf_kill(out);

    httpd_kill(conf);

    /* syntax error path */
    conf = httpd_parse_str("<VirtualHost>\nServerName x\n", 27, ".", 0, &err);
    CHECK(conf == NULL && err.code == HTTPD_ERR_UNCLOSED, "unclosed");

	/* 
	 * make sure the pool slabs are properly released for 
	 * the app to be leak free - valgrind leak detector
	 */
	sbuf_pool_shutdown();
	dom_pool_shutdown();

    printf("httpconf stress done. Failures: %d\n", fails);
    return fails ? 1 : 0;
}