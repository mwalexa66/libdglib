#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_kdtree.c ../src/dgalloc.c ../src/kdtree.c \
    ../src/dgdatetime.c -lm -o ./sample_kdtree

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_kdtree
