#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_rbtree.c ../src/dgalloc.c ../src/rbtree.c ../src/dggetline.c \
    ../src/sbuf.c ../src/dgstr.c ../src/dgdatetime.c -lm -o ./sample_rbtree

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_rbtree sample_guids.txt
