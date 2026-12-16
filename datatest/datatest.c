/* --- The following code comes from C:\lcc\lib64\wizard\textmode.tpl. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "config.h"

static int list_test_enabled = 1;


/* Consumes remaining characters on the current input line up to '\n' or EOF */
void clear_input_line(void)
{
    int ch;

    while ((ch = getchar()) != '\n' && ch != EOF) {
        /* Discard leftover characters */
    }
}

/* Displays a prompt and pauses until the user presses Enter */
void pause_console(const char *prompt)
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

	/* free list */
	list_kill(l,list_freenode);



}


int main(int argc,char *argv[])
{

	if (list_test_enabled)
		list_test(argc,argv);

	return 0;
}
