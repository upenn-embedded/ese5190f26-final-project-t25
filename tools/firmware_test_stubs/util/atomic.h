#define ATOMIC_RESTORESTATE 0
#define ATOMIC_BLOCK(mode) for (int test_atomic_once=1; test_atomic_once; test_atomic_once=0)
