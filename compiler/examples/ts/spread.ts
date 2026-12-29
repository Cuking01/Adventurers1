interface Stats { value:number }

function scores(items:readonly Stats[]) {
    const duplicate = items.flatMap(stat=>[stat,stat]);
    const [first,...rest]=duplicate;
    first.value++;
    return rest.reduce((sum,x)=>sum+x.value,0);
}

export function decide() {
    const array=[1,2];
    const moved=[...array,array.push(4),...array];
    if (moved.length!==6 || moved[2]!==3 || moved[5]!==4) return -1;
    const combined = array.concat([5],array.push(6));
    if (combined.length!==6 || combined[3]!==6) return -2;
    const pair:[number,number]=[1,2];
    if ([...pair,...pair].length!==4 || [[1],[2,3]].flat().length!==3) return -3;
    if (Array.from("abc")[2]!=="c") return -4;
    return scores([{value:1},{value:20}]);
}
