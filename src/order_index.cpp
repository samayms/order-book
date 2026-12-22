#include "orderbook/order_index.hpp"

#include <limits>
#include <stdexcept>

namespace orderbook {

namespace {

[[nodiscard]] std::size_t table_size_for(std::size_t maximum_entries) {
    if (maximum_entries == 0 ||
        maximum_entries > std::numeric_limits<std::size_t>::max() / 2) {
        throw std::invalid_argument{"invalid order-index capacity"};
    }
    const std::size_t minimum{maximum_entries * 2};
    std::size_t table_size{8};
    while (table_size < minimum) {
        if (table_size > std::numeric_limits<std::size_t>::max() / 2) {
            throw std::length_error{"order-index table size overflow"};
        }
        table_size *= 2;
    }
    return table_size;
}

}  // namespace

OrderIndex::OrderIndex(std::size_t maximum_entries)
    : entries_(table_size_for(maximum_entries)),
      maximum_entries_{maximum_entries} {}

std::uint64_t OrderIndex::hash(OrderId id) noexcept {
    std::uint64_t value{id.value()};
    value += 0x9e3779b97f4a7c15ULL;
    value = (value ^ (value >> 30U)) * 0xbf58476d1ce4e5b9ULL;
    value = (value ^ (value >> 27U)) * 0x94d049bb133111ebULL;
    return value ^ (value >> 31U);
}

std::size_t OrderIndex::bucket(OrderId id) const noexcept {
    return static_cast<std::size_t>(hash(id)) & (entries_.size() - 1);
}

// Every probe loop below ends at an empty slot. One always exists: the table has
// at least twice as many slots as the maximum number of entries.

bool OrderIndex::insert(OrderId id, OrderHandle handle) noexcept {
    if (!id.valid() || size_ >= maximum_entries_) {
        return false;
    }
    const Reservation reservation{reserve(id)};
    if (reservation.duplicate) {
        return false;
    }
    commit(reservation, id, handle);
    return true;
}

OrderIndex::Reservation OrderIndex::reserve(OrderId id) const noexcept {
    std::size_t index{bucket(id)};
    while (entries_[index].state == EntryState::occupied) {
        if (entries_[index].id == id) {
            return Reservation{index, erase_count_, true};
        }
        index = next(index);
    }
    return Reservation{index, erase_count_, false};
}

void OrderIndex::commit(Reservation reservation, OrderId id, OrderHandle handle) noexcept {
    // An erase since reserve() may have moved entries, so the slot could be
    // wrong. Probe again in that case only.
    const std::size_t slot{reservation.erase_count == erase_count_
        ? reservation.slot
        : reserve(id).slot};
    entries_[slot] = Entry{id, handle, EntryState::occupied};
    ++size_;
}

std::optional<OrderHandle> OrderIndex::find(OrderId id) const noexcept {
    if (!id.valid()) {
        return std::nullopt;
    }
    std::size_t index{bucket(id)};
    while (entries_[index].state == EntryState::occupied) {
        if (entries_[index].id == id) {
            return entries_[index].handle;
        }
        index = next(index);
    }
    return std::nullopt;
}

bool OrderIndex::erase(OrderId id) noexcept {
    if (!id.valid()) {
        return false;
    }
    std::size_t hole{bucket(id)};
    while (entries_[hole].state == EntryState::occupied && entries_[hole].id != id) {
        hole = next(hole);
    }
    if (entries_[hole].state == EntryState::empty) {
        return false;
    }

    // Backward-shift deletion: walk the rest of the run and pull back each entry
    // that may legally sit in the hole, i.e. whose home bucket is not after the
    // hole. Lookups then never need a "deleted" marker to probe past.
    const std::size_t mask{entries_.size() - 1};
    for (std::size_t index{next(hole)}; entries_[index].state == EntryState::occupied;
         index = next(index)) {
        const std::size_t distance_from_home{(index - bucket(entries_[index].id)) & mask};
        const std::size_t distance_from_hole{(index - hole) & mask};
        if (distance_from_home >= distance_from_hole) {
            entries_[hole] = entries_[index];
            hole = index;
        }
    }
    entries_[hole] = Entry{};
    --size_;
    ++erase_count_;
    return true;
}

}  // namespace orderbook
