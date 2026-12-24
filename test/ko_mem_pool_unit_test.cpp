#include "ko_mem_pool.h"
#include <iostream>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>
#include <vector>

static int g_failed = 0;

#define CHECK(cond)                                                       \
    do {                                                                  \
        if(!(cond)) {                                                     \
            std::cerr << __FILE__ << ":" << __LINE__ << ": " #cond "\n";  \
            ++g_failed;                                                   \
        }                                                                 \
    } while(0)

// Counts live objects, and can simulate running out of memory.
struct Tracked {
    static int live;
    static int alloc_left; // negative : unlimited
    int value;

    Tracked() : value(0) { ++live; }
    ~Tracked() { --live; }

    static void* operator new(size_t size, const std::nothrow_t& tag) noexcept {
        if(alloc_left == 0) {
            return nullptr;
        }
        if(alloc_left > 0) {
            --alloc_left;
        }
        return ::operator new(size, tag);
    }
    static void operator delete(void* ptr) { ::operator delete(ptr); }
    static void operator delete(void* ptr, const std::nothrow_t&) noexcept {
        ::operator delete(ptr);
    }
};
int Tracked::live = 0;
int Tracked::alloc_left = -1;

typedef KoMemPool<Tracked, 4> Pool;

static_assert(!std::is_copy_constructible<Pool>::value, "must not be copyable");
static_assert(!std::is_copy_assignable<Pool>::value, "must not be copyable");
static_assert(!std::is_move_constructible<Pool>::value, "must not be movable");

static void TestInitFillsOnce() {
    Pool pool;
    CHECK(pool.GetSize() == 0);
    CHECK(pool.InitMemPool());
    CHECK(pool.GetSize() == 4);
    CHECK(pool.InitMemPool());
    CHECK(pool.GetSize() == 4);
}

static void TestLifoReuseKeepsValue() {
    Pool pool;
    CHECK(pool.InitMemPool());
    std::vector<Tracked*> used;
    for(int i = 0; i < 4; i++) {
        used.push_back(pool.GetFromMemPool());
        used.back()->value = i;
    }
    CHECK(pool.GetSize() == 0);
    for(size_t i = 0; i < used.size(); i++) {
        pool.PutBackMemPool(used[i]);
    }
    // the last one put back comes out first
    for(int i = 3; i >= 0; i--) {
        Tracked* data = pool.GetFromMemPool();
        CHECK(data == used[i]);
        CHECK(data->value == i);
    }
    CHECK(pool.GetSize() == 0);
    for(size_t i = 0; i < used.size(); i++) {
        pool.PutBackMemPool(used[i]);
    }
}

static void TestGrowWhenEmpty() {
    Pool pool; // not initialized : grows on demand
    Tracked* data = pool.GetFromMemPool();
    CHECK(data != nullptr);
    CHECK(pool.GetSize() == 1);
    pool.PutBackMemPool(data);
    CHECK(pool.GetSize() == 2);
}

static void TestPoolOfOneGrows() {
    KoMemPool<Tracked, 1> pool;
    CHECK(pool.InitMemPool());
    Tracked* first = pool.GetFromMemPool();
    Tracked* second = pool.GetFromMemPool();
    CHECK(first != nullptr);
    CHECK(second != nullptr);
    CHECK(first != second);
    CHECK(pool.GetSize() == 0);
    pool.PutBackMemPool(first);
    pool.PutBackMemPool(second);
}

static void TestPutBackNullIsIgnored() {
    Pool pool;
    pool.PutBackMemPool(nullptr);
    CHECK(pool.GetSize() == 0);
}

static void TestOutOfMemory() {
    KoMemPool<Tracked, 10> pool;
    Tracked::alloc_left = 0;
    CHECK(pool.GetFromMemPool() == nullptr);
    CHECK(!pool.InitMemPool());

    // growing is only partially possible : what was allocated is still usable
    Tracked::alloc_left = 2;
    Tracked* data = pool.GetFromMemPool();
    CHECK(data != nullptr);
    CHECK(pool.GetSize() == 1);
    pool.PutBackMemPool(data);

    CHECK(!pool.InitMemPool());
    Tracked::alloc_left = -1;
    CHECK(pool.InitMemPool());
    CHECK(pool.GetSize() == 10);
}

static void TestHandlePutsBack() {
    Pool pool;
    CHECK(pool.InitMemPool());
    Tracked* raw = nullptr;
    {
        Pool::Handle handle = pool.GetHandleFromMemPool();
        CHECK(handle != nullptr);
        handle->value = 7;
        raw = handle.get();
        CHECK(pool.GetSize() == 3);
    }
    CHECK(pool.GetSize() == 4);
    Pool::Handle again = pool.GetHandleFromMemPool();
    CHECK(again.get() == raw);
    CHECK(again->value == 7);
    again.reset(); // early put back
    CHECK(pool.GetSize() == 4);
}

static void TestHandlePutsBackOnException() {
    Pool pool;
    CHECK(pool.InitMemPool());
    try {
        Pool::Handle handle = pool.GetHandleFromMemPool();
        throw std::runtime_error("test");
    } catch(const std::runtime_error&) {
    }
    CHECK(pool.GetSize() == 4);
}

static void TestHandleMoveAndRelease() {
    Pool pool;
    CHECK(pool.InitMemPool());
    {
        std::vector<Pool::Handle> handles;
        Pool::Handle first = pool.GetHandleFromMemPool();
        handles.push_back(std::move(first));
        handles.push_back(pool.GetHandleFromMemPool());
        CHECK(first == nullptr);
        CHECK(pool.GetSize() == 2);
    }
    CHECK(pool.GetSize() == 4); // each object was put back exactly once

    // release() goes back to manual management
    Tracked* data = pool.GetHandleFromMemPool().release();
    CHECK(pool.GetSize() == 3);
    pool.PutBackMemPool(data);
    CHECK(pool.GetSize() == 4);
}

static void TestHandleEmpty() {
    Pool pool;
    Tracked::alloc_left = 0;
    {
        Pool::Handle handle = pool.GetHandleFromMemPool();
        CHECK(handle == nullptr);
    }
    Tracked::alloc_left = -1;
    CHECK(pool.GetSize() == 0);
    Pool::Handle unbound; // no pool : behaves like a plain unique_ptr
    unbound.reset(new (std::nothrow) Tracked());
}

int main() {
    void (*tests[])() = {
        TestInitFillsOnce,  TestLifoReuseKeepsValue,  TestGrowWhenEmpty,
        TestPoolOfOneGrows, TestPutBackNullIsIgnored, TestOutOfMemory,
        TestHandlePutsBack, TestHandlePutsBackOnException,
        TestHandleMoveAndRelease, TestHandleEmpty,
    };
    for(auto test : tests) {
        test();
        CHECK(Tracked::live == 0); // every pool must free its objects
    }
    if(g_failed == 0) {
        std::cout << "all tests passed\n";
    }
    return g_failed == 0 ? 0 : 1;
}
