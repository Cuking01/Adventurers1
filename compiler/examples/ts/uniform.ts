interface Unit { hp: number; hurt(loss: number): number }
class Guard {
    constructor(public armor: number, public hp: number) {}
    hurt(loss: number) { return this.hp -= loss - this.armor; }
}

function run(team: readonly Unit[]) {
    let sum = 0;
    for (const member of team) {
        ++member.hp;
        sum += member.hurt(3) + member.hp;
    }
    return sum;
}

export function decide() {
    const team = [new Guard(2,10), new Guard(1,20)];
    let total = 0;
    for (let i=0; i<25; ++i) total += run(team);
    return total;
}
