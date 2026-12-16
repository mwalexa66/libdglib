#include "config.h"
#include "getopt.h"
#include "domtest.h"
#include "jsontest.h"
/* run this program using the console pauser or add your own getch, system("pause") or input loop */
int queue_test_enabled=0;
int stack_test_enabled=0;
int list_test_enabled=0;
int dlist_test_enabled=0;
int hash_test_enabled=0;
int rbuf_test_enabled=0;
int rbtree_test_enabled=0;
int heap_test_enabled=0;
int pool_test_enabled=0;
int sbuf_test_enabled=0;
int dom_test_enabled=0;
int json_test_enabled=0;
int xml_test_enabled=0;
int ini_test_enabled=0;
int mmap_test_enabled=0;
int avl_test_enabled=0;
int digraph_test_enabled=0;
int css_test_enabled=0;
int netrc_test_enabled=0;
int regex_test_enabled=0;
int http_test_enabled=0;
int squid_test_enabled=0;
int cconv_test_enabled=0;
int bitset_test_enabled=0;
int html_test_enabled=0;
int array_test_enabled=0;
int lru_test_enabled=0;
int trie_test_enabled=0;
int arena_test_enabled=0;
#define OPTEND -1

int stack_enabled = 0;
option opts[]=
{
	{"help",no_argument,0,'h',"Display help"},
	{"stack",no_argument,@stack_enabled,'k',"Test stack structure"},
	{"queue",no_argument,0,'q',"Test queue structure"},
	{"list",no_argument,0,'l',"Test single list structure"},
	{"dlist",no_argument,0,'d',"Test double list structure"},
	{"hash",no_argument,0,'t',"Test hash table structure"},
	{"rbuf",no_argument,0,'r',"Test ring buffer structure"},
	{"rbtree",no_argument,0,'b',"Test red black tree structure"},
	{"heap",no_argument,0,'p',"Test heap structure"},
	{"pool",no_argument,0,'o',"Test memory pool structure"},
	{"sbuf",no_argument,0,'f',"Test string buffer structure"},
	{"dom",no_argument,0,'m',"Test dom structure"},
	{"json",no_argument,0,'j',"Test json parser"},
	{"xml",no_argument,0,'x',"Test xml parser"},
	{"ini",no_argument,0,'i',"Test ini parser"},
	{"mmap",no_argument,0,'M',"Test AVL map structure"},
	{"avl",no_argument,0,'A',"Test AVL tree structure"},
	{"digraph",no_argument,0,'g',"Test digraph structure"},
	{"css",no_argument,0,'c',"Test CSS stylesheet  parser"},
	{"netrc",no_argument,0,'R',"Test netrc parser"},
	{"regexp",no_argument,0,'X',"Test regular expression parser"},
	{"apache",no_argument,0,'e',"Test Apache conf DOM/SAX parser"},
	{"squid",no_argument,0,'Q',"Test Squid conf DOM/SAX parser"},
	{"cconv",no_argument,0,'C',"Test character conversion routines"},
	{"bitset",no_argument,0,'T',"Test dynamic bitset structure"},
	{"html",no_argument,0,'H',"Test HTML stream parser"},
	{"array",no_argument,0,'y',"Test dynamic array structure"},
	{"lru",no_argument,0,'L',"Test LRU cache data structure"},
	{"trie",no_argument,0,'1',"Test trie (radix tree) data structure"},
	{"arena",no_argument,0,'2',"Test arena data structure"},
	{ NULL,0,0,0,NULL}
};

static const char *shortopts ="hkqldtrbpofmjxiMAgcXeQCTHyLT12";

