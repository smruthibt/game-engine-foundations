#pragma once

#include <cstddef>
#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace engine {

// Alignment helpers; alignment must be a power of two.
inline bool IsPowerOfTwo(std::size_t n) { return n != 0 && (n & (n - 1)) == 0; }

inline std::uintptr_t AlignUp(std::uintptr_t address, std::size_t alignment) {
    const std::uintptr_t offset = address & static_cast<std::uintptr_t>(alignment - 1);
    return offset == 0 ? address : address + (alignment - offset);
}

inline bool IsAligned(const void *p, std::size_t alignment) {
    return (reinterpret_cast<std::uintptr_t>(p) & static_cast<std::uintptr_t>(alignment - 1)) == 0;
}

// Usage counters for a pool.
struct PoolStats {
    std::size_t capacity = 0;
    std::size_t inUse = 0;
    std::size_t peak = 0;
    std::size_t refused = 0;
    std::size_t slotSize = 0;
    std::size_t stride = 0;
    std::size_t bytes = 0;

    double Usage() const { return capacity ? static_cast<double>(inUse) / static_cast<double>(capacity) : 0.0; }
};

// Fixed-size slot pool with an intrusive free list; not thread-safe.
class PoolAllocator {
public:
    // Slots are rounded up to hold a pointer and to the alignment.
    PoolAllocator(std::size_t slotSize, std::size_t slotCount, std::size_t alignment = alignof(std::max_align_t));
    ~PoolAllocator();
    PoolAllocator(const PoolAllocator &) = delete;
    PoolAllocator &operator=(const PoolAllocator &) = delete;

    // Returns a free slot, or nullptr when full.
    void *Allocate();
    // Foreign pointers and double frees are ignored and counted.
    void Free(void *slot);

    bool Owns(const void *p) const;
    std::size_t IndexOf(const void *p) const;
    void *At(std::size_t index) const;
    bool IsUsed(std::size_t index) const { return index < used.size() && used[index]; }

    std::size_t Capacity() const { return count; }
    std::size_t InUse() const { return inUse; }
    std::size_t Available() const { return count - inUse; }
    std::size_t BadFrees() const { return badFrees; }
    PoolStats Stats() const;

private:
    struct FreeSlot {
        FreeSlot *next;
    };

    unsigned char *raw = nullptr;
    unsigned char *base = nullptr;
    std::size_t requested = 0;
    std::size_t stride = 0;
    std::size_t alignment = 0;
    std::size_t count = 0;
    FreeSlot *freeList = nullptr;
    std::vector<bool> used;  // Detects double frees and enumerates live slots.
    std::size_t inUse = 0;
    std::size_t peak = 0;
    std::size_t refused = 0;
    std::size_t badFrees = 0;
};

template <class T>
// Typed pool: constructs objects in place and destroys survivors on teardown.
class ObjectPool {
public:
    explicit ObjectPool(std::size_t capacity) : pool(sizeof(T), capacity, alignof(T)) {}
    ~ObjectPool() {
        for (std::size_t i = 0; i < pool.Capacity(); ++i) {
            if (pool.IsUsed(i)) Destroy(static_cast<T *>(pool.At(i)));
        }
    }
    ObjectPool(const ObjectPool &) = delete;
    ObjectPool &operator=(const ObjectPool &) = delete;

    template <class... Args>
    // Returns nullptr when the pool is full.
    T *Create(Args &&...args) {
        void *slot = pool.Allocate();
        if (!slot) return nullptr;
        try {
            return new (slot) T(std::forward<Args>(args)...);
        } catch (...) {
            pool.Free(slot);
            throw;
        }
    }

    // Returns false for objects this pool did not create.
    bool Destroy(T *object) {
        if (!object || !pool.Owns(object) || !pool.IsUsed(pool.IndexOf(object))) return false;
        object->~T();
        pool.Free(object);
        return true;
    }

    bool Owns(const T *object) const { return object && pool.Owns(object); }

    template <class F>
    void ForEach(F &&fn) {
        for (std::size_t i = 0; i < pool.Capacity(); ++i) {
            if (pool.IsUsed(i)) fn(*static_cast<T *>(pool.At(i)));
        }
    }

    std::size_t Capacity() const { return pool.Capacity(); }
    std::size_t InUse() const { return pool.InUse(); }
    std::size_t Available() const { return pool.Available(); }
    PoolStats Stats() const { return pool.Stats(); }

private:
    PoolAllocator pool;
};

