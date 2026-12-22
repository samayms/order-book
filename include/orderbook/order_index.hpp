#pragma once

#include "orderbook/types.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>
#include <vector>

namespace orderbook {

class OrderIndex {
public:
    explicit OrderIndex(std::size_t maximum_entries);

    [[nodiscard]] bool insert(OrderId id, OrderHandle handle) noexcept;
    [[nodiscard]] std::optional<OrderHandle> find(OrderId id) const noexcept;
    [[nodiscard]] bool erase(OrderId id) noexcept;

    // Two-phase insert for the GTC path: reserve() does one probe that both
    // detects a duplicate and locates the slot the entry would occupy; commit()
    // writes that slot after matching decides the order rests. Only erase() may
    // run in between. An erase can move entries, so the reservation records the
    // erase count and commit() probes again if it has changed.
    struct Reservation {
        std::size_t slot{0};
        std::uint64_t erase_count{0};
        bool duplicate{false};
    };
    [[nodiscard]] Reservation reserve(OrderId id) const noexcept;
    void commit(Reservation reservation, OrderId id, OrderHandle handle) noexcept;

    [[nodiscard]] bool contains(OrderId id) const noexcept { return find(id).has_value(); }
    [[nodiscard]] std::size_t size() const noexcept { return size_; }
    [[nodiscard]] std::size_t capacity() const noexcept { return maximum_entries_; }
    [[nodiscard]] std::size_t table_capacity() const noexcept { return entries_.size(); }

private:
    enum class EntryState : std::uint8_t { empty, occupied };

    struct Entry {
        OrderId id{};
        OrderHandle handle{invalid_handle};
        EntryState state{EntryState::empty};
    };

    [[nodiscard]] static std::uint64_t hash(OrderId id) noexcept;
    [[nodiscard]] std::size_t bucket(OrderId id) const noexcept;
    [[nodiscard]] std::size_t next(std::size_t index) const noexcept {
        return (index + 1) & (entries_.size() - 1);
    }

    std::vector<Entry> entries_;
    std::size_t maximum_entries_{0};
    std::size_t size_{0};
    std::uint64_t erase_count_{0};
};

}  // namespace orderbook
