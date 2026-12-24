#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_btree.c ../src/dgalloc.c ../src/btree.c ../src/dgfilemap.c \
    ../src/dgdatetime.c -lm -o ./sample_btree

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_btree
