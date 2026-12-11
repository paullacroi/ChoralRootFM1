/* SPDX-License-Identifier: GPL-3.0-only */
/* macOS's <os/lock.h> for the host tests on Linux (.github/workflows/tests.yml: the cc wrapper puts this directory on
 * -isystem). The tests and the emulator's firmware build (tools/emu/emu_hal_fw.h) lock with os_unfair_lock between
 * threads (the audio thread, core 1's), so this is a real lock: a spin on a byte with the compiler's atomics (no C11
 * syntax: some tests build -std=c99 -pedantic), yielding while it waits. macOS's lends the holder the waiter's
 * priority; the tests do not depend on that. tools/emu/wasm/compat/os/lock.h is the wasm build's, single-threaded. */
#ifndef CI_LINUX_OS_LOCK_H
#define CI_LINUX_OS_LOCK_H

#include <sched.h>

typedef struct {
    unsigned char held;
} os_unfair_lock;
typedef os_unfair_lock *os_unfair_lock_t;

#define OS_UNFAIR_LOCK_INIT ((os_unfair_lock){0})

static inline void os_unfair_lock_lock(os_unfair_lock *l)
{
    while (__atomic_test_and_set(&l->held, __ATOMIC_ACQUIRE))
        sched_yield();
}

static inline _Bool os_unfair_lock_trylock(os_unfair_lock *l)
{
    return !__atomic_test_and_set(&l->held, __ATOMIC_ACQUIRE);
}

static inline void os_unfair_lock_unlock(os_unfair_lock *l)
{
    __atomic_clear(&l->held, __ATOMIC_RELEASE);
}

#endif
