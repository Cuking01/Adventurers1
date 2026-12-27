#define HEADER "config.hpp"
#include HEADER
#include "config.hpp"

#define FIELD(prefix, n) prefix ## n

int main() {
    int FIELD(value, 1) = initial();
    return BONUS(value1 + 2);
}
