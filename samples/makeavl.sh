#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_avl.c ../src/dgalloc.c ../src/avl.c ../src/dgfilemap.c \
    ../src/dgstr.c ../src/dgdatetime.c -lm -o ./sample_avl

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_avl sample_guids.txt
