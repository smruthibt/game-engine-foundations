#include "engine/Memory.hpp"

#include <algorithm>
#include <stdexcept>

namespace engine {

PoolAllocator::PoolAllocator(std::size_t slotSize, std::size_t slotCount, std::size_t align)
    : requested(slotSize), alignment(align), count(slotCount), used(slotCount, false) {
    if (!IsPowerOfTwo(alignment)) throw std::invalid_argument("PoolAllocator: alignment must be a power of two");
    // Each slot holds a free-list link and keeps the next slot aligned.
    stride = static_cast<std::size_t>(AlignUp(std::max(slotSize, sizeof(FreeSlot)), alignment));
    if (count == 0) return;

    // One allocation, with slack to align the first slot.
    raw = new unsigned char[stride * count + alignment - 1];
    base = reinterpret_cast<unsigned char *>(AlignUp(reinterpret_cast<std::uintptr_t>(raw), alignment));

    // Link slots in address order.
    for (std::size_t i = count; i-- > 0;) {
        FreeSlot *slot = reinterpret_cast<FreeSlot *>(base + i * stride);
        slot->next = freeList;
        freeList = slot;
    }
}

PoolAllocator::~PoolAllocator() { delete[] raw; }

void *PoolAllocator::Allocate() {
    if (!freeList) {
        ++refused;
        return nullptr;
    }
    FreeSlot *slot = freeList;
    freeList = slot->next;
    used[IndexOf(slot)] = true;
    peak = std::max(peak, ++inUse);
    return slot;
}

void PoolAllocator::Free(void *p) {
    if (!p) return;
    const std::size_t index = IndexOf(p);
    if (index >= count || !used[index]) {
        ++badFrees;  // Foreign pointer or double free.
        return;
    }
    used[index] = false;
    --inUse;
    FreeSlot *slot = static_cast<FreeSlot *>(p);
    slot->next = freeList;
    freeList = slot;
}

bool PoolAllocator::Owns(const void *p) const { return IndexOf(p) < count; }

std::size_t PoolAllocator::IndexOf(const void *p) const {
    const auto *bytes = static_cast<const unsigned char *>(p);
    if (!base || bytes < base || bytes >= base + stride * count) return count;
    const std::size_t offset = static_cast<std::size_t>(bytes - base);
    return offset % stride == 0 ? offset / stride : count;
}

void *PoolAllocator::At(std::size_t index) const { return index < count ? base + index * stride : nullptr; }

PoolStats PoolAllocator::Stats() const {
    PoolStats s;
    s.capacity = count;
    s.inUse = inUse;
    s.peak = peak;
    s.refused = refused;
    s.slotSize = requested;
    s.stride = stride;
    s.bytes = count ? stride * count + alignment - 1 : 0;
    return s;
}

namespace {
struct Registry {
    std::mutex mutex;
    std::vector<std::pair<std::string, std::function<PoolReport()>>> reports;
};
Registry &TheRegistry() {
    static Registry *registry = new Registry;  // Intentionally leaked, like the pools it lists.
    return *registry;
}
} // namespace

void RegisterPoolReport(std::string name, std::function<PoolReport()> report) {
    Registry &r = TheRegistry();
    std::lock_guard<std::mutex> lock(r.mutex);
    r.reports.emplace_back(std::move(name), std::move(report));
}

std::vector<PoolReport> PoolReports() {
    std::vector<std::function<PoolReport()>> calls;
    {
        Registry &r = TheRegistry();
        std::lock_guard<std::mutex> lock(r.mutex);
        for (const auto &entry : r.reports) calls.push_back(entry.second);
    }
    std::vector<PoolReport> out;
    // Called outside the registry lock.
    for (const auto &call : calls) out.push_back(call());
    std::sort(out.begin(), out.end(), [](const PoolReport &a, const PoolReport &b) { return a.name < b.name; });
    return out;
}

} // namespace engine
