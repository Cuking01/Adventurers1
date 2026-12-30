interface Scored {
    score(): number;
}

class Meter {
    protected constructor(protected value: number) {}
    protected get doubled(): number { return this.value * 2; }
    protected score(): number { return this.doubled; }
}

class Fighter extends Meter implements Scored {
    constructor(value: number) { super(value); }
    public override score(): number { return super.score() + 1; }
    compare(other: Fighter): () => number {
        return () => {
            gc.collect();
            return super.score() + other.value;
        };
    }
}
class Veteran extends Fighter {
    protected override get doubled(): number { return super.doubled + 1; }
}

class Pocket<T> {
    constructor(private item: T) {}
    read(other: Pocket<number>): number { return other.item; }
}

export function decide(): number {
    const unit = new Veteran(6);
    const check = unit.compare(new Fighter(9));
    const view: Scored = unit;
    const item = new Pocket<string>("ice").read(new Pocket<number>(6));
    return check() + view.score() + item;
}
