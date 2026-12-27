template <class T> struct Data;
using Opaque = Data<int>;
Opaque* address;
template <class T> struct Data {
    T slot;
};

static_assert(sizeof(*address) == sizeof(int));
int main() {
    return sizeof(*address) == sizeof(int);
}
