import { Team } from "../../sdk/ts/team";
import { Hero } from "../../sdk/ts/hero";

export function arbitrate(team: Team): Hero | undefined {
    return team.select();
}
