/*
 * fork_icall.c (plain) - indirect calls must still work after a fork.
 * Uninstrumented input for guardcc.
 */
#include <unistd.h>

static int add(int a, int b) {
    return a + b;
}

int main(void)
{
    fork();

    // Should not error, in the parent nor in the child
    int (*fp)(int, int) = &add;
    fp(2, 3);

    return 0;
}
