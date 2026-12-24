#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_dom.c ../src/dgalloc.c ../src/dom.c ../src/dgfilemap.c \
    ../src/dgstr.c ../src/dgdatetime.c -lm -o ./sample_dom

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_dom sample_guids.txt
