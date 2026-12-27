struct First {
    int a;
};
struct Second {
    int b;
};
struct Both : First, Second {};
int main() {
    int Both::*left = &First::a;
    int Second::*negative = static_cast<int Second::*>(left);
    int Both::*restored = negative;
    int Both::*absent = nullptr;
    int Second::*empty = static_cast<int Second::*>(absent);
    Both pair{{8}, {7}};
    return (negative != nullptr) + (restored == left) + (empty == nullptr) + pair.*restored;
}
