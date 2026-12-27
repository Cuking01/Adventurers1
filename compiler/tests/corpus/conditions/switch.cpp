int main() {
    int score = 0;
    for (int i = 0; i < 4; ++i) {
        switch (int offset = 1; int tag{i + offset}) {
        case 1:
            score += tag + offset;
            break;
        case 2:
            continue;
        case 3:
            score += tag;
        default:
            score += 2 * tag;
        }
        ++score;
    }
    switch (auto remainder = score % 4) {
    case 0:
        return score;
    default:
        return score * 10 + remainder;
    }
}
