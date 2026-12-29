#include <string>
#include <string_view>
#include <utility>
#include <vector>
int main() {
    std::string s;
    if (!s.empty() || !s.c_str() || s[0]) return -1;
    s = "abc";
    std::string t = s;
    t[1] = 'x';
    if (t != "axc" || s != "abc") return -2;
    std::string u(std::move(t));
    t = std::move(u);
    t += s;
    if (t != "axcabc") return -3;
    std::vector<std::string> v;
    for (int i = 0; i < 4; ++i) v.push_back(t);
    v.emplace_back("abc");
    v[2].clear();
    v[2].shrink_to_fit();
    if (v[2].data()[0]) return -4;
    std::string_view other = v[1];
    std::string z(other);
    std::swap(z, s);
    if (z != v.back() || s != other) return -5;
    std::string joined = '<' + z + ':' + t + '>';
    return joined.size() + int(v[1].length());
}
