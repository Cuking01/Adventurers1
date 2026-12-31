#include <expected>

enum class Status { stale, rejected };
int visits;
struct Value {
    int n;
    bool operator==(const Value& other) const {
        ++visits;
        return n == other.n;
    }
};

int main() {
    using Result = std::expected<int, Status>;
    Result slot(0);
    Result none(std::unexpect, Status::stale);
    auto stale = std::unexpected(Status::stale);
    auto rejected = std::unexpected(Status::rejected);
    if (slot != 0 || !(0 == slot) || 1 == slot || slot == none || none == 0) return -1;
    if (slot == stale || stale != none || none == rejected || !(none == stale)) return -2;
    if (!(stale == stale) || stale == rejected) return -3;

    std::expected<double, Status> wide(0.5);
    if (slot == wide || wide == slot) return -4;
    wide = 0;
    if (slot != wide || wide != slot) return -5;

    std::expected<void, Status> done;
    std::expected<void, Status> late(stale);
    if (!(done == done) || late == done || done == late || late != stale || stale == done) return -6;

    using Checked = std::expected<Value, Value>;
    Checked score(Value{3}), error(std::unexpect, Value{3});
    if (score == error || error == score || visits) return -7;
    if (score != score || error != error || visits != 2) return -8;
    std::expected<int, double> a(std::unexpect, 4.25);
    std::expected<double, int> b(std::unexpect, 4);
    if (a == b || b == a || std::unexpected(4) == a || std::unexpected(4.25) == b) return -9;
    return visits;
}
