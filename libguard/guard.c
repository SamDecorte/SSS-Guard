/*
 * guard.c - Guard runtime library.
 *
 * Every function below is a stub. Implement them in Part 1.
 */
#define _GNU_SOURCE
#include "guard.h"

#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>

#include <dlfcn.h>
#include <link.h>
#include <pthread.h>
#include <sys/mman.h>
#include <unistd.h>


extern char __executable_start;
extern char _etext;

static const unsigned int SLOT_SIZE_BYTES = 16;
static char *bitmap = NULL;

static unsigned int is_sealed = 0;

// Variables for 1.3
#define SHADOW_STACK_ENTRIES 65536 // Room for 512KB

// Part 3: one shadow stack per thread, freed when the thread exits
static __thread void **shadow_stack_start = NULL;
static __thread void **shadow_stack_end = NULL;
static __thread void **shadow_stack_top = NULL;

static pthread_key_t shadow_stack_key;
static pthread_once_t shadow_stack_key_once = PTHREAD_ONCE_INIT;


__attribute__((constructor(101))) static void guard_init(void)
{
    // You can use this function to initialize the libguard library before any other code runs.

    // Make the bitmap for all valid call targets.
    size_t number_of_bits = (&_etext - &__executable_start) / SLOT_SIZE_BYTES;
    // 8 bits per byte. Round up to the nearest byte.
    size_t size = (number_of_bits + 7) / 8;
    bitmap = mmap(NULL, size, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
}

void guard_register(void *fn)
{
    // Set the bit for fn in the bitmap.

    if (is_sealed) {
        // Give this abort a better error message than just "segmentation fault".
        guard_abort("failed to register function: guard is sealed");
    }

    size_t offset = (char *)fn - &__executable_start;
    // Set its corresponding bit
    size_t corresponding_bit = offset / SLOT_SIZE_BYTES;   // 16 byte slots; one bit in the bitmap corresponds with a 16-byte region
    size_t corresponding_byte = corresponding_bit / 8;
    bitmap[corresponding_byte] |= 1 << (corresponding_bit % 8);
}


// Part 3: functions in shared libraries are valid targets too. At seal time
// every loaded object is walked: library functions go into a hash set, and
// the executable's PLT stubs (the address of a library function in a non-PIE
// program) go into the bitmap.
static uintptr_t *lib_set = NULL;
static size_t lib_set_size = 0; // power of two, at most half full
static size_t lib_set_used = 0;

static size_t lib_set_slot(uintptr_t addr)
{
    return ((addr >> 4) * 0x9E3779B97F4A7C15ull) & (lib_set_size - 1);
}

static void lib_set_insert(uintptr_t addr)
{
    size_t i = lib_set_slot(addr);
    while (lib_set[i] != 0 && lib_set[i] != addr) {
        i = (i + 1) & (lib_set_size - 1);
    }
    if (lib_set[i] == 0) {
        if (2 * (lib_set_used + 1) > lib_set_size) {
            guard_abort("library function table is full");
        }
        lib_set[i] = addr;
        lib_set_used++;
    }
}

static int lib_set_contains(uintptr_t addr)
{
    if (lib_set == NULL || addr == 0) {
        return 0;
    }
    size_t i = lib_set_slot(addr);
    while (lib_set[i] != 0) {
        if (lib_set[i] == addr) {
            return 1;
        }
        i = (i + 1) & (lib_set_size - 1);
    }
    return 0;
}

// Number of dynamic symbols, from a DT_GNU_HASH table (glibc's default).
static size_t gnu_hash_symbol_count(const uint32_t *table)
{
    uint32_t nbuckets = table[0];
    uint32_t symoffset = table[1];
    uint32_t bloom_size = table[2];
    const uint32_t *buckets = (const uint32_t *)((const ElfW(Addr) *)&table[4] + bloom_size);
    const uint32_t *chain = buckets + nbuckets;

    uint32_t last = 0;
    for (uint32_t b = 0; b < nbuckets; b++) {
        if (buckets[b] > last) {
            last = buckets[b];
        }
    }
    if (last < symoffset) {
        return symoffset;
    }
    while ((chain[last - symoffset] & 1) == 0) {
        last++;
    }
    return last + 1;
}

static int contains_executable(const struct dl_phdr_info *info)
{
    uintptr_t exe = (uintptr_t)&__executable_start;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        const ElfW(Phdr) *ph = &info->dlpi_phdr[i];
        uintptr_t start = info->dlpi_addr + ph->p_vaddr;
        if (ph->p_type == PT_LOAD && exe >= start && exe < start + ph->p_memsz) {
            return 1;
        }
    }
    return 0;
}

struct lib_walk {
    int insert;   // 0: only count, 1: fill the tables
    size_t count;
};

