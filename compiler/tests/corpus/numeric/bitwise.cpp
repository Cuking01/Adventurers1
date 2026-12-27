unsigned mix(unsigned x) {
    unsigned low = (x ^ 0x5aU) & 255U;
    unsigned high = ((x >> 8) | 0b1010U) & 255U;
    return (low << 8) + high;
}

int main() {
    unsigned v = 0x1'2345U;
    v ^= mix(v);
    v >>= 1;
    return static_cast<int>(mix(v));
}
