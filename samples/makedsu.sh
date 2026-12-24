#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dsu.c ../src/dgalloc.c ../src/dsu.c \
    ../src/dgdatetime.c -lm -o ./sample_dsu

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dsu
