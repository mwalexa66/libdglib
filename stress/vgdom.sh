gcc -g -O0 -Wall -Wextra -I../src dom_stress.c ../src/dom.c -o dom_stress
valgrind --leak-check=full --show-leak-kinds=all ./dom_stress