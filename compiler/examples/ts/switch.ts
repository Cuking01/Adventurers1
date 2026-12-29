type Skill = { type: "buff"; duration: number; cost:number }
           | { type: "hit"; damage: number; cost:number }
           | { type: "move"; slot: number; cost:number };

function score(skill: Skill) {
    ++skill.cost;
    switch (skill.type) {
    case 'buff': return skill.duration;
    case 'hit': return skill.damage;
    default: return skill.slot;
    }
}

export function decide() {
    const skills: Skill[] = [
        { type: "buff", cost: 1, duration: 5 },
        { damage: 30, type: "hit", cost: 6 },
        { type: "move", slot: 1, cost: 0 }
    ];
    let total = 0;
    for (const item of skills) {
        const result = score(item);
        total += result - item.cost;
    }
    return total;
}
