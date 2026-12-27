#include <string_view>

int main() {
    std::string_view path = "/cast//ice/";
    if (path.find_first_of("") != path.npos || path.find_last_of("") != path.npos) return -1;
    if (path.find_first_not_of("") != 0 || path.find_last_not_of("") != 10) return -2;
    if (path.find_first_of("aie") != 2 || path.find_last_of("aie") != 9) return -3;
    if (path.find_first_of("tx/", 0, 2) != 4 || path.find_last_of("cx/", 7, 2) != 1) return -4;
    if (path.find_first_not_of("/s", 5, 1) != 7 || path.find_last_not_of("/a", 6, 1) != 4) return -5;
    if (path.find_first_of('/', 4) != 5 || path.find_last_of('/', 9) != 6) return -6;
    return path.find_first_not_of('/') * 10 + path.find_last_not_of('/');
}
