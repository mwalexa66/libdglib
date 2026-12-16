gcc -std=c89 -Wall -O0 -g -I ../src stress_ini.c ../src/sbuf.c ../src/dom.c ../src/ini.c -o stress_ini
valgrind --leak-check=full --show-leak-kinds=all ./stress_ini