static void print_parameters(option *options, const char *header)
{
	int idx=0;
	char shortpart[8],longpart[80],argsuffix[8],leftcol[80];
	if (header)
		printf("%s\n",header);
	while (options[idx].name!=NULL)
	{
			if (options[idx].has_arg==required_argument) 
				strcpy(argsuffix," <arg>");
			else if (options[idx].has_arg==optional_argument)
				strcpy(argsuffix,"[=arg]");
			else
				*argsuffix='\0';
   		
			// 0 and 1 are boolean values
    	if (options[idx].val != 0 && options[idx].val != 1) 
    		sprintf(shortpart,"-%c, ",(char)options[idx].val);
    	else
      	strcpy(shortpart,"    ");
      	
      sprintf(longpart,"--%s%s",options[idx].name, argsuffix);
    	sprintf(leftcol,"%s%-24s",shortpart,longpart);
			printf("%s %s\n",leftcol, options[idx].desc );
			idx++;
	}
}

static void usage(void)
{
	printf("Usage: datatest.exe -options\nType datatest --help for options list\n");
}
 
/* Consumes remaining characters on the current input line up to '\n' or EOF */
static void clear_input_line(void)
{
    int ch;

    while ((ch = getchar()) != '\n' && ch != EOF) {
        /* Discard leftover characters */
    }
}

/* Displays a prompt and pauses until the user presses Enter */
static void pause_console(const char *prompt)
{
    if (prompt != NULL) {
        printf("%s", prompt);
    } else {
        printf("Press Enter to continue...");
    }

    /* Ensure the prompt appears immediately even without a trailing '\n' */
    fflush(stdout);

    clear_input_line();
}

/* queue test */
static void queue_test(int argc, char *argv[])
{
	/* a queue of integers */
	int *i,k;
	char *str;
	queue_node *node;
	queue *q = queue_init();
	if (!q)
		return;
	printf("\n=================\nqueue init\n");
	
	queue_clear(q,queue_freenode);
	printf("que clear\n");
	
	i=queue_newnode(sizeof(int));
	*i=22;
	queue_push(q,i);
	
	i=queue_newnode(sizeof(int));
	*i=26;
 
 	queue_push(q,i);
	i=queue_newnode(sizeof(int));
	*i=28;
	queue_push(q,i);
	
	
	/* walk the queue and pop every element, totally clearing the queue */
	node=q->top;
	for (i=queue_popfirst(q); i; i=queue_popnext(q))
	{
	
		printf("popped %d\n",*i);
		queue_freenode(i);
	}
	
	queue_kill(q,queue_freenode);
	printf("queue kill\n");
	
	
	/* queue command line parameters - don't store a pointer to current command line argument
	   directly intrusive allocate it, copy the value and push it to the queue */
	q = queue_init();
	if (q)
	{
		for (k=0; k<argc; k++)
		{
			str = queue_newnode(strlen(argv[k]));
			strcpy(str,argv[k]);
			queue_push(q,str);
		}
		
		printf("Walk the queue\n");	
		for (str=queue_first(q); str; str=queue_next(str))
			printf("%s\n",str);
			
		printf("Pop command line arguments\n");	
		for (str=queue_popfirst(q); str; str=queue_popnext(q))
			printf("%s\n",str);
		{
			queue_freenode(str);
		}
		
		queue_kill(q,queue_freenode);
	}
	
	
}

