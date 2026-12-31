// Queries return optional units. A predicate can narrow the element of
// the result without changing the type of the original lineup.
interface Unit { readonly hp: number }
type Slot = Unit | undefined;
interface Targeting {
    occupied(index: number, unit: Slot): unit is Unit;
}
class Scout implements Targeting {
    occupied(index: number, unit: Slot): unit is Unit {
        return unit !== undefined;
    }
}
class Reserve extends Scout {
    override occupied(i: number, candidate: Slot): candidate is Unit {
        return super.occupied(i, candidate);
    }
}

function score(rule: Targeting, slots: readonly Slot[]) {
    const live = slots.filter<Unit>((unit, index) => rule.occupied(index, unit));
    const first = slots.find((unit, index, source) => unit !== undefined);
    const last = slots.findLast<Unit>((unit, i): unit is Unit => rule.occupied(i, unit));
    if (!first || !last || live.length !== 2) return -1;
    return first.hp + last.hp + live[0].hp;
}

export function decide() {
    const slots: Slot[] = [undefined, {hp: 11}, undefined, {hp: 20}, undefined];
    const result = score(new Scout(), slots);
    if (result !== score(new Reserve(), slots)) return -2;
    return result;
}
