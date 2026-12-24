#ifndef KO_MEM_POOL_H
#define KO_MEM_POOL_H

#include <cstddef>
#include <memory>
#include <new>
#include <utility>
#include <vector>

////////////////////////////////////////////////////////////////////////////////
// A very simple object pool.
//
// - The most recently returned object is handed out first (LIFO), because it is
//   the most likely one to still be in the CPU cache.
// - Objects are NOT reset when they are put back : a reused object still holds
//   the values of its previous usage.
// - Prefer GetHandleFromMemPool() : the object goes back to the pool by itself
//   when the handle is destroyed.
// - The pool must be destroyed AFTER its handles, because a handle puts its
//   object back into the pool when it is destroyed. C++ destroys variables and
//   class members in reverse order of declaration, so declare the pool BEFORE
//   the handles and the containers that hold them :
//       Pool pool;                    // declared first  -> destroyed last
//       std::vector<Pool::Handle> v;  // declared second -> destroyed first
//   The opposite order also compiles, but the handles left in 'v' would then
//   access a pool that is already destroyed.
// - The pool owns only the objects that are currently inside it. An object
//   taken with GetFromMemPool() belongs to the caller until it is put back;
//   if it is never put back, the caller must 'delete' it.
// - Not thread safe. Guard it with a lock when sharing it between threads.
template <typename T, size_t MAX_POOL_CNT>
class KoMemPool {
    static_assert(MAX_POOL_CNT > 0, "MAX_POOL_CNT must be greater than 0");

    public:
        // Deleter of Handle : puts the object back instead of deleting it.
        class PutBackDeleter {
            public:
                PutBackDeleter() = default;
                explicit PutBackDeleter(KoMemPool* pool) : pool_(pool) {}
                void operator()(T* data) const noexcept {
                    if(pool_ != nullptr) {
                        pool_->PutBackMemPool(data);
                    } else {
                        delete data;
                    }
                }
            private:
                KoMemPool* pool_ = nullptr;
        };
        using Handle = std::unique_ptr<T, PutBackDeleter>;
        //---------------------
        KoMemPool() = default;
        ~KoMemPool() = default;
        // Not copyable (it owns its objects) and not movable (handles point to it).
        KoMemPool(const KoMemPool&) = delete;
        KoMemPool& operator=(const KoMemPool&) = delete;
        //---------------------
        // Number of objects currently available in the pool.
        size_t GetSize() const {
            return mem_pool_.size();
        }
        //---------------------
        // Fills the pool up to MAX_POOL_CNT objects.
        // Returns false if memory is exhausted; calling it again resumes filling.
        bool InitMemPool() {
            while(mem_pool_.size() < MAX_POOL_CNT) {
                if(!AddNewObject()) {
                    return false;
                }
            }
            return true;
        }
        //---------------------
        // Takes an object out of the pool, growing the pool when it is empty.
        // Returns nullptr only if not even one object could be allocated.
        T* GetFromMemPool() {
            if(mem_pool_.empty()) {
                Grow();
            }
            if(mem_pool_.empty()) {
                return nullptr;
            }
            T* data = mem_pool_.back().release();
            mem_pool_.pop_back();
            return data;
        }
        //---------------------
        // Same as GetFromMemPool(), but the object is put back automatically when
        // the handle is destroyed. The handle is empty if allocation failed.
        // Do not pass handle.get() to PutBackMemPool().
        Handle GetHandleFromMemPool() {
            return Handle(GetFromMemPool(), PutBackDeleter(this));
        }
        //---------------------
        // Returns an object to the pool. 'data' must come from GetFromMemPool()
        // and must not be used, deleted or put back again afterwards.
        // nullptr is ignored.
        void PutBackMemPool(T* data) noexcept {
            if(data == nullptr) {
                return;
            }
            std::unique_ptr<T> owned(data);
            try {
                mem_pool_.push_back(std::move(owned));
            } catch(...) {
                // The list could not grow : 'owned' deletes the object instead.
            }
        }
    protected:
        //---------------------
        void ClearAllocMem() {
            mem_pool_.clear();
        }
    private:
        // At least 1, because MAX_POOL_CNT / 2 is 0 when MAX_POOL_CNT is 1.
        static constexpr size_t kGrowCnt = MAX_POOL_CNT > 1 ? MAX_POOL_CNT / 2 : 1;
        //---------------------
        bool AddNewObject() {
            std::unique_ptr<T> data(new (std::nothrow) T());
            if(!data) {
                return false;
            }
            mem_pool_.push_back(std::move(data));
            return true;
        }
        //---------------------
        void Grow() {
            for(size_t i = 0; i < kGrowCnt; i++) {
                if(!AddNewObject()) {
                    return;
                }
            }
        }
    private:
        std::vector<std::unique_ptr<T>> mem_pool_;
};

#endif // KO_MEM_POOL_H
