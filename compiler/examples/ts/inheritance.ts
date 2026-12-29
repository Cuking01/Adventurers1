interface Combatant {
    hp: number
    damage(n: number): number
}

class Basic {
    constructor(public hp: number) {}
    hpAfter(loss: number): number { return this.hp - loss; }
    damage(n: number): number {
        return this.hpAfter(n);
    }
}

class Shield extends Basic implements Combatant {
    charges = 3;
    constructor(hp: number, public readonly armor: number) {
        super(hp);
    }
    override damage(n: number): number {
        this.charges--;
        return super.damage(n - this.armor);
    }
}

class Tower {
    hidden: number = 8;
    constructor(public hp: number) {}
    damage(n: number): number { return this.hp - this.hidden - n; }
}

function defend(target: Combatant, loss: number) {
    return target.damage(loss);
}
function cast(unit: Basic): Combatant {
    return unit;
}

export function decide() {
    const shield = new Shield(50, 6);
    const lineup: Combatant[] = [cast(shield), new Tower(30)];
    return defend(lineup[0], 10) + defend(lineup[1], 4) + shield.charges;
}
