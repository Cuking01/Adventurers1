import { leader } from "./shared";
export interface Stats { hp:number }

// This module is reached exclusively by a type import. Its initializer
// must not mutate the shared state of the running program.
leader.hp=0;
