import "./prepare";
import { count as rounds, leader as front, next } from "./shared";

export function decide() {
    next();
    return front.hp + rounds;
}
