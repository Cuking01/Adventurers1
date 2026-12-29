#include <string>

int main() {
    std::string text;
    for (int i = 0; i < 90; ++i) {
        char letter = i % 7 ? 'a' + i % 19 : 0;
        text.push_back(letter);
        if (text.size() != unsigned(i + 1) || text.back() != letter || text.data()[i + 1] != 0)
            return -1;
    }
    text.append(4, 'x');
    text.shrink_to_fit();
    text.push_back(text.back());
    text += text.front();
    if (text.size() != 96 || text[94] != 'x' || text[95] != 0 || text[96] != 0) return -2;
    int sum = 0;
    for (int i = 0; i < 90; ++i) {
        if (text[i] != (i % 7 ? 'a' + i % 19 : 0)) return -3;
        sum += text[i];
    }
    text.clear();
    text.push_back('Z');
    return text.size() == 1 && text.front() == 'Z' && !text.data()[1] ? sum : -4;
}