/* stack test */
static void stack_test(int argc, char *argv[])
{
	/* a queue of integers */
	int *i,k;
	char *str;
	stack_node *node;
	stack *q = stack_init();
	if (!q)
		return;
	printf("\n=================\nstack init\n");
	
	stack_clear(q,stack_freenode);
	printf("Stack clear\n");
	
	i=stack_newnode(sizeof(int));
	*i=22;
	stack_push(q,i);
	
	i=stack_newnode(sizeof(int));
	*i=26;
 
 	stack_push(q,i);
	i=stack_newnode(sizeof(int));
	*i=28;
	stack_push(q,i);
	
	
	/* pop every element out of the stack */
	
	i = (int *)stack_popfirst(q);
	while (i!=NULL)
	{
		printf("popped %d\n",*i);
		stack_freenode(i);
		i=stack_popnext(q);
	}
	
	stack_kill(q,stack_freenode);
	printf("stack kill\n");
	
	
	/* stack command line parameters */
	q = stack_init();
	if (q)
	{
		for (k=0; k<argc; k++)
		{
			str = stack_newnode(strlen(argv[k])+1);
			strcpy(str,argv[k]);
			stack_push(q,str);
		}
		
		printf("Walk the stack\n");	
		for (str=stack_first(q); str; str=stack_next(str))
			printf("%s\n",str);
			
		printf("Pop command line arguments\n");	
		for (str=stack_popfirst(q); str!=NULL; str=stack_popnext(q))
		{
			printf("%s\n",str);
			stack_freenode(str);
		}
		
		stack_kill(q,stack_freenode);
	}
	
	
}

/* 
 * comparators and allocators for data structures
 */
int intcmp(void *p1, void *p2)
{
	return *((int *)p1)-*((int *)p2);
}
int desccmp(void *p1, void *p2)
{
	return *((int *)p2)-*((int *)p1);
}

/******************************************************************************
 * Single linked list test
 *****************************************************************************/
static void list_test(int argc,char *argv[])
{
	list *l = list_init();
	int *pdata, i;
	fprintf(stderr,"==========================================\nSingle list test\n");

	for (i=0; i<10; i++) {
		pdata = list_newnode(sizeof(int));
		*pdata=i;
		list_push_back(l,pdata);
	}


	for (pdata=list_first(l); pdata; pdata=list_next(pdata))
		printf("Element %d\n", *pdata);

	pause_console(NULL);
	list_clear(l,list_freenode);
	for (i=0; i<10; i++) {
		pdata = list_newnode(sizeof(int));
		*pdata=i;
		list_push_front(l,pdata);
	}


	for (pdata=list_first(l); pdata; pdata=list_next(pdata))
		printf("Element %d\n", *pdata);
	pause_console(NULL);
	
	/* pop first element */
	pdata=list_pop_front(l);
	printf("Popped element %d\n",*pdata);
	list_freenode(pdata);
	
	/* pop last element */
	pdata=list_pop_back(l);
	printf("Popped element %d\n",*pdata);
	list_freenode(pdata);
	pause_console(NULL);
	
	
	/* sort list */
	list_sort(l,intcmp);
	printf("Sort list using mergesort\n");
	for (pdata=list_first(l); pdata; pdata=list_next(pdata))
		printf("Element %d\n", *pdata);
	pause_console(NULL);

	/* free list */
	list_kill(l,list_freenode);



}

/******************************************************************************
 * Double linked list test
 *****************************************************************************/
static void dlist_test(int argc,char *argv[])
{
	dlist *l = dlist_init();
	int *pdata, i;
	fprintf(stderr,"==========================================\nDouble list test\n");
	
	for (i=0; i<10; i++) {
		pdata = dlist_newnode(sizeof(int));
		*pdata=i;
		dlist_push_back(l,pdata);
	}

	/* walking forward */
	for (pdata=dlist_first(l); pdata; pdata=dlist_next(pdata))
		printf("Element %d\n", *pdata);
	pause_console(NULL);

	/* walking backward */
	for (pdata=dlist_last(l); pdata; pdata=dlist_prev(pdata))
		printf("Element %d\n", *pdata);
	pause_console(NULL);
	
	printf("Sorting list in descending order\n");
	dlist_sort(l,desccmp);
	/* walking forward again */
	for (pdata=dlist_first(l); pdata; pdata=dlist_next(pdata))
		printf("Element %d\n", *pdata);
	pause_console(NULL);
	

	dlist_kill(l,dlist_freenode);

}

