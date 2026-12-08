/*
 * ret_overwrite.c (plain) - backward-edge hijack.
 * Uninstrumented input for guardcc.
 */
#include "../attack.h"
#include <string.h>

void win(void) {
    const char* message = "hijacked: win() runs\n";
    write(1, message, strlen(message));
    _exit(HIJACKED_STATUS);
}

__attribute__((noinline))
static void vulnerable(void* attacker_target) {
    char buffer[16];

    // saved return address sits just above the frame pointer
    char* frame_pointer = (char*)__builtin_frame_address(0);
    char* return_slot = frame_pointer + sizeof(void*);
    size_t overflow_size = (size_t)(return_slot - buffer) + sizeof(void*);

    // long copy that runs off the end of buffer into the return slot
    char payload[64];
    memset(payload, 0, sizeof(payload));
    memcpy(payload + (overflow_size - sizeof(void*)), &attacker_target, sizeof(void*));
    memcpy(buffer, payload, overflow_size);
}

int main(void) {
    void* target = attacker_lookup("win");
    vulnerable(target);

    return 0;
}
