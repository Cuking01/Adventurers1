using U = unsigned long long;

template <class T> struct Status {
    T hp, armor;
};

template <unsigned Turns> U advance(U x, U y) {
    Status<U> active{x, y}, reserve{y, x};
    for (unsigned i = 0; i < Turns; ++i) {
        auto previous = reserve;
        reserve = active;
        active.hp = previous.hp * 3 + reserve.armor;
        active.armor = (reserve.hp + i) ^ previous.armor;
    }
    return active.hp + reserve.armor;
}

U strategy(U x, U y) {
    return advance<8>(x, y);
}

int main() {
    U result = 0;
    for (U i = 0; i < 16; ++i) {
        // The odd count depends on the opposite pair of initial values.
        result += strategy(result, i) ^ advance<7>(result, i);
    }
    return int(result & 65535);
}
