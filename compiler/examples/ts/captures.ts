interface Counter { total:number }

function project(target: Counter, step:number) {
    const bonus = step + 2;
    return (x:number) => target.total += x + bonus;
}

const squad = { name: 'front', total: 0 };
export function decide() {
    const update = project(squad, 8);
    update(6);
    update(10);
    return squad.total;
}
