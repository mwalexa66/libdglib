@echo off
gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -g3 -O0 -I../src sample_rbtree.c ../src/rbtree.c ../src/dggetline.c ../src/sbuf.c ../src/dgstr.c ../src/dgdatetime.c -lm -o sample_rbtree.exe
