#include <type_traits>
struct Payload {
    Payload(const Payload&) = delete;
    Payload(Payload&&) = default;
};
struct Bundle {
    Payload parts[3];
};
struct Pinned {
    Pinned(const Pinned&) = delete;
    Pinned(Pinned&&) = delete;
};
struct Guarded {
  private:
    ~Guarded() = default;
};
static_assert(!std::is_convertible_v<Payload&, Payload>);
static_assert(std::is_convertible_v<Payload&&, Payload>);
static_assert(!std::is_convertible_v<const Payload&&, Payload>);
static_assert(!std::is_convertible_v<Bundle&, Bundle>);
static_assert(std::is_convertible_v<Bundle, Bundle>);
static_assert(!std::is_convertible_v<Pinned, Pinned>);
static_assert(!std::is_convertible_v<Guarded, Guarded>);
static_assert(std::is_convertible_v<Guarded&, const Guarded&>);
int main() {
    return std::is_convertible_v<const Payload&, const Payload&>;
}
