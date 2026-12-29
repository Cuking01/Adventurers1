"""Well-formed boundaries checked by both advtsc and strict tsc.

Keep syntax errors separate: tsc may skip all semantic checking when even
one source in the compilation unit has a parse error.
"""

SYNTAX = {
    'reserved_null': ('function main(){ const null=1; return 0; }', 'reserved binding'),
    'reserved_this': ('function main(){ let this=1; return this; }', 'reserved binding'),
    'reserved_if': ('function main(){ let if=42; return 1; }', 'reserved binding'),
    'reserved_true': ('function true(){ return 1; }', 'reserved binding'),
    'legacy_octal': ('function main(){ return 077; }', 'leading zero'),
    'zero_separator': ('function main(){ return 0_0; }', 'leading zero'),
}

TYPES = {
    'reserved_let': ('function let(){return 4;}', 'reserved binding'),
    'self_shadow': ('function main(){const x=1;{const x=x+1;return x;}}', 'before initialization'),
    'early_shadow': ('function main(){const n=1;{const a=n;const n=2;return a;}}', 'before initialization'),
    'declaration_in_if': ('function main(){if(true) const x=1;return 0;}', 'requires a block'),
    'mixed_logical': ('function main(a:boolean){return a??true||false;}', 'parenthesize'),
    'mixed_nullish': ('function main(a:boolean){return a||false??true;}', 'parenthesize'),
    'duplicate_field': ('interface Data{x:number;x:number;} function main(){return 1;}', 'duplicate field'),
    'alias_new': ('class C{x=1;} type T=C; function main(){return new T().x;}', 'class constructor'),
    'shadow_new': ('class C{x=1;} function main(){let C=0;return new C().x;}', 'class constructor'),
    'break_path': ('function main(n:number):number{switch(n){case 0:if(n)break;return 1;default:return 2;}}',
                   'fall through'),
    'readonly_index': ('function main(){const a:readonly number[]=[1];a[0]=1;return a[0];}', 'readonly'),
    'readonly_array': ('function main(){const a:readonly number[]=[1];const b:number[]=a;return b[0];}',
                       'cannot assign'),
    'readonly_tuple': ('function main(){const a:readonly [number]=[1];a[0]=1;return a[0];}', 'readonly'),
    'private_field': ('class C{private n=1;} function main(){return new C().n;}', 'private'),
    'null_access': ('function main(a:string|null){return a.length;}', 'no property'),
    'bare_union': ('function main(a:string|number){return a+3;}', 'narrow'),
    'invalid_closure': ('function main(){const f=(x:number)=>x;return f(false);}', 'cannot assign'),
    'duplicate_parameter': ('function main(a:number,a:number){return a;}', 'duplicate binding'),
}
