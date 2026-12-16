#include "config.h"

typedef struct tag_key {
    char name[32];
} tag_key;

typedef struct file_entry {
    char filename[64];
    long size;
} file_entry;

static int cmp_tag(const void *a, const void *b)
{
    return strcmp(((const tag_key *)a)->name, ((const tag_key *)b)->name);
}

static void print_tag(FILE *fp, const void *ptr)
{
    fprintf(fp, "\"%s\"", ((const tag_key *)ptr)->name);
}

static void print_file(FILE *fp, const void *ptr)
{
    const file_entry *fe = (const file_entry *)ptr;
    fprintf(fp, "%s (%ldB)", fe->filename, fe->size);
}

static void add_tagged_file(mmap *mm, const char *tag,
                            const char *filename, long size)
{
    tag_key *k = (tag_key *)mmap_newkey(sizeof(tag_key));
    file_entry *v = (file_entry *)mmap_newval(sizeof(file_entry));

    if (k != NULL && v != NULL) {
        strcpy(k->name, tag);
        strcpy(v->filename, filename);
        v->size = size;
        mmap_insert(mm, k, v);
    }
}

void mmap_test(int argc, char *argv[])
{
mmap *index;
    tag_key lookup;
    tag_key *k;
    tag_key *found_k;
    file_entry *v;
    file_entry *next_v;

    index = mmap_init(cmp_tag, NULL, NULL);
    if (index == NULL) {
        return;
    }

    /* Insert multiple values per key (triggers AVL rotations + list appends) */
    add_tagged_file(index, "source", "dom.c",  18420);
    add_tagged_file(index, "header", "dom.h",   3120);
    add_tagged_file(index, "source", "mmap.c", 16890);
    add_tagged_file(index, "doc",    "readme.txt", 940);
    add_tagged_file(index, "source", "sbuf.c", 14210);
    add_tagged_file(index, "header", "mmap.h",  2890);
    add_tagged_file(index, "config", "settings.ini", 512);

    printf("AVL Multimap structure (keys=%lu, total_values=%lu, height=%d):\n",
           (unsigned long)mmap_key_count(index),
           (unsigned long)mmap_count(index),
           mmap_height(index));
    mmap_dump(index, stdout, print_tag, print_file);

    /* 1. Search a specific key and walk its doubly-linked value list */
    strcpy(lookup.name, "source");
    found_k = (tag_key *)mmap_find(index, &lookup);
    if (found_k != NULL) {
        printf("\nValues under key \"%s\" (count=%lu):\n",
               found_k->name, (unsigned long)mmap_child_count(found_k));
        for (v = (file_entry *)mmap_getfirstchild(found_k);
             v != NULL;
             v = (file_entry *)mmap_getnextchild(v)) {
            printf("  -> %s (%ld bytes)\n", v->filename, v->size);
        }
    }

    /* 2. Naturally sorted iteration: getfirst -> getfirstchild -> getnextchild -> getnext */
    printf("\nAll entries in naturally sorted key order:\n");
    for (k = (tag_key *)mmap_getfirst(index); k != NULL; k = (tag_key *)mmap_getnext(k)) {
        printf("  [%s]\n", k->name);
        for (v = (file_entry *)mmap_getfirstchild(k);
             v != NULL;
             v = (file_entry *)mmap_getnextchild(v)) {
            printf("    * %s (%ld bytes)\n", v->filename, v->size);
        }
    }

    /* 3. Erase the single value under "config" -> automatically removes "config" key from AVL */
    strcpy(lookup.name, "config");
    v = (file_entry *)mmap_find_first(index, &lookup);
    if (v != NULL) {
        mmap_erase_val(index, v);
    }

    /* 4. Erase middle value ("mmap.c") from "source" doubly-linked list */
    strcpy(lookup.name, "source");
    found_k = (tag_key *)mmap_find(index, &lookup);
    if (found_k != NULL) {
        v = (file_entry *)mmap_getfirstchild(found_k);
        while (v != NULL) {
            next_v = (file_entry *)mmap_getnextchild(v);
            if (strcmp(v->filename, "mmap.c") == 0) {
                mmap_erase_val(index, v);
            }
            v = next_v;
        }
    }

    printf("\nAfter deletions (keys=%lu, total_values=%lu, height=%d):\n",
           (unsigned long)mmap_key_count(index),
           (unsigned long)mmap_count(index),
           mmap_height(index));
    mmap_dump(index, stdout, print_tag, print_file);

    mmap_kill(index);	
}