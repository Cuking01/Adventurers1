namespace policy {
template<class T, int N = 2>
struct Roster {
    using value_type = T;
    typedef T* pointer;
    T values[N];
    static constexpr int count = N;
};
template<typename T, int K = 3> using Team = Roster<T, K>;
template<typename T> using Score = typename T::value_type;
template<typename T> typename T::value_type first(const T& r) {
    return r.values[0];
}
}
int main() {
    using Team = policy::Team<int>;
    policy::Team<int>::value_type v = 3;
    Team::value_type n = 5;
    Team team{{v, n, 8}};
    Team::pointer p = team.values;
    policy::Score<Team> result = policy::first(team) * 10 + p[1];
    return result * Team::count;
}
