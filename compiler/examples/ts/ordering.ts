interface Candidate { slot:number; rank:number; }

export function decide() {
    const team: Candidate[] = [
        {slot:1, rank:8},
        {rank:9, slot:2},
        {slot:3, rank:9},
        {rank:5, slot:4}
    ];
    const ranked = team.toSorted((a,b) => b.rank - a.rank);
    if (ranked === team || ranked[0] !== team[1] || ranked[1] !== team[2]) return -1;
    if (team.sort((a,b)=>a.rank-b.rank) !== team || team[0].slot !== 4) return -2;
    const last = ranked.findLast(t=>t.rank===9);
    if (!last || last.slot !== 3 || ranked.findLastIndex(t=>t.rank===9) !== 1) return -3;
    const digits = [1,2,3].reduceRight((n,x)=>n*10 + x);
    if (digits !== 321) return -4;
    const first = ['team', 'alpha', 'front'].sort()[0];
    if (first !== 'alpha') return -5;
    return team[0].slot*10 + ranked[0].slot;
}
