#include "skill_points.hpp"

using adventure::SkillPoints;

int main() {
    SkillPoints points;
    if (points.remaining() != 3 || points.refund(0)) return 1;
    if (points.invest(5) || points.refund(5)) return 2;
    if (!points.invest(0) || !points.invest(0) || points.invest(0)) return 3;
    if (!points.invest(4) || points.remaining() != 0 || points.invest(1)) return 4;
    if (!points.refund(0) || !points.invest(1)) return 5;
    if (points.rank(0) != 1 || points.rank(1) != 1 || points.rank(4) != 1) return 6;
    return 0;
}
