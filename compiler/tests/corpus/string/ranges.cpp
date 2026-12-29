#include <string>

int main() {
    std::string s("abcde");
    s.reserve(30);
    auto r = s.insert(s.begin() + 2, s.begin() + 1, s.end());
    if (r != s.begin() + 2 || s != "abbcdecde") return -1;
    s.assign(s.begin() + 3, s.end() - 1);
    if (s != "cdecd") return -2;
    s.append(s.rbegin(), s.rend());
    if (s != "cdecddcedc") return -3;
    s.replace(s.cbegin() + 2, s.cend() - 1, s.rbegin(), s.rbegin() + 3);
    if (s != "cdcdec") return -4;
    s.replace(s.begin() + 1, s.end() - 1, 3, 'x');
    if (s != "cxxxc") return -5;
    s.insert(1, s, 1, 2);
    s.replace(2, 2, s, 4);
    if (s != "cxxxcxxc") return -6;
    s.assign({'A', 'B', 'A'}).append({'C', 'C'});
    s.replace(s.begin() + 1, s.begin() + 3, {'D', 'A', 'E'});
    if (s != "ADAECC") return -7;
    if (std::erase(s, 'A') != 2) return -8;
    int calls = 0;
    if (std::erase_if(s, [&calls](char c) { ++calls; return c == 'C'; }) != 2) return -9;
    if (calls != 4 || s != "DE" || s.data()[2]) return -10;
    std::string zeros("x\0a", 3);
    if (zeros.compare(0, 3, "x\0abcdef", 3) != 0) return -11;
    return 42;
}
