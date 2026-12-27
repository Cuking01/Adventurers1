#pragma once

#include <cstdint>
#include <functional>
#include <list>
#include <memory_resource>
#include <stdexcept>
#include <utility>

namespace adventure {

namespace priority {
inline constexpr std::int32_t intercept = 1'000'000, modify = 500'000,
                              normal = 0, finish = -500'000;
}

template<class Context>
class Trigger {
public:
    using Id = std::uint64_t;
    using Callback = std::function<void(Context&)>;
    explicit Trigger(std::pmr::memory_resource* pool = std::pmr::get_default_resource())
        : listeners_(pool) {}

    bool empty() const { return listeners_.empty(); }

    Id add(Callback callback, std::int32_t priority = priority::normal) {
        auto pos = listeners_.begin();
        while (pos != listeners_.end() && pos->priority >= priority) ++pos;
        return listeners_.insert(pos, {++last_, priority, std::move(callback)})->id;
    }

    bool remove(Id id) {
        for (auto it = listeners_.begin(); it != listeners_.end(); ++it) {
            if (it->id != id || !it->active) continue;
            if (depth_) {
                it->active = false;
                dirty_ = true;
            } else listeners_.erase(it);
            return true;
        }
        return false;
    }

    // A nested dispatch sees registrations made before its own entry.
    template<class Stop>
    void emit(Context& context, Stop stop) {
        if (depth_ >= 64) throw std::runtime_error("trigger depth exceeded");
        ++depth_;
        struct Scope {
            Trigger& self;
            ~Scope() {
                if (--self.depth_ == 0 && self.dirty_) {
                    self.listeners_.remove_if([](const auto& e) { return !e.active; });
                    self.dirty_ = false;
                }
            }
        } scope{*this};
        const Id cutoff = last_;
        for (auto& entry : listeners_) {
            if (stop()) break;
            if (entry.active && entry.id <= cutoff) entry.callback(context);
        }
    }
    void emit(Context& context) { emit(context, [] { return false; }); }

private:
    struct Entry {
        Id id;
        std::int32_t priority;
        Callback callback;
        bool active = true;
    };
    std::pmr::list<Entry> listeners_;
    Id last_ = 0;
    unsigned depth_ = 0;
    bool dirty_ = false;
};

} // namespace adventure
