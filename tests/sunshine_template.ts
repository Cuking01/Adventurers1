import { arbitrate } from "../sdk/templates/arbiter";
import { choose } from "../sdk/templates/sunshine";
import { Policy, Team } from "../sdk/ts/team";

const team = new Team([new Policy(choose, 0)]);
export function decide(): void {
    arbitrate(team)?.commit();
}
