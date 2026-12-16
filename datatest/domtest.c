/* unit to test the dom structure */
#include "config.h"

typedef struct dom_elem {
	const char *tag;
	const char *id;
	const char *text;
} dom_elem;

static dom_elem *make_elem(const char *tag, const char *id, const char *text) {
	dom_elem *el;

	el = (dom_elem *)dom_newnode(sizeof(dom_elem));
	if (el != NULL) {
		el->tag = tag;
		el->id = id;
		el->text = text;
	}
	return el;
}

static void print_elem(FILE *fp, const void *node) {
	const dom_elem *el = (const dom_elem *)node;
	fprintf(fp, "<%s", el->tag);
	if (el->id != NULL) {
		fprintf(fp, " id=\"%s\"", el->id);
	}
	if (el->text != NULL) {
		fprintf(fp, "> \"%s\"", el->text);
	} else {
		fprintf(fp, ">");
	}
}

static int match_id(const void *node, const void *ctx) {
	const dom_elem *el = (const dom_elem *)node;
	const char *target_id = (const char *)ctx;
	return (el->id != NULL && strcmp(el->id, target_id) == 0) ? 1 : 0;
}

static int match_tag(const void *node, const void *ctx) {
	const dom_elem *el = (const dom_elem *)node;
	return (strcmp(el->tag, (const char *)ctx) == 0) ? 1 : 0;
}

static int print_match(void *node, void *ctx) {
	const dom_elem *el = (const dom_elem *)node;
	(void)ctx;
	printf("  matched <%s>: %s\n", el->tag, el->text ? el->text : "");
	return 0;
}

void dom_test(int argc, char *argv[]) {
	dom_tree *doc;
	dom_elem *html;
	dom_elem *head;
	dom_elem *body;
	dom_elem *p1;
	dom_elem *p2;
	dom_elem *p3;
	dom_elem *wrapper;
	dom_elem *found;
	dom_elem *child;
	dom_iter it;

	doc = dom_init();
	if (doc == NULL) {
		return;
	}

	html = make_elem("html", NULL, NULL);
	head = make_elem("head", NULL, NULL);
	body = make_elem("body", "main", NULL);
	p1   = make_elem("p", "intro", "Hello");
	p2   = make_elem("p", "mid",   "Middle");
	p3   = make_elem("p", "end",   "World");

	dom_set_root(doc, html);
	dom_append_child(doc, html, body);
	dom_prepend_child(doc, html, head);

	dom_append_child(doc, body, p1);
	dom_append_child(doc, body, p3);
	dom_insert_before(doc, p3, p2);

	/* Wrap <p id="mid"> inside a new <section> parent */
	wrapper = make_elem("section", "box", NULL);
	dom_wrap_node(doc, p2, wrapper);

	printf("DOM tree (size=%lu):\n", (unsigned long)dom_size(doc));
	dom_dump(doc, stdout, print_elem);

	/* Iterate direct children of <body> */
	printf("\nDirect children of <body>:\n");
	dom_iter_children(&it, body);
	while ((child = (dom_elem *)dom_iter_next(&it)) != NULL) {
		printf("  child: <%s>\n", child->tag);
	}

	/* Search by ID and find all <p> tags */
	found = (dom_elem *)dom_find(dom_root(doc), match_id, "mid");
	if (found != NULL) {
		printf("\nFound #mid inside parent <%s> at depth %lu\n",
		       ((dom_elem *)dom_parent(found))->tag,
		       (unsigned long)dom_depth(found));
	}

	printf("\nAll <p> elements:\n");
	dom_find_all(dom_root(doc), match_tag, "p", print_match, NULL);

	/* Delete <section id="box"> and its <p id="mid"> child subtree */
	dom_delete(doc, wrapper, NULL);
	printf("\nAfter deleting #box (size=%lu):\n", (unsigned long)dom_size(doc));
	dom_dump(doc, stdout, print_elem);

	/* Clear all nodes and reuse container */
	dom_clear(doc, NULL);
	printf("\nAfter dom_clear: size=%lu\n", (unsigned long)dom_size(doc));

	dom_kill(doc, NULL);
	dom_pool_shutdown();
}
