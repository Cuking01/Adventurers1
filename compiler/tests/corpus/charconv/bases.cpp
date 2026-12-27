#include <charconv>
#include <string_view>

int main() {
    std::string_view bits = "101201";
    int mask = 0;
    auto part = std::from_chars(bits.begin(), bits.end(), mask, 2);
    if (part.ec != std::errc{} || mask != 5 || part.ptr != bits.begin() + 3) return -1;
    std::string_view hex = "0xAf";
    int color = 42;
    auto start = std::from_chars(hex.begin(), hex.end(), color, 16);
    if (start.ec != std::errc{} || color != 0 || start.ptr != hex.begin() + 1) return -2;
    auto next = std::from_chars(start.ptr + 1, hex.end(), color, 16);
    if (next.ec != std::errc{} || color != 175 || next.ptr != hex.end()) return -3;
    std::string_view high = "-zZ.";
    int rank = 0;
    auto key = std::from_chars(high.begin(), high.end(), rank, 36);
    if (key.ec != std::errc{} || key.ptr != high.end() - 1) return -4;
    return mask + color - rank;
}
