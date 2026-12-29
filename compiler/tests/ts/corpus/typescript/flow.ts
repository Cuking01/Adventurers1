// Adapted and modified from Microsoft TypeScript compiler tests.
// See README.md for source paths.
// SPDX-License-Identifier: Apache-2.0

const absent: null = null;
function addOne(n: number) { return n+1; }

function nullable(obj: { value:number|null }) {
    let result = 0;
    if (obj.value !== null) result += addOne(obj.value);
    if (obj.value !== absent) result += addOne(obj.value);
    return result;
}

function nested(properties:{ foo?:{ inner?:{ label?:string } } }) {
    if (properties.foo && properties.foo.inner && properties.foo.inner.label)
        return properties.foo.inner.label.length;
    return 0;
}

function sizeOf(item: string | (()=>string)) {
    if ((typeof item) === ("string")) return item.length;
    if (typeof item === "function") return item().length;
    return -1;
}

function truthy(item: number | { value:number } | null) {
    if (typeof item === "object" && item) return item.value;
    return 0;
}

export function decide() {
    if (nullable({value:null}) !== 0 || nullable({value:20}) !== 42) return -1;
    if (nested({}) !== 0 || nested({foo:{inner:{label:"abc"}}}) !== 3) return -2;
    if (sizeOf("abc") !== 3 || sizeOf(()=>"four") !== 4) return -3;
    return truthy({value:42}) + truthy(null) + truthy(1);
}
