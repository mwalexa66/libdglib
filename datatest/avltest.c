#include "config.h"
typedef struct record {
	int key;
	const char *label;
} record;

static int cmp_record(const void *a, const void *b)
{
	const record *ra = (const record *)a;
	const record *rb = (const record *)b;
	return (ra->key > rb->key) - (ra->key < rb->key);
}

static void print_record(FILE *fp, const void *data)
{
	const record *r = (const record *)data;
	fprintf(fp, "%d (%s)", r->key, r->label);
}

static int visit_record(void *data, void *user_ctx)
{
	const record *r = (const record *)data;
	(void)user_ctx;
	printf("%d ", r->key);
	return 0;
}
void avl_test(int argc, char *argv[])
{
	avltree *t;
	record *node;
	record query;
	int keys[] = {50, 20, 70, 10, 30, 60, 80, 25, 35, 5};
	size_t count = sizeof(keys) / sizeof(keys[0]);
	size_t i;
	fprintf(stderr,"==========================================\nAVL Tree structure test\n");
  t = avl_init(cmp_record);
    if (t == NULL) {
        return;
    }

    for (i = 0; i < count; i++) {
        node = (record *)avl_newnode(sizeof(record));
        if (node == NULL) {
            avl_kill(t, NULL);
            return;
        }
        node->key = keys[i];
        node->label = "item";
        avl_insert(t, node);
    }

   printf("Tree structure (size=%lu):\n", (unsigned long)avl_size(t));
    avl_dump(t, stdout, print_record);

    printf("\nSorted walk (avl_getfirst / avl_getnext): ");
    for (node = (record *)avl_getfirst(t);
         node != NULL;
         node = (record *)avl_getnext(node)) {
        printf("%d ", node->key);
    }
    printf("\n");
    avl_kill(t,avl_freenode);
}