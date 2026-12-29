struct Score {
    int value;
    static Score read(int n) {
        static Score first{n};
        return first;
    }
};
const static Score sample = Score::read(17);
const inline static int base = 19;
int main() {
    const static int extra = 6;
    return sample.value + base + extra;
}
