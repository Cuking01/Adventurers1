import { none, read, scalar, operation } from "./query";

export const CastOk: u64 = 0;
export const InvalidActor: u64 = 1;
export const InvalidSkill: u64 = 2;
export const Stunned: u64 = 3;
export const Blinded: u64 = 4;
export const Silenced: u64 = 5;
export const CoolingDown: u64 = 6;
export const InsufficientResources: u64 = 7;
export const InvalidAim: u64 = 8;
export const SpecialRule: u64 = 9;

export class Cost {
    constructor(public readonly ap: number, public readonly mp: number,
                public readonly cooldown: number) {}
}

function queryCost(op: u64, actor: u64, id: u64, aim: u64): Cost | undefined {
    const data: u64[] = [actor, id, aim];
    if (__builtin_sys(op, data) !== 0) return undefined;
    return new Cost(__float(data[0]), __float(data[1]), __float(data[2]));
}

// Local action for queries, proposing or direct submission.
export class Action {
    private readonly extra: u64[] | undefined;
    constructor(public readonly actor: u64, public readonly id: u64, public readonly aim: u64,
                params: u64[] | undefined = undefined) {
        this.extra = params === undefined ? undefined : params.slice();
    }
    private wire(): u64[] {
        const data: u64[] = [this.actor, this.id, this.aim];
        const params = this.extra;
        if (params !== undefined)
            for (let i = 0; i < params.length; ++i) data.push(params[i]);
        return data;
    }
    private query(op: u64): u64 | undefined {
        if (this.extra === undefined) return read(op, this.actor, this.id, this.aim);
        const data = this.wire();
        if (__builtin_sys(op, data) !== 0) return undefined;
        return data[0];
    }
    canTarget(): boolean { return this.query(0x500) === 1; }
    canCast(): boolean { return this.query(0x501) === 1; }
    reason(): u64 | undefined { return this.query(0x503); }
    cost(): Cost | undefined {
        const data = this.wire();
        if (__builtin_sys(0x204, data) !== 0) return undefined;
        return new Cost(__float(data[0]), __float(data[1]), __float(data[2]));
    }
    propose(): u64 {
        if (this.extra === undefined) return operation(0x504, this.actor, this.id, this.aim);
        return __builtin_sys(0x504, this.wire());
    }
    cast(): u64 {
        if (this.extra === undefined) return operation(0x502, this.actor, this.id, this.aim);
        return __builtin_sys(0x502, this.wire());
    }
}

export class SkillInfo {
    constructor(public readonly target: u64, public readonly basic: boolean,
                public readonly initialCooldown: number) {}
}

export class Skill {
    constructor(public readonly actor: u64, public readonly id: u64) {}
    action(aim: u64 = none, params: u64[] | undefined = undefined): Action {
        return new Action(this.actor, this.id, aim, params);
    }
    canCast(aim: u64 = none): boolean { return read(0x501, this.actor, this.id, aim) === 1; }
    canTarget(aim: u64 = none): boolean { return read(0x500, this.actor, this.id, aim) === 1; }
    reason(aim: u64 = none): u64 | undefined { return read(0x503, this.actor, this.id, aim); }
    propose(aim: u64 = none): u64 { return operation(0x504, this.actor, this.id, aim); }
    cast(aim: u64 = none): u64 { return operation(0x502, this.actor, this.id, aim); }
    rank(): u64 | undefined { return read(0x200, this.actor, this.id); }
    remaining(): number | undefined { return scalar(0x201, this.actor, this.id); }
    lastCast(): u64 | undefined { return read(0x202, this.actor, this.id); }
    info(): SkillInfo | undefined {
        const data: u64[] = [this.actor, this.id, 0];
        if (__builtin_sys(0x205, data) !== 0) return undefined;
        return new SkillInfo(data[0], data[1] !== 0, __float(data[2]));
    }
    baseCost(): Cost | undefined { return queryCost(0x203, this.actor, this.id, none); }
    cost(aim: u64 = none): Cost | undefined { return queryCost(0x204, this.actor, this.id, aim); }
}
