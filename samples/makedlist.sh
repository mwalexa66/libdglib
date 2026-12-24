#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dlist.c ../src/dgalloc.c ../src/dlist.c ../src/dgfilemap.c \
    ../src/dgstr.c ../src/dgdatetime.c -lm -o ./sample_dlist

valgrind --leak-check=full --show-leak-kinds=all \
       --track-origins=yes --error-exitcode=1 \
         ./sample_dlist sample_guids.txt