/* hash table test */
static void hash_test(int argc, char *argv[])
{
	htab *t;
    ssize_t it;
    int v1 = 100;
    int v2 = 200;
    int v3 = 300;
    int v2_updated = 250;
    void *old_val = NULL;
    int *found;
		fprintf(stderr,"==========================================\nHash table test\n");

    /* uses default hash_pjw64 and strcmp */
    t = htab_init(0, NULL, NULL);
    if (t == NULL) {
        return;
    }

    htab_insert(t, (void *)"alpha", &v1, NULL);
    htab_insert(t, (void *)"beta",  &v2, NULL);
    htab_insert(t, (void *)"gamma", &v3, NULL);

    /* update existing key and inspect displaced value */
    if (htab_insert(t, (void *)"beta", &v2_updated, &old_val) == 1) {
        printf("Replaced beta: %d -> %d\n", *(int *)old_val, v2_updated);
    }

    found = (int *)htab_search(t, "gamma");
    if (found != NULL) {
        printf("gamma = %d\n", *found);
    }

    /* iterate over all occupied buckets */
    for (it = htab_first(t); it >= 0; it = htab_next(t, it)) {
        printf("  [%ld] %s => %d\n",
               (long)it,
               (char *)htab_bucket_key(t, it),
               *(int *)htab_bucket_val(t, it));
    }

    htab_delete(t, "alpha", NULL);
    printf("Size after delete: %lu (cap=%lu)\n",
           (unsigned long)htab_size(t),
           (unsigned long)htab_capacity(t));

    /* clear all buckets and reuse table as empty container */
    htab_clear(t, NULL, NULL);
    printf("Size after clear: %lu (cap=%lu)\n",
           (unsigned long)htab_size(t),
           (unsigned long)htab_capacity(t));

    htab_kill(t, NULL, NULL);
    pause_console(NULL);
}

/* ring buffer test */
static void rbuf_test(int argc,char *argv[])
{
	rbuf *rb;
    int val;
    int i;
    size_t j;
		fprintf(stderr,"==========================================\nCircular (ring) buffer test\n");

    /* 4-slot buffer of ints */
    rb = rbuf_init(8, sizeof(int));
    if (rb == NULL) {
        return;
    }

    /* 1. Strict FIFO mode: rejects pushes once full */
    for (i = 10; i <= 90; i += 10) {
        if (rbuf_push(rb, &i) != 0) {
            printf("Buffer full, rejected %d\n", i);
        }
    }

    while (!rbuf_is_empty(rb)) {
        rbuf_pop(rb, &val);
        printf("Popped: %d\n", val); /* 10, 20, 30, 40 */
    }

    /* 2. Rolling window mode: keeps the latest 4 values */
    for (i = 1; i <= 6; i++) {
        rbuf_push_overwrite(rb, &i);
    }

    printf("Last 4 items (oldest -> newest): ");
    for (j = 0; j < rbuf_size(rb); j++) {
        printf("%d ", *(int *)rbuf_at(rb, j)); /* 3 4 5 6 */
    }
    printf("\n");

    rbuf_kill(rb);
    pause_console(NULL);
}

typedef struct task {
    int priority;
    const char *name;
} task;

/* Min-heap comparator: lowest priority number pops first */
static int cmp_task_min(const void *a, const void *b)
{
    const task *ta = (const task *)a;
    const task *tb = (const task *)b;
    return (ta->priority > tb->priority) - (ta->priority < tb->priority);
}

static void print_task(FILE *fp, const void *data)
{
    const task *t = (const task *)data;
    fprintf(fp, "[p=%d] %s", t->priority, t->name);
}

/*
 * heap (priority queue) test
 */
