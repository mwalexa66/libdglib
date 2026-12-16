#include "config.h"

void ini_test(int argc, char *argv[])
{
	ini_error err;
	dom_tree *cfg;

	/* 1. Standard ANSI / ASCII path */
	cfg = ini_parse_file("settings.ini", NULL, &err);
	if (cfg != NULL) {
    ini_set_int(cfg, "General", "MyKey", 32);
    ini_save_file(cfg, "settings.ini", NULL, 1); /* 1 = CRLF (\r\n) */
    ini_kill(cfg);
	}
}