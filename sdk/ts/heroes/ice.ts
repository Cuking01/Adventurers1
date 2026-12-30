import { Hero } from "../hero";
import { Skill } from "../skill";
import { Buff } from "../buff";

export const IceId: u64 = 0x102;
export class Ice extends Hero {
    passive(): Skill { return this.skill((IceId << 3) | 0); }
    staff(): Skill { return this.skill((IceId << 3) | 1); }
    frostBolt(): Skill { return this.skill((IceId << 3) | 2); }
    iceRain(): Skill { return this.skill((IceId << 3) | 3); }
    ultimate(): Skill { return this.skill((IceId << 3) | 4); }
    chill(target: Hero): Buff | undefined { return target.find(0x10200, this.id); }
}
