const inputs=[-Infinity,-Number.MAX_VALUE,-9007199254740991,-8,-1.5,-0.5000000000000001,-0.5,
              -0.49999999999999994,-Number.MIN_VALUE,-0,0,Number.MIN_VALUE,0.49999999999999994,
              0.5,1.5,Number.MAX_SAFE_INTEGER,Number.MAX_VALUE,Infinity,NaN];

function classify(x:number){
    if(Number.isNaN(x))return 1;
    if(x===Infinity)return 2;
    if(x===-Infinity)return 3;
    if(Object.is(x,-0))return 4;
    if(x===0)return 5;
    if(x>100)return 6;
    if(x< -100)return 7;
    if(x>0)return 8+x;
    return 9-x;
}

export function decide(){
    let digest=0;
    for(const x of inputs){
        const terms=[Math.round(x),Math.floor(x),Math.trunc(x),Math.ceil(x),Math.sign(x),
                     Math.abs(x),Math.sqrt(x),x%3,Math.min(x,0),Math.max(x,-0)];
        for(const value of terms) digest=(digest*97+Math.trunc(classify(value)*10))%1000000007;
    }
    return digest;
}
