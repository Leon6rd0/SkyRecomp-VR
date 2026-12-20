// Exercise the Android dispatch cache with synthetic functions and addresses.
#define SKYRECOMP_DISPATCH_TEST
#ifndef _WIN32
#define __stdcall
#endif
#include "../runtime/dispatch.c"
#include <assert.h>

static int unwind_count;
void rt_unwind_point(void) { unwind_count++; }
Cpu *kernel_current_cpu(void) { return NULL; }
const char *loader_symbol_at(uint64_t addr, uint64_t *offset) { return ""; }
void plat_print_backtrace(void) {}
void plat_fatal_notice(void) {}
unsigned short RtlCaptureStackBackTrace(unsigned long skip, unsigned long count, void **frames, unsigned long *hash) {
    return 0;
}

static void first(Cpu *c) { c->x[0] = 1; }
static void second(Cpu *c) { c->x[0] = 2; }
static void special(Cpu *c) { c->x[0] = 3; }

static void invoke(Cpu *c, uint64_t pc, uint64_t expected) {
    c->x[0] = 0;
    c->pc = pc;
    rt_dispatch(c);
    assert(c->x[0] == expected);
}

static void *run_guest(void *other) {
    KThread t = {0};
    t.cpu.thread = &t;
    dispatch_bind_thread(&t);
    assert(t.dispatch_cache && t.dispatch_cache != other);
    for (int i = 0; i < 1000; i++) {
        invoke(&t.cpu, tables[0].lo, 1);
        invoke(&t.cpu, tables[0].hi, 2);
    }
    return NULL;
}

int main(void) {
    uint64_t pcs[2] = {0x1000, 0x1004};
    while (dispatch_index(pcs[1]) != dispatch_index(pcs[0])) pcs[1] += 4;
    const GuestFn entries[] = {first, second};
    tables[0] = (FnTable){pcs, entries, 2, pcs[0], pcs[1]};
    KThread owner = {0};
    owner.cpu.thread = &owner;
    dispatch_bind_thread(&owner);
    pthread_t worker;
    assert(!pthread_create(&worker, NULL, run_guest, owner.dispatch_cache));
    for (int i = 0; i < 1000; i++) {
        invoke(&owner.cpu, pcs[1], 2);
        invoke(&owner.cpu, pcs[0], 1);
        invoke(&owner.cpu, pcs[0], 1);
    }
    assert(!pthread_join(worker, NULL));

    // Detached and copied contexts must ignore the owner's shortcut.
    Cpu copy = owner.cpu;
    struct DispatchSlot foreign[DCACHE] = {0};
    foreign[dispatch_index(pcs[0])] = (struct DispatchSlot){pcs[0], second};
    owner.dispatch_cache = foreign;
    invoke(&copy, pcs[0], 1);
    copy.thread = NULL;
    invoke(&copy, pcs[1], 2);
    owner.dispatch_cache = NULL;
    invoke(&owner.cpu, pcs[0], 1);

    const uint64_t host = hle_register("test", special);
    invoke(&copy, host, 3);
    invoke(&copy, host, 3);
    assert(unwind_count == 2);
    hle_override(0x2000, second, "test");
    invoke(&copy, 0x2000, 2);
    const uint64_t start = 0x100000;
    tables[4] = (FnTable){&start, entries, 1, start, start + 8, true};
    for (int i = 0; i < 2; i++) {
        copy.x[31] = 0;
        invoke(&copy, start + 4, 1);
        assert(copy.x[31] == start + 4);
    }
    return 0;
}
