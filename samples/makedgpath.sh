#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dgpath.c ../src/dgalloc.c ../src/dgpath.c \
    ../src/dgdatetime.c -lm -o ./sample_dgpath

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dgpath