void heap_test(int argc, char *argv[])
{
heap *pq;
    task *t1;
    task *t2;
    task *t3;
    task *t4;
    task *top;
		
		fprintf(stderr,"==========================================\nHeap structure test\n");

    pq = heap_init(0, cmp_task_min);
    if (pq == NULL) {
        return;
    }

    t1 = (task *)heap_newnode(sizeof(task));
    t1->priority = 40;
    t1->name = "background_sync";

    t2 = (task *)heap_newnode(sizeof(task));
    t2->priority = 10;
    t2->name = "flush_disk";

    t3 = (task *)heap_newnode(sizeof(task));
    t3->priority = 25;
    t3->name = "parse_packet";

    t4 = (task *)heap_newnode(sizeof(task));
    t4->priority = 50;
    t4->name = "cleanup_logs";

    heap_push(pq, t1);
    heap_push(pq, t2);
    heap_push(pq, t3);
    heap_push(pq, t4);

    printf("Initial heap (size=%lu):\n", (unsigned long)heap_size(pq));
    heap_dump(pq, stdout, print_task);

    /* Promote cleanup_logs in-place from p=50 to p=5 */
    t4->priority = 5;
    heap_update(pq, t4);

    printf("\nAfter promoting cleanup_logs to p=5:\n");
    heap_dump(pq, stdout, print_task);

    /* Unlink parse_packet directly in O(log n) */
    if (heap_remove(pq, t3) != NULL) {
        printf("\nRemoved directly: %s\n", t3->name);
        heap_freenode(t3);
    }

    printf("\nPopping remaining tasks in priority order:\n");
    while (!heap_is_empty(pq)) {
        top = (task *)heap_pop(pq);
        printf("  popped -> [p=%d] %s\n", top->priority, top->name);
        heap_freenode(top);
    }

    heap_kill(pq, NULL);	
}



/* string buffer test */
static void sbuf_test(int argc, char *argv[])
{
	sbuf *cfg_line;
    sbuf *key;
    sbuf *val;
    sbuf *csv_line;
    sbuf *field;
    sbuf *tok_buf;
    char *tok;
    char *ext;
    size_t cursor;
    size_t col;
		fprintf(stderr,"==========================================\nString buffer test\n");

    /* 1. Config line parsing (comments, key=value, strrchr/strstr) */
    cfg_line = sbuf_from_cstr("  max_connections = 1024  ");
    key = sbuf_init(0);
    val = sbuf_init(0);

    sbuf_trim(cfg_line);
    if (!sbuf_starts_with(cfg_line, "#") && sbuf_split_kv(cfg_line, '=', key, val) == 0) {
        printf("Config -> key: \"%s\", val: \"%s\"\n", sbuf_cstr(key), sbuf_cstr(val));
    }

    /* 2. CSV parsing with empty column preservation ("101,alice,,admin") */
    csv_line = sbuf_from_cstr("101,alice,,admin");
    field = sbuf_init(0);
    cursor = 0;
    col = 0;

    printf("CSV columns:\n");
    while (sbuf_next_field(csv_line, ',', &cursor, field) == 1) {
        printf("  col[%lu] = \"%s\"\n", (unsigned long)col++, sbuf_cstr(field));
    }

    /* 3. Reentrant in-place sbuf_strtok (zero allocations) */
    tok_buf = sbuf_from_cstr("  server  listen   8080 ; ");
    cursor = 0;
    printf("Tokens:");
    while ((tok = sbuf_strtok(tok_buf, " \t;", &cursor)) != NULL) {
        printf(" [%s]", tok);
    }
    printf("\n");

    /* 4. sbuf_strrchr and sbuf_strstr */
    sbuf_clear(cfg_line);
    sbuf_append_cstr(cfg_line, "/var/log/app/archive.tar.gz");
    ext = sbuf_strrchr(cfg_line, '.');
    if (ext != NULL && sbuf_strstr(cfg_line, "archive") != NULL) {
        printf("Matched archive extension: %s\n", ext);
    }

    sbuf_kill(cfg_line);
    sbuf_kill(key);
    sbuf_kill(val);
    sbuf_kill(csv_line);
    sbuf_kill(field);
    sbuf_kill(tok_buf);
    sbuf_pool_shutdown();
}
/*********************************************************************
 * entry point
 *********************************************************************/
