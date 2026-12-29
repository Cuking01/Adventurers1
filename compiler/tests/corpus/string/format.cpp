#include <string>
#include <string_view>
int main() {
    std::string key("h\0p", 3);
    if (key[1] != 0 || key.size() != 3) return -1;
    key.push_back(':');
    key += std::to_string(-42);
    key += '/';
    key += std::to_string(200u);
    const std::string s = key;
    std::string_view view = s;
    if (view.find('p') != 2 || view.find("-42") != 4) return -2;
    if (*s.rbegin() != '0' || key[11] != 0) return -3;
    int sum = 0;
    for (char c : s) sum += c;
    return sum;
}
