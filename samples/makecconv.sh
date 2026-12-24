#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_cconv.c ../src/dgalloc.c ../src/cconv.c ../src/sbuf.c \
    ../src/dgdatetime.c -lm -o ./sample_cconv

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_cconv
