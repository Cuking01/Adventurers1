interface Hp { hp: number; }
interface Unit extends Hp { id: number; damage(n:number): number; }

class Hero {
    constructor(public id:number, public hp:number) {}
    damage(n:number) { return this.hp -= n; }
}

class Creep {
    constructor(public hp:number, public id:number) {}
    damage(n:number) { return this.hp -= n*2; }
}

function narrow(list: readonly Unit[]): ReadonlyArray<Hp> { return list; }
function total(list: ReadonlyArray<Unit>) {
    list.forEach(unit => unit.damage(2));
    const hits = list.filter(u => u.hp > 2);
    return narrow(list).reduce((n, u) => n + u.hp, 0) + hits.length;
}
export function decide() {
    const a = new Hero(1, 10);
    const b = new Hero(2, 20);
    const concrete = [a,b];
    const view: readonly Unit[] = concrete;
    const mixed: Unit[] = [a, new Creep(10,3)];
    const before = total(view);
    const after = total(mixed);
    concrete.push(new Hero(4,5));
    return before + after + view[2].hp;
}
