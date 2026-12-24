#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_trie.c ../src/dgalloc.c ../src/trie.c ../src/dgfilemap.c \
    ../src/dgstr.c ../src/dgdatetime.c -lm -o ./sample_trie

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_trie sample_guids.txt
