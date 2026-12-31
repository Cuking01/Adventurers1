import { Team, Policy } from "../../sdk/ts/team";
import { scout } from "./targets";
import { guard } from "./copper";
import { mage } from "./ice";
import { hunter } from "./sunshine";

const team = new Team([new Policy(guard, 1), new Policy(mage, 0), new Policy(hunter, 1)]);

export function decide(): void {
    scout();
    team.select()?.commit();
}
