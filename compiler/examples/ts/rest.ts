interface Score {
    total(base:number, ...points:number[]):number;
}

class Points implements Score {
    data:number[];
    constructor(...values:number[]) {
        this.data=values;
    }
    total(base:number,...points:number[]) {
        const xs=[...this.data,...points];
        return xs.reduce((sum,n)=>sum+n,base);
    }
}

class Bonuses extends Points {}

function gather<T>(...values:T[]):T[] {
    return values;
}

function scale(start=1,...points:number[]) {
    return points.reduce((acc,value)=>acc*value,start);
}

export function decide() {
    const data=gather(1,2,3);
    const copy=gather(...data);
    copy[0]=9;
    if(data[0]!==1 || gather<number>().length!==0) return -1;
    const times:(start?:number,...more:number[])=>number=scale;
    if(times()!==1 || times(undefined,2,3,...data)!==36) return -2;
    const count:(...xs:number[])=>number=(...xs)=>xs.length;
    if(count(1,...data,7)!==5) return -3;
    const hero:Score=new Bonuses(4,...data);
    data[1]=0;
    return hero.total(18,...copy);
}
