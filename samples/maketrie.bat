@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_trie.c ../src/dgalloc.c ../src/trie.c ../src/dgfilemap.c ../src/dgstr.c ../src/dgdatetime.c -lm -o sample_trie.exe
