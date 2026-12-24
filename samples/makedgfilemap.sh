#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dgfilemap.c ../src/dgalloc.c ../src/dgfilemap.c \
    ../src/dgdatetime.c -lm -o ./sample_dgfilemap

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dgfilemap
