#include <expected>
#include <string_view>

int main() {
    using View = std::string_view;
    std::expected<View, View> name = "frost";
    if (!name || *name != "frost") return -1;
    auto missing = std::unexpected<View>("missing");
    auto saved = missing;
    std::expected<int, View> result = missing;
    if (result || result.error() != "missing") return -2;
    missing.error() = View("reset");
    if (saved.error() != result.error()) return -3;
    std::expected<void, View> status = std::unexpected<View>("issue");
    if (status || status.error() != "issue") return -4;
    return name->size() * 10 + result.error().size();
}