int main(int argc, char *argv[]) {
	int c;
	//*/
	if (argc<2)
	{
		usage();
		return 0;
	}
	//*/
	
	/* parse command line options */
	while (OPTEND != (c=getopt_long(argc,argv,shortopts,opts,NULL)))
	{
		switch (c)
		{
			case 'h':
				print_parameters(opts,"Options");
				return 0;
			case 'k':
				stack_test_enabled=1;
				break;
			case 'q':
				queue_test_enabled=1;
				break;
			case 'l':
				list_test_enabled=1;
				break;
			case 'd':
				dlist_test_enabled=1;
				break;
			case 't':
				hash_test_enabled=1;
				break;
			case 'r':
				rbuf_test_enabled=1;
				break;
			case 'b':
				rbtree_test_enabled=1;
				break;
			case 'p':
				heap_test_enabled=1;
				break;
			case 'o':
				pool_test_enabled=1;
				break;
			case 'f':
				sbuf_test_enabled=1;
				break;
			case 'm':
				dom_test_enabled=1;
				break;
			case 'j':
				json_test_enabled=1;
				break;
			case 'x':
				xml_test_enabled=1;
				break;
			case 'i':
				ini_test_enabled=1;
				break;
			case 'M':
				mmap_test_enabled=1;
				break;
			case 'A':
				avl_test_enabled=1;
				break;
			case 'g':
				digraph_test_enabled=1;
				break;
			case 'c':
				css_test_enabled=1;
				break;
			case 'R':
				netrc_test_enabled=1;
				break;
			case 'X':
				regex_test_enabled=1;
				break;
			case 'e':
				http_test_enabled=1;
				break;
			case 'Q':
				squid_test_enabled=1;
				break;
			case 'C':
				cconv_test_enabled=1;
				break;
			case 'T':
				bitset_test_enabled=1;
				break;
			case 'H':
				html_test_enabled=1;
				break;
			case 'y':
				array_test_enabled=1;
				break;
			case 'L':
				lru_test_enabled=1;
				break;
			case '1':
				trie_test_enabled=1;
				break;
			case '2':
				arena_test_enabled=1;
				break;
		}
	}	
	if (queue_test_enabled)
		queue_test(argc,argv);
	if (stack_test_enabled)
		stack_test(argc,argv);
	if (list_test_enabled)
		list_test(argc,argv);
	if (dlist_test_enabled)
		dlist_test(argc,argv);
	if (rbuf_test_enabled)
		rbuf_test(argc,argv);
	if (hash_test_enabled)
		hash_test(argc,argv);
	if (rbtree_test_enabled)
		rb_test(argc,argv);
	if (heap_test_enabled)
		heap_test(argc,argv);
	if (pool_test_enabled)
		pool_test(argc,argv);
	if (sbuf_test_enabled)
		sbuf_test(argc,argv);
	if (dom_test_enabled)
		dom_test(argc,argv);
	if (xml_test_enabled)
		xml_test();
	if (ini_test_enabled)
		ini_test(argc,argv);
	if (mmap_test_enabled)
		mmap_test(argc,argv);
	if (avl_test_enabled)
		avl_test(argc,argv);
	if (digraph_test_enabled)
		digraph_test();
	if (css_test_enabled)
		css_test();
	if (netrc_test_enabled)
		netrc_test();
	if (regex_test_enabled)
		regex_test();
	if (http_test_enabled)
		http_test();
	if (squid_test_enabled)
		squid_conf_test();
	if (cconv_test_enabled)
		cconv_test();
	if (bitset_test_enabled)
		do_bitset_test();
	if (html_test_enabled)
		html_test();
	if (array_test_enabled)
		array_test();
	if (lru_test_enabled)
		lru_test();
	if (arena_test_enabled)
		arena_test();
	
	return 0;
}