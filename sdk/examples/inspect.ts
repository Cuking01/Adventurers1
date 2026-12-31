// Run this example on the red side of --mixed with --script-log enabled.
import { Hero } from "../ts/hero";
import { Copper } from "../ts/heroes/copper";
import { tick, random64 } from "../ts/battle";
import { enemy } from "../ts/query";
import { debug, text, signed, unsignedValue, floatValue } from "../ts/debug";
import { Team, ProposalRank, Policy } from "../ts/team";

function attack(hero: Hero): ProposalRank | undefined {
    const kind = hero.type()!;
    const skill = hero.skill((kind << 3) | 1);
    if (skill.propose(enemy) !== 0) return undefined;
    return new ProposalRank(1);
}

const team = new Team([new Policy(attack, 2), new Policy(attack, 1), new Policy(attack, 0)]);
let first = true;

export function decide(): void {
    if (first) {
        first = false;
        const guard = new Copper(0);
        const bars = guard.resources()!;
        const stats = guard.stats()!;
        const info = guard.sword().info()!;
        const buffs = guard.buffs()!;
        debug(text("王者铜 HP="), floatValue(bars.hp), text(" armor="), floatValue(stats.armor),
              text(" buffs="), unsignedValue(u64(buffs.length)), text(" CD="), floatValue(info.initialCooldown),
              text(" tick="), unsignedValue(tick()), text(" random="), unsignedValue(random64()),
              text(" signed="), signed(-1));
    }
    team.select()?.commit();
}
