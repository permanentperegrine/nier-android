// A sorted map from addresses to small values, for the lookups of nvn_dedup.cpp: filled with a thousand or two entries per
// submit, searched by neighbourhood (the entry at or after an address, the one before it), then emptied at once. The keys
// lie together, 64 to a block, under one array of the blocks' first keys: a search reads three or four cache lines where a
// std::map's tree walk missed the cache at each of its ~11 levels (~6% of the replay thread in the Thor's log 19). A
// value stays where it is until clear(), also when its entry is erased.
#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <memory>
#include <type_traits>
#include <vector>

namespace nx::nvn::replay {

template <typename V>
class AddressMap {
    static_assert(std::is_trivially_copyable_v<V> && std::is_trivially_destructible_v<V>);  // clear() destroys nothing
    static constexpr uint32_t kKeys = 64, kValues = 512;  // per block, per chunk of values

public:
    using Key = const uint8_t*;
    struct Place {  // of an entry, good until the map changes; end(): block == the number of blocks
        size_t block = 0;
        uint32_t at = 0;
        bool operator==(const Place&) const = default;
    };

    bool empty() const { return first_.empty(); }
    Place begin() const { return {}; }
    Place end() const { return {first_.size(), 0}; }
    Key key(Place p) const { return blocks_[p.block]->keys[p.at]; }
    V& value(Place p) const { return *blocks_[p.block]->values[p.at]; }
    Place prev(Place p) const {  // not of begin()
        return p.at ? Place{p.block, p.at - 1} : Place{p.block - 1, blocks_[p.block - 1]->count - 1};
    }

    // The first entry whose key is not below `k`.
    Place lower_bound(Key k) const {
        if (empty()) return end();
        const size_t b = block_of(k);
        const uint32_t at = position(*blocks_[b], k);
        return at < blocks_[b]->count ? Place{b, at} : Place{b + 1, 0};
    }
    V* find(Key k) const {
        if (empty()) return nullptr;
        const Block& b = *blocks_[block_of(k)];
        const uint32_t at = position(b, k);
        return at < b.count && b.keys[at] == k ? b.values[at] : nullptr;
    }

    // k's value from now on.
    V* put(Key k, const V& v) {
        if (empty()) first_.push_back(k), blocks_.push_back(new_block());
        size_t b = block_of(k);
        Block* block = blocks_[b];
        uint32_t at = position(*block, k);
        if (at < block->count && block->keys[at] == k) return &(*block->values[at] = v);
        if (block->count == kKeys) {
            // At its end a full block is left full: addresses often come in rising order.
            const uint32_t keep = at == kKeys ? kKeys : kKeys / 2;
            Block* right = new_block();
            right->count = kKeys - keep;
            std::memcpy(right->keys, block->keys + keep, right->count * sizeof(Key));
            std::memcpy(right->values, block->values + keep, right->count * sizeof(V*));
            block->count = keep;
            first_.insert(first_.begin() + ptrdiff_t(b) + 1, right->count ? right->keys[0] : k);
            blocks_.insert(blocks_.begin() + ptrdiff_t(b) + 1, right);
            if (at >= keep) at -= keep, b++, block = right;
        }
        std::memmove(block->keys + at + 1, block->keys + at, (block->count - at) * sizeof(Key));
        std::memmove(block->values + at + 1, block->values + at, (block->count - at) * sizeof(V*));
        block->keys[at] = k, block->values[at] = new_value(v), block->count++;
        if (at == 0) first_[b] = k;
        return block->values[at];
    }

    // The entry after the erased one.
    Place erase(Place p) {
        Block& b = *blocks_[p.block];
        b.count--;
        std::memmove(b.keys + p.at, b.keys + p.at + 1, (b.count - p.at) * sizeof(Key));
        std::memmove(b.values + p.at, b.values + p.at + 1, (b.count - p.at) * sizeof(V*));
        if (!b.count) {
            first_.erase(first_.begin() + ptrdiff_t(p.block)), blocks_.erase(blocks_.begin() + ptrdiff_t(p.block));
            return {p.block, 0};
        }
        if (!p.at) first_[p.block] = b.keys[0];
        return p.at < b.count ? p : Place{p.block + 1, 0};
    }
    void erase(Key k) {
        if (const Place p = lower_bound(k); p != end() && key(p) == k) erase(p);
    }

    void clear() { first_.clear(), blocks_.clear(), blocks_used_ = values_used_ = 0; }  // the memory is kept

private:
    struct Block {
        uint32_t count = 0;
        Key keys[kKeys];
        V* values[kKeys];
    };

    size_t block_of(Key k) const {  // the last block that begins at or before k, else the first
        size_t lo = 0, n = first_.size();
        while (n > 1) {
            const size_t half = n / 2;
            lo += uintptr_t(first_[lo + half]) <= uintptr_t(k) ? half : 0;
            n -= half;
        }
        return lo;
    }
    static uint32_t position(const Block& b, Key k) {  // of the first key not below k; its count if there is none
        uint32_t lo = 0, n = b.count;
        while (n) {
            const uint32_t half = n / 2;
            const bool right = uintptr_t(b.keys[lo + half]) < uintptr_t(k);
            lo += right ? half + 1 : 0;
            n = right ? n - half - 1 : half;
        }
        return lo;
    }
    Block* new_block() {
        if (blocks_used_ == made_.size()) made_.push_back(std::make_unique<Block>());
        Block* b = made_[blocks_used_++].get();
        b->count = 0;
        return b;
    }
    V* new_value(const V& v) {
        if (values_used_ == chunks_.size() * kValues) chunks_.push_back(std::make_unique<V[]>(kValues));
        V* at = &chunks_[values_used_ / kValues][values_used_ % kValues];
        values_used_++;
        return &(*at = v);
    }

    std::vector<Key> first_;  // each block's first key
    std::vector<Block*> blocks_;
    std::vector<std::unique_ptr<Block>> made_;
    std::vector<std::unique_ptr<V[]>> chunks_;
    size_t blocks_used_ = 0, values_used_ = 0;
};

}  // namespace nx::nvn::replay
