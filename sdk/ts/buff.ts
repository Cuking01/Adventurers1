import { read } from "./query";

export const Stun: u64 = 0;
export const Silence: u64 = 1;
export const Blind: u64 = 2;
export const Wound: u64 = 3;
export const Stealth: u64 = 4;
export const Taunt: u64 = 5;
export const Unstoppable: u64 = 6;

export class BuffInfo {
    constructor(public readonly kind: u64, public readonly owner: u64, public readonly source: u64,
                public readonly stacks: u64, public readonly expires: u64, public readonly sign: u64,
                public readonly strength: u64) {}
}

export class Buff {
    constructor(public readonly id: u64) {}
    valid(): boolean { return read(0x302, this.id) === 1; }
    info(): BuffInfo | undefined {
        const data: u64[] = [this.id, 0, 0, 0, 0, 0, 0];
        if (__builtin_sys(0x303, data) !== 0) return undefined;
        return new BuffInfo(data[0], data[1], data[2], data[3], data[4], data[5], data[6]);
    }
}
