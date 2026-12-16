gcc -ansi -pedantic -Wall -Wextra -Werror -DEXPORT= -I ../src sample_dlist.c ../lib/libdglib_static.a -lm -o sample_dlist.exe
sample_dlist.exe sample_guids.txt