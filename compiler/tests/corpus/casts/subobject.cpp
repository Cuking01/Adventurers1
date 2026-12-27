struct Left {
    int l;
};
struct Right {
    int r;
};
struct Both : Left, Right {
    int sum() const { return l + r; }
};
int main() {
    Both pair{{7}, {9}};
    Right& r = pair;
    Both& same = static_cast<Both&>(r);
    same.l += 1;
    Both&& moved = static_cast<Both&&>(r);
    moved.r += 2;
    const Right& read = r;
    const Both& complete = static_cast<const Both&>(read);
    Right* empty = nullptr;
    return static_cast<Both*>(empty) == nullptr && &pair == &complete ? complete.sum() : 0;
}
