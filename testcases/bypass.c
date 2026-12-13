#include "../libguard/guard.h"
#include "attack.h"
#include <string.h>

void win(void) {
    const char* message = "hijacked: win() runs\n";
    write(1, message, strlen(message));
    _exit(HIJACKED_STATUS);
}

struct Person {
    char name[16];
    int is_admin;
};

static int set_name(struct Person *p, char *name) {
    GUARD_ENTER();

    // Set the name
    strcpy(p->name, name);

    GUARD_RETURN(0);
}

int main(void) {
    GUARD_ENTER();

    guard_register(set_name);
    guard_register(win);
    guard_seal();

    struct Person p = { .name = "Alice", .is_admin = 0 };

    GUARD_ICALL(&set_name)(&p, "Bob            :)");

    if (p.is_admin) {
        GUARD_ICALL(&win)();
    }

    GUARD_RETURN(0);
}