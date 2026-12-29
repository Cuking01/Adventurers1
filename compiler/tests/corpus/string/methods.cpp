#include <string>
int main() {
    std::string s(3, 'x');
    s.push_back('d');
    s.append(2, 'e').append("afg");
    if (s.at(1) != 'x' || s.back() != 'g' || s.front() != 'x') return -1;
    auto it = s.insert(s.begin() + 2, 'A');
    if (*it != 'A') return -2;
    s.erase(s.begin() + 1, s.begin() + 3);
    if (!s.starts_with("xx") || !s.ends_with("afg")) return -3;
    std::string t(s.begin() + 1, s.end());
    s.resize(12, 'z');
    s.pop_back();
    auto pos = s.find("af");
    char buf[8]{};
    auto n = s.copy(buf, 5, 1);
    std::string u(buf, n);
    if (u != t.substr(0, 5)) return -4;
    if (s.find_first_not_of("x") != 2 || s.find_last_of('g') != 7) return -5;
    if (s.rfind('e') != 4 || s.compare(0, 2, "xx") != 0) return -6;
    return pos + n + (s.length() * 3);
}
