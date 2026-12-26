#pragma once

#include <algorithm>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory_resource>
#include <stdexcept>
#include <utility>
#include <vector>

namespace adventure {

using Tick = int;

class Events {
public:
    using Task = std::function<void()>;
    using Id = std::uint64_t;
    explicit Events(std::pmr::memory_resource* pool)
        : ready_(pool), next_(pool), timers_(pool) {}

    void later(Task task) { ready_.push_back({0, 0, std::move(task)}); }
    void next(Task task) { next_.push_back(std::move(task)); }

    Id schedule(Tick due, Task task) {
        if (due <= now_) throw std::invalid_argument("timer must be in the future");
        timers_.push_back({due, ++sequence_, std::move(task)});
        std::push_heap(timers_.begin(), timers_.end(), after);
        return sequence_;
    }

    bool cancel(Id id) {
        if (!id) return false;
        auto clear = [id](auto& queue) {
            for (auto& e : queue) if (e.id == id && e.task) {
                e.task = {};
                return true;
            }
            return false;
        };
        return clear(timers_) || clear(ready_);
    }

private:
    friend class Battle;
    struct Event { Tick due; Id id; Task task; };
    std::pmr::deque<Event> ready_;
    std::pmr::vector<Task> next_;
    std::pmr::vector<Event> timers_;
    Tick now_ = 0;
    Id sequence_ = 0;
    static bool after(const Event& a, const Event& b) {
        return a.due != b.due ? a.due > b.due : a.id > b.id;
    }

    void advance(Tick tick) {
        now_ = tick;
        while (!timers_.empty() && timers_.front().due <= tick) {
            std::pop_heap(timers_.begin(), timers_.end(), after);
            ready_.push_back(std::move(timers_.back()));
            timers_.pop_back();
        }
    }

    void drain() {
        for (int count = 0;; ++count) {
            // Preserve submission order within one batch of priority reactions.
            for (auto it = next_.rbegin(); it != next_.rend(); ++it)
                ready_.push_front({0, 0, std::move(*it)});
            next_.clear();
            if (ready_.empty()) return;
            if (count >= 4096) throw std::runtime_error("event budget exceeded");
            auto task = std::move(ready_.front().task);
            ready_.pop_front();
            if (task) task();
        }
    }
};

} // namespace adventure
