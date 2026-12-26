#pragma once

#include <array>
#include <memory>
#include <memory_resource>

namespace adventure {

// One resource per match. The arena owns pages, free lists recycle individual slots.
class BattlePool final : public std::pmr::memory_resource {
    struct Node { Node* next; };
    static constexpr std::size_t step = 16, limit = 256;
    static_assert(sizeof(Node) <= step && alignof(Node) <= step);
    std::pmr::monotonic_buffer_resource pages_;
    std::array<Node*, limit / step> heads_{};

    void* do_allocate(std::size_t bytes, std::size_t alignment) override {
        if (bytes > limit || alignment > step)
            return pages_.upstream_resource()->allocate(bytes, alignment);

        const auto index = bytes ? (bytes - 1) / step : 0;
        Node*& head = heads_[index];
        if (!head) {
            const auto stride = (index + 1) * step;
            constexpr int count = 32;
            auto* page = static_cast<std::byte*>(pages_.allocate(stride * count, step));
            for (int i = 0; i < count; ++i)
                head = std::construct_at(reinterpret_cast<Node*>(page + i * stride), head);
        }
        Node* slot = head;
        head = slot->next;
        std::destroy_at(slot);
        return slot;
    }

    void do_deallocate(void* ptr, std::size_t bytes, std::size_t alignment) override {
        if (bytes > limit || alignment > step)
            return pages_.upstream_resource()->deallocate(ptr, bytes, alignment);
        Node*& head = heads_[bytes ? (bytes - 1) / step : 0];
        head = std::construct_at(static_cast<Node*>(ptr), head);
    }

    bool do_is_equal(const memory_resource& other) const noexcept override {
        return this == &other;
    }

public:
    explicit BattlePool(memory_resource* upstream = std::pmr::new_delete_resource())
        : pages_(upstream) {}
};

} // namespace adventure
