#include <string>
int main() {
    std::string s;
    s.insert(0, 3, 'b');
    s.insert(0, "hi");
    s.erase(0, 0);
    s.replace(0, 0, "x");
    if (s != "xhibbb") return -1;
    s.erase(0);
    s += std::to_string('A');
    s += std::to_string(true);
    return s == "651" ? 42 : -2;
}
