type Skill = {kind:"strike";power:number} | {kind:"heal";points:number};
interface Unit { skill?:Skill; focus?:{label?:string; stacks:number|null} }

function score(unit:Unit|null) {
    if(unit?.skill?.kind==="strike") return unit.skill.power;
    if(!unit?.focus?.label) return 0;
    if(unit.focus.stacks===null) return unit.focus.label.length;
    return unit.focus.stacks+unit.focus.label.length;
}

function read(unit:Unit|undefined) {
    if(typeof unit?.focus?.stacks==="number") return unit.focus.stacks;
    return -1;
}

function ready(unit:Unit|null) {
    if(unit?.focus?.stacks==null) return 0;
    return unit.focus.stacks+1;
}

export function decide() {
    const target:Unit={focus:{label:"go",stacks:10}};
    if(read(target)!==10 || read(undefined)!==-1) return -1;
    if(ready(null)!==0 || ready(target)!==11) return -2;
    if(score(null)!==0 || score({})!==0) return -3;
    return score(target)+score({skill:{kind:"strike",power:30}});
}
