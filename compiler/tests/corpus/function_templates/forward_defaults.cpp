namespace plan {
template <class T = int, int Scale = 3> constexpr T weight(T value = T(4));

template <class R, int S> constexpr R weight(R points) {
    return S * points;
}

template <class U, int M> constexpr U weight(U);
} // namespace plan

static_assert(plan::weight<>() == 12);
static_assert(plan::weight<int, 5>() == 20);

int main() {
    return plan::weight(2) + plan::weight<int, 9>(3);
}
