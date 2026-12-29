interface Stats {
    hp:number;
    mp:number;
    label?:string;
}

type Category=Exclude<keyof Stats,"label">;
type Scores=Record<Category,number>;
type Patch=Partial<Pick<Stats,Category>>;
type Present=Required<Stats>;
type Damage=Extract<Stats["hp"|"label"],number>;

interface Hero extends Readonly<Omit<Stats,"label">> {
    tag:string;
}

type Score=(v:Readonly<Scores>,k:keyof Scores)=>Damage;
function score(args:Parameters<Score>):ReturnType<Score> {
    return args[1]==="hp" ? args[0].hp : args[0].mp;
}

function evaluate(hero:Hero,patch:Patch){
    const name:NonNullable<Stats["label"]>=hero.tag;
    return (patch.hp??hero.hp)+(patch.mp??hero.mp)+name.length;
}

export function decide(){
    const stats:Present={hp:30,mp:7,label:"ok"};
    const hero:Hero={hp:stats.hp,mp:stats.mp,tag:stats.label};
    const amount:ReturnType<Score>=score([stats,"hp"]);
    if(amount!==30 || score([stats,"mp"])!==7)return -1;
    const bonus:Record<"cold-damage"|"火",number>={"cold-damage":2,火:4};
    const {"cold-damage":cold}=bonus;
    if(cold!==2 || bonus["火"]!==4)return -2;
    return evaluate(hero,{mp:10});
}
