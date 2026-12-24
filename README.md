# KoMemPool
very very simple c++ memory pool (header only, C++11)


### Usage ###

see sample directory

```cpp
KoMemPool<UserData, 1000> mem_pool;
if(!mem_pool.InitMemPool()) {
    // out of memory
}

{
    auto user_data = mem_pool.GetHandleFromMemPool(); // empty if out of memory

    //use user data

} // put back automatically
```

#### Why a handle? ####

`GetFromMemPool` returns a raw pointer, so you must call `PutBackMemPool` yourself, exactly once, on every path.
This is easy to get wrong :

- An early `return` or an exception skips `PutBackMemPool`, and the object leaks.
- Putting the same object back twice lets two users share it, and it is finally deleted twice.

A handle (`KoMemPool<T, N>::Handle`) prevents both. It is a `std::unique_ptr` that puts the object back
into the pool, instead of deleting it, when the handle is destroyed.
Use it like a pointer : `user_data->...`, `*user_data`, `if(user_data)`.

#### Keeping an object beyond the scope ####

A handle puts its object back at the end of the scope where it was declared. That is too early
when the object is still needed afterwards, for example when one function fills in a request and
stores it in a queue, and the request is processed later.

In that case, move the handle to a place that lives longer, such as a container, a class member or
a return value. Moving does not copy the object : it only hands over the responsibility for putting
it back. A handle cannot be copied, so there is always exactly one owner and the object is put back
exactly once.

In the example below, `in_use` plays the role of that queue :

```cpp
using Pool = KoMemPool<UserData, 1000>;

// The pool must be destroyed AFTER the handles, because a handle puts its object
// back into the pool when it is destroyed.
// C++ destroys variables in reverse order of declaration (same for class members) :
Pool mem_pool;                    // declared first  -> destroyed last
std::vector<Pool::Handle> in_use; // declared second -> destroyed first
// If these two lines are swapped, it still compiles, but the handles left in in_use
// would access a pool that is already destroyed.

{
    Pool::Handle user_data = mem_pool.GetHandleFromMemPool();

    //use user data

    in_use.push_back(std::move(user_data)); // in_use is the owner now, user_data is empty
} // user_data is destroyed, but nothing is put back : it no longer owns the object

//in_use[0] is still valid here

in_use.clear(); // the handle in in_use is destroyed : the object is put back here
```

#### Without a handle ####

You can also manage the object manually. Then calling `PutBackMemPool` is your responsibility :

```cpp
auto user_data = mem_pool.GetFromMemPool(); // nullptr if out of memory

//use user data

mem_pool.PutBackMemPool(user_data);
```

### Notes ###

- When the pool is empty, `GetFromMemPool` allocates `MAX_POOL_CNT / 2` (at least 1) more objects.
- The most recently returned object is reused first (LIFO).
- Objects are not reset when they are put back : a reused object keeps its old values.
- The pool must outlive its handles.
- The pool frees only the objects that are inside it. When using `GetFromMemPool`, put every object back before the pool is destroyed, or `delete` it yourself.
- Not thread safe.
- The pool can be neither copied nor moved.

### Build and test ###

```
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```
