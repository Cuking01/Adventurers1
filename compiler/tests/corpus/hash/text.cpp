#include <unordered_map>
#include <string>
#include <string_view>
int main() {
    std::unordered_map<std::string, int> names;
    names["blue"] = 3;
    names.insert_or_assign("red", 19);
    std::string key("red\0black", 9);
    names[key] = 41;
    if (names.size() != 3 || names.at("red") != 19) return -1;
    if (std::hash<std::string>{}(key) != std::hash<std::string_view>{}(key)) return -2;
    if (!names.erase("blue")) return -3;
    if (names.count("blue") || names.count("red") != 1) return -4;
    return names[key] + names.at("red");
}
