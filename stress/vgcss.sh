gcc -std=c89 -Wall -O0 -g -I ../src stress_css.c ../src/sbuf.c ../src/dom.c ../src/css.c -o stress_css
valgrind --leak-check=full --show-leak-kinds=all ./stress_css
