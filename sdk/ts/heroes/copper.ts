import { Hero } from "../hero";
import { Skill } from "../skill";
import { Buff } from "../buff";

export const CopperId: u64 = 0x101;
export class Copper extends Hero {
    passive(): Skill { return this.skill((CopperId << 3) | 0); }
    sword(): Skill { return this.skill((CopperId << 3) | 1); }
    charge(): Skill { return this.skill((CopperId << 3) | 2); }
    taunt(): Skill { return this.skill((CopperId << 3) | 3); }
    gale(): Skill { return this.skill((CopperId << 3) | 4); }
    fortitude(): Buff | undefined { return this.find(0x10100, this.id); }
    armorBreak(target: Hero): Buff | undefined { return target.find(0x10102, this.id); }
}
