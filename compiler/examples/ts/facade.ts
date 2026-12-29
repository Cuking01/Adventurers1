import type { Stats } from "./model";
import { leader, next, count } from "./shared";
import "./prepare";

export type { Stats as View };
export { count as rounds } from "./shared";

export default function evaluate(){
    const hero:Stats=leader;
    next();
    return hero.hp+count;
}
export { evaluate as run };