template <class T>
// Allocates from a pool, the heap, or a pool with heap overflow.
class ObjectAllocator {
public:
    struct Deleter {
        ObjectAllocator *owner = nullptr;
        void operator()(T *object) const {
            if (owner) owner->Destroy(object);
            else delete object;
        }
    };
    using Ptr = std::unique_ptr<T, Deleter>;

    ObjectAllocator() = default;
    ObjectAllocator(const ObjectAllocator &) = delete;
    ObjectAllocator &operator=(const ObjectAllocator &) = delete;

    // Switches to a pool; fails while pooled objects are alive. 0 reverts to the heap.
    bool UsePool(std::size_t capacity, bool overflowToHeap = true) {
        if (pool && pool->InUse() > 0) return false;
        pool.reset(capacity > 0 ? new ObjectPool<T>(capacity) : nullptr);
        overflow = overflowToHeap;
        return true;
    }
    bool Pooled() const { return pool != nullptr; }
    bool Overflows() const { return overflow; }

    template <class... Args>
    T *Create(Args &&...args) {
        if (pool) {
            if (T *object = pool->Create(std::forward<Args>(args)...)) return object;
            if (!overflow) return nullptr;
            ++overflowed;
        }
        T *object = new T(std::forward<Args>(args)...);
        ++heapLive;
        ++heapTotal;
        return object;
    }

    template <class... Args>
    Ptr Make(Args &&...args) {
        return Ptr(Create(std::forward<Args>(args)...), Deleter{this});
    }

    void Destroy(T *object) {
        if (!object) return;
        if (pool && pool->Destroy(object)) return;
        delete object;
        if (heapLive > 0) --heapLive;
    }

    // Whether another object can be created right now.
    bool HasRoom() const { return !pool || pool->Available() > 0 || overflow; }

    PoolStats Stats() const { return pool ? pool->Stats() : PoolStats{}; }
    std::size_t HeapLive() const { return heapLive; }
    std::size_t HeapTotal() const { return heapTotal; }
    std::size_t Overflowed() const { return overflowed; }

private:
    std::unique_ptr<ObjectPool<T>> pool;
    bool overflow = true;
    std::size_t heapLive = 0;
    std::size_t heapTotal = 0;
    std::size_t overflowed = 0;
};

// Named pool statistics for HUDs and logs.
struct PoolReport {
    std::string name;
    PoolStats stats;
    std::size_t heapLive = 0;
};

// Reports for every reserved TypePool.
std::vector<PoolReport> PoolReports();
void RegisterPoolReport(std::string name, std::function<PoolReport()> report);

template <class T>
// Process-wide, thread-safe pool for one component type; falls back to the heap.
class TypePool {
public:
    static TypePool &Instance() {
        static TypePool *instance = new TypePool;  // Intentionally leaked so late frees stay valid.
        return *instance;
    }

    bool Reserve(std::size_t capacity) {
        std::lock_guard<std::mutex> lock(mutex);
        if (pool && pool->InUse() > 0) return false;
        pool.reset(capacity > 0 ? new PoolAllocator(sizeof(T), capacity, alignof(T)) : nullptr);
        if (!registered) {
            registered = true;
            RegisterPoolReport(T::TYPE, [this] { return Report(); });
        }
        return true;
    }

    void *Allocate(std::size_t bytes) {
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (pool && bytes == sizeof(T)) {
                if (void *slot = pool->Allocate()) return slot;
            }
            ++heapLive;
        }
        return ::operator new(bytes);
    }

    void Free(void *p) {
        if (!p) return;
        {
            std::lock_guard<std::mutex> lock(mutex);
            if (pool && pool->Owns(p)) {
                pool->Free(p);
                return;
            }
            if (heapLive > 0) --heapLive;
        }
        ::operator delete(p);
    }

    PoolReport Report() const {
        std::lock_guard<std::mutex> lock(mutex);
        return PoolReport{T::TYPE, pool ? pool->Stats() : PoolStats{}, heapLive};
    }

private:
    TypePool() = default;
    mutable std::mutex mutex;
    std::unique_ptr<PoolAllocator> pool;
    std::size_t heapLive = 0;
    bool registered = false;
};

template <class T>
// Reserves a pool for component type T; fails while pooled objects are alive.
bool ReservePool(std::size_t capacity) {
    return TypePool<T>::Instance().Reserve(capacity);
}

template <class T>
PoolReport PoolReportOf() {
    return TypePool<T>::Instance().Report();
}

} // namespace engine
