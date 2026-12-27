struct Counter {
    int value;
};

template<bool Editable>
decltype(auto) get(Counter& c) {
    if constexpr (Editable)
        return (c.value);
    else
        return c.value;
}

int main() {
    Counter turns{4};
    decltype(auto) before = get<false>(turns);
    get<true>(turns) += 2;
    return before * 10 + turns.value;
}
