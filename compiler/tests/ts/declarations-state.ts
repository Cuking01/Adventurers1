// Each exported binding keeps its own identity, including pattern members.
export let turn=0, [left,right]:[number,number]=[2,3], {base:offset}={base:left+right};
export const first=turn, {delta}={delta:offset-left}, advance=()=>++turn;
const x=right+delta, [extra]=[x+1];
export {extra};
