type Team = {lead:{hp:number, mp?:number}, bonus:number[]};

function score(team:Team) {
    const {lead:{hp: health, mp=4}, bonus:[base,,extra]} = team;
    return health + mp + base + extra;
}

export function decide(){
    const entries = [{n:1},{n:2}];
    let counter=0;
    for (const {n:points} of entries) counter+=points;
    return score({lead:{hp:30},bonus:[2,40,3]})+counter;
}
