/*
 * fptr_midfunc.c (plain) - redirect a pointer into the middle of a
 * registered function. Uninstrumented input for guardcc.
 */
#include <stdio.h>

static int long_function(int a, int b) {
    int c = a + b;
    int d = a * c;
    int e = d ^ a;

    return e;
}

int main(void)
{
    size_t addr = (size_t)(&long_function);
    addr += 16;
    int (*fp)(int, int) = (int (*)(int, int))(addr);
    fp(2, 3);

    return 0;
}
