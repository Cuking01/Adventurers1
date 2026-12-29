#include <string>
#include <string_view>
int main() {
    std::string s = "abcdef";
    s.reserve(20);
    s.insert(1, s.data() + 2, 3);
    if (s != "acdebcdef") return -1;
    s.replace(3, 1, s.data() + 1, 4);
    if (s != "acdcdebbcdef") return -2;
    s.assign(s.data() + 2, 5);
    if (s != "dcdeb") return -3;
    s.append(s);
    s.insert(3, s);
    if (s != "dcddcdebdcdebebdcdeb") return -4;
    s += s;
    if (s.size() != 40 || s.data()[40]) return -5;
    std::string first = s.substr(0, 20);
    if (s.substr(20) != first) return -6;
    s.replace(0, 7, s.data() + 1, 2);
    const std::string& read = s;
    return read.size() + (read.c_str()[read.length()] == 0);
}
