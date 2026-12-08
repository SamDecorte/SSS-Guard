/*
 * multi_tu_b.c - second half of the multi_tu test.
 *
 * square() is defined in multi_tu_a.c but its address is only taken here,
 * so guardcc must look across files to register it. negate() is address-taken inside
 * multi_tu_a.c itself, so that file registers it.
 */
#include <stdio.h>

int square(int x);
int (*get_negate(void))(int);

int main(void)
{
    int (*fp)(int) = &square;
    printf("%d\n", fp(7));

    printf("%d\n", get_negate()(7));

    return 0;
}
