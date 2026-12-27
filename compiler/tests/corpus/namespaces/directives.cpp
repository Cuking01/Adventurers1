namespace common {}
namespace rules {
using namespace common;
}
namespace common {
using namespace rules;
}
namespace rules {
constexpr int bonus = 4;
}
namespace api {
inline namespace v1 {
using namespace common;
}
} // namespace api
namespace api {
constexpr int score() {
    return bonus;
}
} // namespace api
namespace outer {
constexpr int bonus = 7;
namespace inner {
using namespace common;
constexpr int local() {
    return bonus;
}
} // namespace inner
} // namespace outer
static_assert(api::score() == 4);
static_assert(outer::inner::local() == 7);
int main() {
    return common::bonus + api::score() + outer::inner::local();
}