static int walk_object(struct dl_phdr_info *info, size_t size, void *data)
{
    (void)size;
    struct lib_walk *walk = data;

    const ElfW(Dyn) *dyn = NULL;
    for (int i = 0; i < info->dlpi_phnum; i++) {
        if (info->dlpi_phdr[i].p_type == PT_DYNAMIC) {
            dyn = (const ElfW(Dyn) *)(info->dlpi_addr + info->dlpi_phdr[i].p_vaddr);
        }
    }
    if (dyn == NULL) {
        return 0;
    }

    const ElfW(Sym) *symtab = NULL;
    const char *strtab = NULL;
    const uint32_t *hash = NULL;
    const uint32_t *gnu_hash = NULL;
    for (; dyn->d_tag != DT_NULL; dyn++) {
        uintptr_t ptr = dyn->d_un.d_ptr;
        if (ptr < info->dlpi_addr) {
            ptr += info->dlpi_addr; // not relocated by the loader (vdso)
        }
        switch (dyn->d_tag) {
        case DT_SYMTAB:   symtab = (const ElfW(Sym) *)ptr; break;
        case DT_STRTAB:   strtab = (const char *)ptr; break;
        case DT_HASH:     hash = (const uint32_t *)ptr; break;
        case DT_GNU_HASH: gnu_hash = (const uint32_t *)ptr; break;
        default: break;
        }
    }
    if (symtab == NULL || strtab == NULL || (hash == NULL && gnu_hash == NULL)) {
        return 0;
    }
    size_t nsyms = hash != NULL ? hash[1] : gnu_hash_symbol_count(gnu_hash);
    int is_executable = contains_executable(info);

    for (size_t i = 0; i < nsyms; i++) {
        const ElfW(Sym) *sym = &symtab[i];
        int type = ELF64_ST_TYPE(sym->st_info);
        if ((type != STT_FUNC && type != STT_GNU_IFUNC) || sym->st_value == 0) {
            continue;
        }
        uintptr_t addr = info->dlpi_addr + sym->st_value;

        if (is_executable) {
            // Only PLT stubs; the executable's own functions are registered
            // by the instrumentation when their address is taken.
            if (walk->insert && sym->st_shndx == SHN_UNDEF
                && addr >= (uintptr_t)&__executable_start && addr < (uintptr_t)&_etext) {
                guard_register((void *)addr);
            }
            continue;
        }
        if (sym->st_shndx == SHN_UNDEF) {
            continue;
        }
        if (type == STT_GNU_IFUNC) {
            // The symbol is a resolver; the function is what it resolved to
            addr = (uintptr_t)dlsym(RTLD_DEFAULT, strtab + sym->st_name);
            if (addr == 0) {
                continue;
            }
        }
        walk->count++;
        if (walk->insert) {
            lib_set_insert(addr);
        }
    }
    return 0;
}

static void register_library_functions(void)
{
    struct lib_walk walk = { .insert = 0, .count = 0 };
    dl_iterate_phdr(walk_object, &walk);

    lib_set_size = 16;
    while (lib_set_size < 2 * walk.count) {
        lib_set_size *= 2;
    }
    lib_set = mmap(NULL, lib_set_size * sizeof *lib_set, PROT_READ | PROT_WRITE,
                   MAP_PRIVATE | MAP_ANONYMOUS, -1, 0);
    if (lib_set == MAP_FAILED) {
        guard_abort("failed to allocate the library function table");
    }

    walk.insert = 1;
    dl_iterate_phdr(walk_object, &walk);
}

void guard_seal(void)
{
    if (is_sealed) {
        return;
    }
    register_library_functions();
    if (mprotect(lib_set, lib_set_size * sizeof *lib_set, PROT_READ) != 0) {
        guard_abort("failed to mprotect the library function table");
    }

    // mprotect the bitmap read-only.
    size_t number_of_bits = (&_etext - &__executable_start) / SLOT_SIZE_BYTES;
    // 8 bits per byte. Round up to the nearest byte.
    size_t size = (number_of_bits + 7) / 8;
    int result = mprotect(bitmap, size, PROT_READ);
    if (result != 0) {
        guard_abort("failed to mprotect the bitmap");
    }

    is_sealed = 1;
}

int guard_is_valid(const void *addr)
{
    // Returning non-zero means OK
    // O(1) bitmap lookup.

    // Check: outside of text segment? Then it can only be a library function.
    if (((char *)addr < &__executable_start) || ((char *)addr >= &_etext)) {
        return lib_set_contains((uintptr_t)addr);
    }

    // Check: has a hit?
    size_t offset = (char *)addr - &__executable_start;
    size_t corresponding_bit = offset / SLOT_SIZE_BYTES;
    size_t corresponding_byte = corresponding_bit / 8;

    size_t bit_at_position = bitmap[corresponding_byte] & (1 << (corresponding_bit % 8));

    if (bit_at_position == 0) {
        return 0;
    }

    // Check: address inside a function, but not at the start?
    if (offset % SLOT_SIZE_BYTES != 0) {
        return 0;
    }

    return 1;
}

_Noreturn void guard_abort(const char *reason)
{
    fprintf(stderr, "guard: %s\n", reason);
    //free(bitmap);
    abort();
}

