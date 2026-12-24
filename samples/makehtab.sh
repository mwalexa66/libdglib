#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I ../src sample_htab.c ../src/dgalloc.c ../src/htab.c ../src/dgfilemap.c \
    ../src/dgstr.c ../src/dgdatetime.c -lm -o sample_htab

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_htab sample_guids.txt