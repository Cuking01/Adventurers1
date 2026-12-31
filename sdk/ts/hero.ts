import { read, scalar, operation } from "./query";
import { Skill } from "./skill";
import { Buff } from "./buff";

export const Attack: u64 = 0;
export const Armor: u64 = 1;
export const MagicResist: u64 = 2;
export const Agility: u64 = 3;
export const HpRegen: u64 = 4;
export const MpRegen: u64 = 5;

export class Resources {
    constructor(public readonly hp: number, public readonly mp: number, public readonly ap: number,
                public readonly maxHp: number, public readonly maxMp: number, public readonly maxAp: number) {}
}

export class Stats {
    constructor(public readonly attack: number, public readonly armor: number, public readonly magicResist: number,
                public readonly agility: number, public readonly hpRegen: number, public readonly mpRegen: number) {}
}

export class Hero {
    constructor(public readonly id: u64) {}
    hasProposal(): boolean { return read(0x505, this.id) === 1; }
    clearProposal(): u64 { return operation(0x506, this.id); }
    commit(): u64 { return operation(0x507, this.id); }
    skill(id: u64): Skill { return new Skill(this.id, id); }
    type(): u64 | undefined { return read(0x100, this.id); }
    alive(): boolean { return read(0x101, this.id) === 1; }
    hp(): number | undefined { return scalar(0x102, this.id); }
    mp(): number | undefined { return scalar(0x103, this.id); }
    ap(): number | undefined { return scalar(0x104, this.id); }
    maxHp(): number | undefined { return scalar(0x105, this.id); }
    maxMp(): number | undefined { return scalar(0x106, this.id); }
    maxAp(): number | undefined { return scalar(0x107, this.id); }
    stat(field: u64): number | undefined { return scalar(0x108, this.id, field); }
    baseStat(field: u64): number | undefined { return scalar(0x109, this.id, field); }
    resources(): Resources | undefined {
        const data: u64[] = [this.id, 0, 0, 0, 0, 0];
        if (__builtin_sys(0x10a, data) !== 0) return undefined;
        return new Resources(__float(data[0]), __float(data[1]), __float(data[2]),
                             __float(data[3]), __float(data[4]), __float(data[5]));
    }
    stats(): Stats | undefined {
        const data: u64[] = [this.id, 0, 0, 0, 0, 0];
        if (__builtin_sys(0x10b, data) !== 0) return undefined;
        return new Stats(__float(data[0]), __float(data[1]), __float(data[2]),
                         __float(data[3]), __float(data[4]), __float(data[5]));
    }
    buffs(): Buff[] | undefined {
        const n = this.buffCount();
        if (n === undefined) return undefined;
        const data = new Array<u64>(1 + number(n));
        data[0] = this.id;
        if (__builtin_sys(0x301, data) !== 0) return undefined;
        const result: Buff[] = [];
        for (let i = 1; i < data.length; ++i) result.push(new Buff(data[i]));
        return result;
    }
    buffCount(): u64 | undefined { return read(0x300, this.id); }
    has(kind: u64): boolean { return read(0x304, this.id, kind) === 1; }
    find(kind: u64, source: u64): Buff | undefined {
        const id = read(0x305, this.id, kind, source);
        return id === undefined ? undefined : new Buff(id);
    }
}
