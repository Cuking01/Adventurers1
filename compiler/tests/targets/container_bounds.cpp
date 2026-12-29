#include <deque>
#include <map>
#include <string>
#include <unordered_map>
#include <utility>

int inspect(int mode) {
    std::map<int, int> ordered;
    std::unordered_map<int, int> hashed;
    std::deque<int> row{1, 4};
    std::string text("x8");
    ordered[1] = 10;
    hashed[2] = 20;
    if (mode == 1) return ordered.at(0);
    if (mode == 2) return std::as_const(ordered).at(2);
    if (mode == 3) return hashed.at(1);
    if (mode == 4) return std::as_const(hashed).at(3);
    if (mode == 5) return row.at(row.size());
    if (mode == 6) return std::as_const(row).at(-1);
    if (mode == 7) return text.at(text.size());
    if (mode == 8) return std::as_const(text).at(std::string::npos);
    if (mode == 9) hashed.max_load_factor(0.0);
    if (mode == 10) text.reserve(std::string::npos);
    if (mode == 11) hashed.rehash(hashed.max_bucket_count() + 1);
    return ordered.at(1) + hashed.at(2) + row.at(1) + text.at(1) - '0';
}
