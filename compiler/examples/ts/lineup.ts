import { score as rank } from "./score";

let calls = 0;

function init(): void {
    calls = 10;
}

export function decide(hp: number) {
    return ++calls + rank(hp, 2);
}