_Noreturn void guard_violation(const char *what, const void *addr,
                               const char *file, int line)
{
    fprintf(stderr, "guard: %s violation at %s:%d (target %p)\n", what, file, line, addr);
    //free(bitmap);
    abort();
}

static size_t shadow_stack_page_size(void)
{
    long page_size = sysconf(_SC_PAGESIZE);
    if (page_size <= 0) {
        guard_abort("failed to get the page size");
    }
    return (size_t)page_size;
}

static size_t shadow_stack_mapping_size(void)
{
    return 2 * shadow_stack_page_size() + SHADOW_STACK_ENTRIES * sizeof(void *);
}

// Called by pthread when a thread exits, with the address of its mapping.
static void shadow_stack_free(void *memory)
{
    if (munmap(memory, shadow_stack_mapping_size()) != 0) {
        guard_abort("failed to free the shadow stack");
    }
    shadow_stack_start = NULL;
    shadow_stack_end = NULL;
    shadow_stack_top = NULL;
}

static void shadow_stack_make_key(void)
{
    if (pthread_key_create(&shadow_stack_key, shadow_stack_free) != 0) {
        guard_abort("failed to create the shadow stack key");
    }
}

static void shadow_stack_init(void)
{
    size_t page_size = shadow_stack_page_size(); // Usually 4 KB
    size_t stack_size = SHADOW_STACK_ENTRIES * sizeof(void *);
    size_t total_size = shadow_stack_mapping_size();

    char *memory = mmap(NULL, total_size, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); // Reserve one extra page before and after it + everything starts with no access
    if (memory == MAP_FAILED) {
        guard_abort("failed to allocate the shadow stack");
    }

    char *usable_part = memory + page_size;
    int result = mprotect(usable_part, stack_size, PROT_READ | PROT_WRITE); // Only make the middle readable and writable
    if (result != 0) {
        guard_abort("failed to mprotect the shadow stack");
    }
    // Now there are 2 guard pages in place (before and after) that causes a crash if anything runs past the ends

    shadow_stack_start = (void **)usable_part;
    shadow_stack_end = shadow_stack_start + SHADOW_STACK_ENTRIES;
    shadow_stack_top = shadow_stack_start;

    // Free this thread's stack when it exits (the OS frees the main thread's)
    if (pthread_once(&shadow_stack_key_once, shadow_stack_make_key) != 0) {
        guard_abort("failed to create the shadow stack key");
    }
    if (pthread_setspecific(shadow_stack_key, memory) != 0) {
        guard_abort("failed to register the shadow stack for cleanup");
    }
}

void guard_ss_push(void *ret)
{
    if (shadow_stack_start == NULL) {
        shadow_stack_init();
    }

    if (shadow_stack_top == shadow_stack_end) {
        guard_abort("shadow stack overflow");
    }

    *shadow_stack_top = ret;
    shadow_stack_top++;
}


void guard_ss_check_pop(void *ret, const char *file, int line)
{
    if (shadow_stack_top == shadow_stack_start) { // Handles an empty stack
        guard_abort("shadow stack underflow");
    }

    shadow_stack_top--;

    if (*shadow_stack_top != ret) { // compare saved copy with real return address
        guard_violation("return address", ret, file, line);
    }
}


// Part 3: setjmp/longjmp. Remember the shadow stack depth at each setjmp
// (per jmp_buf, per thread) and go back to it at longjmp.
#define SETJMP_SLOTS 32

static __thread struct {
    void *env;
    size_t depth;
} setjmp_table[SETJMP_SLOTS];

static size_t shadow_stack_depth(void)
{
    return shadow_stack_start == NULL ? 0 : (size_t)(shadow_stack_top - shadow_stack_start);
}

void *guard_setjmp_mark(void *env)
{
    size_t depth = shadow_stack_depth();
    size_t free_slot = SETJMP_SLOTS;

    for (size_t i = 0; i < SETJMP_SLOTS; i++) {
        // Drop the old entry for this env, and entries of frames that returned
        if (setjmp_table[i].env == env || setjmp_table[i].depth > depth) {
            setjmp_table[i].env = NULL;
        }
        if (setjmp_table[i].env == NULL && free_slot == SETJMP_SLOTS) {
            free_slot = i;
        }
    }
    if (free_slot == SETJMP_SLOTS) {
        guard_abort("too many active setjmp buffers");
    }

    setjmp_table[free_slot].env = env;
    setjmp_table[free_slot].depth = depth;
    return env;
}

void *guard_longjmp_restore(void *env, const char *file, int line)
{
    for (size_t i = 0; i < SETJMP_SLOTS; i++) {
        if (setjmp_table[i].env == env) {
            // longjmp may only unwind, never jump into a frame that returned
            if (setjmp_table[i].depth > shadow_stack_depth()) {
                break;
            }
            if (shadow_stack_start != NULL) {
                shadow_stack_top = shadow_stack_start + setjmp_table[i].depth;
            }
            return env;
        }
    }
    guard_violation("longjmp", env, file, line);
}
