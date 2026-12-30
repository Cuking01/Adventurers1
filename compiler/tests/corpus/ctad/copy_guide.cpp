#include <type_traits>

template<class T> struct Packet {
    T payload;
    Packet(T value) : payload(value) {}
    Packet(const Packet& other) : payload(other.payload) {}
};

template<class T> Packet(T) -> Packet<T>;
Packet initial(7);
Packet flat = initial;
auto flatExpression = Packet{initial};

template<class T> Packet(Packet<T>) -> Packet<Packet<T>>;
Packet nested = initial;

static_assert(std::is_same_v<decltype(flat), Packet<int>>);
static_assert(std::is_same_v<decltype(flatExpression), Packet<int>>);
static_assert(std::is_same_v<decltype(nested), Packet<Packet<int>>>);

int main() {
    Packet again{flat};
    static_assert(std::is_same_v<decltype(again), Packet<Packet<int>>>);
    return flat.payload + flatExpression.payload + nested.payload.payload + again.payload.payload;
}
