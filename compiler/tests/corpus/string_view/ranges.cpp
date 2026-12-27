#include <string_view>

int main() {
    char raw[] = {'a', 'b', 'c', 'd', 'e'};
    std::string_view segment(raw + 1, raw + 4);
    std::string_view end(raw + 5, raw + 5);
    if (segment != "bcd" || segment.size() != 3) return -1;
    if (!end.empty() || end.data() != raw + 5) return -2;
    const char* first = raw;
    std::string_view lead(first, raw + 2);
    raw[1] = 'B';
    if (lead.back() != segment.front()) return -3;
    return lead.back() + segment.size();
}
