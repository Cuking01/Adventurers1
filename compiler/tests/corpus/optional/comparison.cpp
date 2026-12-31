#include <limits>
#include <optional>

int visits;
struct Score {
    int n;
    bool operator==(const Score& other) const {
        ++visits;
        return n == other.n;
    }
    bool operator<(const Score& other) const {
        ++visits;
        return n < other.n;
    }
};

int main() {
    const std::optional<int> slot = 3;
    std::optional<double> precise = 3.5, same = 3, empty;
    if (slot == precise || precise == slot || slot != same || same != slot) return -1;
    if (slot == 3.5 || 3.5 == slot || !(slot != 3.5) || !(3.5 != slot)) return -2;
    if (!(slot < precise && precise > slot && same <= slot && slot >= same)) return -3;
    if (!(slot < 3.5 && 3.5 > slot && 3 <= slot && slot >= 3)) return -4;
    if (!(empty < slot && slot > empty && empty < 0 && 0 >= empty)) return -5;
    if (empty > std::nullopt || std::nullopt < empty || empty < std::nullopt) return -6;
    if (!(empty >= std::nullopt && std::nullopt <= empty && std::nullopt < slot)) return -7;
    const std::optional<double> nan = std::numeric_limits<double>::quiet_NaN();
    if (slot >= nan || slot < nan || nan <= 3.0 || nan > 3 || nan == nan || !(nan != nan)) return -8;

    const std::optional<Score> a = Score{1}, b = Score{2}, missing;
    if (a == missing || !(missing < b) || missing < missing || visits) return -9;
    if (a == b || !(a < b) || visits != 2) return -10;
    const std::optional<std::optional<int>> nested = slot;
    if (nested != slot || nested == precise || *nested == std::nullopt) return -11;
    return 42;
}
