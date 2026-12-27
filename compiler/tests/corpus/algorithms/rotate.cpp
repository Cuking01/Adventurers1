#include <algorithm>

int main() {
    int values[12]{};
    int checked = 0;
    for (int n = 0; n <= 12; ++n) {
        for (int shift = 0; shift <= n; ++shift) {
            for (int i = 0; i < n; ++i)
                values[i] = i;
            auto pos = std::rotate(values, values + shift, values + n);
            if (pos != values + (n - shift)) return -1;
            for (int i = 0; i < n; ++i)
                if (values[i] != (i + shift) % n) return -2;
            ++checked;
        }
    }
    return checked;
}
