/*
 * multi_tu_a.c - first half of the multi_tu test (see multi_tu_b.c).
 */

// Only ever called through a pointer, and only from multi_tu_b.c.
int square(int x)
{
    return x * x;
}

static int negate(int x)
{
    return -x;
}

// Hands out a pointer to a static function of this file.
int (*get_negate(void))(int)
{
    return negate;
}
