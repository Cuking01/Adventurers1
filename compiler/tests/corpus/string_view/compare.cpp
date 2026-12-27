#include <string_view>

int main() {
    std::string_view short_name = "ice";
    std::string_view long_name("ice shard");
    if (!(short_name < long_name) || !(long_name > "ice")) return -1;
    if ("ice" != short_name || !(short_name == "ice")) return -2;
    if (!("ice" <= short_name) || !("ice" >= short_name)) return -3;
    if (short_name.compare("id") >= 0 || "ic" >= short_name) return -4;
    if (long_name.compare(4, 5, "shard") != 0) return -5;
    if (long_name.compare(4, 5, "shards", 5) != 0) return -6;
    if (long_name.compare(4, 5, "a shard!", 2, 5) != 0) return -7;
    short_name.swap(long_name);
    return short_name.size() * 10 + long_name.length();
}
