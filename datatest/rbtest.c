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

void rb_test(int argc, char *argv[])
{
	rbtree *t;
    record *node;
    record query;
    int keys[] = {50, 20, 70, 10, 30, 60, 80, 25, 35, 5};
    size_t count = sizeof(keys) / sizeof(keys[0]);
    size_t i;
		fprintf(stderr,"==========================================\nRB Tree structure test\n");

    t = rb_init(cmp_record);
    if (t == NULL) {
        return;
    }

    for (i = 0; i < count; i++) {
        node = (record *)rb_newnode(sizeof(record));
        if (node == NULL) {
            rb_kill(t, NULL);
            return;
        }
        node->key = keys[i];
        node->label = "item";
        rb_insert(t, node);
    }

    printf("Tree structure (size=%lu):\n", (unsigned long)rb_size(t));
    rb_dump(t, stdout, print_record);

    printf("\nSorted walk (rb_getfirst / rb_getnext): ");
    for (node = (record *)rb_getfirst(t);
         node != NULL;
         node = (record *)rb_getnext(node)) {
        printf("%d ", node->key);
    }
    printf("\n");

    printf("Descending callback (rb_traverse):       ");
    rb_traverse(t, RB_TRAVERSE_DESC, visit_record, NULL);
    printf("\n");

    printf("Pre-order callback (rb_traverse):        ");
    rb_traverse(t, RB_TRAVERSE_PRE, visit_record, NULL);
    printf("\n\n");

    /* delete node 20 and free unlinked block */
    query.key = 20;
    node = (record *)rb_delete(t, &query);
    if (node != NULL) {
        printf("Deleted key %d\n", node->key);
        rb_freenode(node);
    }
    rb_dump(t, stdout, print_record);

    /* clear and reuse as an empty container */
    rb_clear(t, NULL);
    printf("\nAfter rb_clear: size=%lu\n", (unsigned long)rb_size(t));
    rb_dump(t, stdout, print_record);

    rb_kill(t, NULL);
    /*pause_console(NULL);*/
}


typedef struct item {
    int id;
    double score;
} item;

static mpool *g_item_pool = NULL;

/* Custom intrusive allocator/deallocator backed by mpool */
void *pool_rb_newnode(mpool *pool, size_t payload_size)
{
    rb_node *node;

    node = (rb_node *)mpool_calloc(pool, 1, sizeof(rb_node) + payload_size);
    return RB_USERSPACE(node);
}

void pool_rb_freenode(void *user_ptr)
{
    mpool_free(g_item_pool, RB_HEADER(user_ptr));
}

void noop_freenode(void *user_ptr)
{
    (void)user_ptr;
}

int cmp_item(const void *a, const void *b)
{
    const item *ia = (const item *)a;
    const item *ib = (const item *)b;
    return (ia->id > ib->id) - (ia->id < ib->id);
}


/* memory pool test
 */
void pool_test(int argc, char *argv[])
{
    rbtree *tree;
    item *node;
    item query;
    int i;
		fprintf(stderr,"==========================================\nMemory pool test\n");

    /* Create a pool sized for (rb_node header + item payload), 32 nodes per slab */
    g_item_pool = mpool_init(sizeof(rb_node) + sizeof(item), 32);
    if (g_item_pool == NULL) {
        return;
    }

    tree = rb_init(cmp_item);
    if (tree == NULL) {
        mpool_kill(g_item_pool);
        return;
    }

    /* Insert 100 items (automatically chains 4 slabs of 32 blocks) */
    for (i = 0; i < 100; i++) {
        node = (item *)pool_rb_newnode(g_item_pool, sizeof(item));
        node->id = i * 10;
        node->score = (double)i * 1.5;
        rb_insert(tree, node);
    }

    printf("Active pool blocks: %lu / %lu\n",
           (unsigned long)mpool_active_count(g_item_pool),
           (unsigned long)mpool_capacity(g_item_pool));

    /* Individual delete returns the block straight to the pool's free list */
    query.id = 200;
    node = (item *)rb_delete(tree, &query);
    if (node != NULL) {
        pool_rb_freenode(node);
    }

    printf("After deleting 1 node: active = %lu\n",
           (unsigned long)mpool_active_count(g_item_pool));

    /* Bulk teardown: unlink tree without individual frees, then reset pool in O(1) */
    rb_clear(tree, noop_freenode);
    mpool_clear(g_item_pool);

    printf("After bulk reset: active = %lu, warm capacity = %lu\n",
           (unsigned long)mpool_active_count(g_item_pool),
           (unsigned long)mpool_capacity(g_item_pool));

    rb_kill(tree, noop_freenode);
    mpool_kill(g_item_pool);
}

