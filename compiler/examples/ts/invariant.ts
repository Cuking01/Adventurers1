interface Counter {
    score:number;
    step(i:number):number;
}

class First implements Counter {
    score=1;
    step(i:number){return 1;}
}
class Second implements Counter {
    pad=10;
    score=1;
    other(){return this.pad;}
    step(i:number){return 2;}
}

function run(view:Counter, turns:number) {
    for (let i=0; i<turns; ++i)
        view.score+=view.step(i);
    return view.score;
}

export function decide() {
    const a=new First();
    const b=new Second();
    run(a,64);
    run(b,64);
    return a.score+b.score;
}
