#ifndef domtest_h
#define domtest_h
#include "config.h"

extern void dom_test(int, char **);
extern void xml_test(void);
extern void mmap_test(int, char **);
extern void avl_test(int, char **);
extern void rb_test(int, char **);
extern void pool_test(int, char **);
extern int digraph_test(void);
extern int netrc_test(void);
extern int regex_test(void);
extern int http_test(void);
extern int squid_conf_test(void);
extern int cconv_test(void);
extern int css_test(void);
int do_bitset_test(void);
extern int html_test(void);
extern int lru_test(void);
extern int array_test(void);
extern int trie_test(void);
extern int arena_test(void);


#endif