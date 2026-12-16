#include "config.h"

int netrc_test(void)
{
    const char *sample_netrc =
        "# Production FTP & API credentials\n"
        "machine ftp.example.com # primary archive\n"
        "  login deploy\n"
        "  password \"s3cr3t #1!\" # rotated monthly\n"
        "  account ops-billing\n"
        "  macdef init\n"
        "  binary\n"
        "  cd /pub/incoming\n"
        "\n"
        "default # fallback anonymous login\n"
        "  login anonymous\n"
        "  password guest@example.com\n";

    netrc_error err;
    dom_tree *rc_doc;
    const char *user;
    const char *pass;
    const char *acct;
    sbuf *out;

    rc_doc = netrc_parse_str(sample_netrc, strlen(sample_netrc),
                             NETRC_OPT_DEFAULT, &err);
    if (rc_doc == NULL) {
        fprintf(stderr, ".netrc error at %lu:%lu: %s\n",
                (unsigned long)err.line, (unsigned long)err.col, err.msg);
        return 1;
    }

    printf("=== DOM AST (passwords masked) ===\n");
    netrc_dump_tree(rc_doc, stdout, 1);

    /* Query explicit host and fallback host */
    if (netrc_get_credentials(rc_doc, "ftp.example.com", &user, &pass, &acct) == 0) {
        printf("\nftp.example.com -> login=%s, pass=%s, account=%s\n",
               user, pass, acct);
    }
    if (netrc_get_credentials(rc_doc, "mirror.other.org", &user, &pass, NULL) == 0) {
        printf("mirror.other.org (via default) -> login=%s, pass=%s\n",
               user, pass);
    }

    /* Update existing host password (keeps inline comment) & add a new host */
    netrc_set_machine(rc_doc, "ftp.example.com", NULL, "n3w p@ss#2", NULL);
    netrc_set_machine(rc_doc, "git.internal.local", "ci-bot", "tok_9981", NULL);

    out = sbuf_init(256);
    netrc_to_sbuf(rc_doc, out);
    printf("\n=== Serialized .netrc ===\n%s", sbuf_cstr(out));

    sbuf_kill(out);
    netrc_kill(rc_doc);
    dom_pool_shutdown();
    sbuf_pool_shutdown();
    return 0;
}