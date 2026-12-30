import { Hero } from "../hero";
import { Skill } from "../skill";
import { read, scalar } from "../query";

export const SunshineId: u64 = 0x103;
export class Sunshine extends Hero {
    passive(): Skill { return this.skill((SunshineId << 3) | 0); }
    dagger(): Skill { return this.skill((SunshineId << 3) | 1); }
    assassinate(): Skill { return this.skill((SunshineId << 3) | 2); }
    conceal(): Skill { return this.skill((SunshineId << 3) | 3); }
    hunt(): Skill { return this.skill((SunshineId << 3) | 4); }
    potential(): number | undefined { return scalar(0x1103, this.id, 0); }
    spendLimit(): number | undefined { return scalar(0x1103, this.id, 1); }
    consumedPotential(): number | undefined { return scalar(0x1103, this.id, 2); }
    prey(): u64 | undefined { return read(0x1103, this.id, 3); }
}
