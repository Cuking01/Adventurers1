#include <cstring>

int main() {
    char bytes[] = {0, 2, 7, 0, 4, 5, 0};
    const char* input = bytes;
    if (std::memchr(input, 4, 4) || std::memchr(input, 4, 6) != input + 4) return -1;
    if (std::memset(bytes + 1, 9, 3) != bytes + 1 || bytes[4] != 4) return -2;
    auto p = static_cast<char*>(std::memchr(bytes, 9, sizeof(bytes)));
    if (p != bytes + 1) return -3;
    *p = 3;
    if (std::memcmp(bytes, bytes + 1, 2) >= 0 || std::memcmp(bytes + 1, bytes, 2) <= 0) return -4;
    unsigned words[3]{};
    if (std::memset(words, -1, sizeof(words)) != words) return -5;
    if (words[1] != ~0u || std::memchr(words, -1, sizeof(words)) != words) return -6;
#ifdef __ADVCC__
    // A script byte retains all 64 bits, including the high bit.
    std::memset(words + 1, 0x12345678, 1);
    if (words[1] != 0x12345678u || words[2] != ~0u) return -7;
    if (std::memcmp(words, words + 1, 1) <= 0 || std::memchr(words, 0x78, 3)) return -8;
#endif
    return bytes[1] + bytes[3];
}
