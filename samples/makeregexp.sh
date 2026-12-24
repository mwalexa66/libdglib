#!/bin/sh
gcc -ansi -pedantic -Wall -Wextra -Werror -g3 -O0 \
    -I../src sample_regexp.c ../src/dgalloc.c ../src/regexp.c ../src/queue.c \
    ../src/dgdatetime.c -lm -o ./sample_regexp

valgrind --leak-check=full --show-leak-kinds=all \
         --track-origins=yes --error-exitcode=1 \
         ./sample_regexp

# To compare against system PCRE2 using the exact same source file:
# gcc -O2 -DUSE_SYSTEM_PCRE2 -I../src sample_regexp.c ../src/queue.c \
#     ../src/dgdatetime.c -lpcre2-8 -lm -o ./sample_regexp_pcre2
# ./sample_regexp_pcre2
