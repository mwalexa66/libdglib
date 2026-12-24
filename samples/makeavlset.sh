#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_avlset.c ../src/dgalloc.c ../src/avlset.c ../src/avl.c \
    ../src/dgdatetime.c -lm -o ./sample_avlset

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_avlset
