#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_mpool.c ../src/dgalloc.c ../src/mpool.c ../src/avl.c \
    ../src/dgstr.c ../src/dgdatetime.c -lm -o ./sample_mpool

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_mpool
