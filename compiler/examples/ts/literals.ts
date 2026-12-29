interface Unit { hp:number; id:string }
type Edition = { readonly tag:"hit", readonly amount:number } | { readonly tag:"skip" };

function adjust(unit:Unit) {
    const old = {...unit, current: ++unit.hp};
    const next = {...old, id: "B", hp: old.hp + 2};
    if (old.current !== unit.hp || old.hp+1!==unit.hp) return -1;
    return next.hp;
}

export function decide() {
    const edit={tag:"hit", amount:20} as const satisfies Edition;
    const record = {hero:{id:"A",hp:edit.amount},slots:[1,2]} as const;
    const live:Unit = {...record.hero};
    const copy = {...live, bonus:record.slots[1]} satisfies {hp:number;id:string;bonus:number};
    if (copy.bonus!==2 || adjust(live)!==22 || live.hp!==21) return -2;
    return record.hero.hp + adjust({hp:20,id:"B"});
}
