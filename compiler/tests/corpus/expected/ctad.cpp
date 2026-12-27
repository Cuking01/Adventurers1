#include <expected>
int main() {
    std::unexpected error{9};
    std::expected<int, int> result(error);
    return result.error();
}
