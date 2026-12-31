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
    'list_missing': ('function f(){const a=1,b:number;}', 'binding requires an initializer'),
    'list_late': ('function f(){const n=3;{let a=n,n=2;return a;}}', 'before initialization'),
    'list_pattern_late': ('function f(){const [a=b]=[undefined],b=2;return a;}', 'before initialization'),
    'list_duplicate': ('function f(){let a=1,{x:a}={x:2};}', 'duplicate binding'),
    'list_const': ('function f(){const a=1,b=a+1;++b;}', 'cannot assign to const binding'),
    'list_type': ('function f(){const n=1,t:string=n;}', 'cannot assign'),
    'list_loop_late': ('function f(){const n=1;for(let i=n,n=2;i<n;i++){} }', 'before initialization'),
    'list_loop_exit': ('function f(){for(let i=0,n=2;i<n;i++){}return n;}', 'unknown binding'),
    'list_for_of': ('function f(xs:number[]){for(const x,y of xs){} }', 'for-of requires a single binding'),
    'list_for_of_pattern': ('function f(xs:number[][]){for(const [a,b],c of xs){} }',
                            'for-of requires a single binding'),
    'list_for_of_init': ('function f(xs:number[]){for(let x=1 of xs){} }', 'for-of binding cannot have'),
    'list_loop_update': ('function f(){for(let i=0,j=1;i<j;i++,j="x"){} }', 'cannot assign'),
    'split_separator': ('function f(s:string){return s.split(1);}', 'cannot assign'),
    'split_limit': ('function f(s:string){return s.split(",", null);}', 'cannot assign'),
    'split_result': ('function f(s:string){s.split(",")[0] = 42;}', 'cannot assign'),
    'pad_width': ('function f(s:string){return s.padStart("3");}', 'cannot assign'),
    'pad_fill': ('function f(s:string){return s.padEnd(2, 1);}', 'cannot assign'),
    'replace_pattern': ('function f(s:string){return s.replace(1, "2");}', 'cannot assign'),
    'replace_missing': ('function f(s:string){return s.replaceAll("a");}', 'wrong number of arguments'),
    'protected_external': ('class A{protected n=1;} function f(){return new A().n;}', 'protected member'),
    'protected_base': ('class A{protected n=1;} class B extends A{f(a:A){return a.n;}}',
                       'protected member'),
    'protected_sibling': ('class A{protected f(){return 1;}} class B extends A{} '
                          'class C extends A{read(b:B){return b.f();}}', 'protected member'),
    'protected_getter': ('class A{protected get n(){return 1;}} function f(a:A){return a.n;}',
                         'protected member'),
    'protected_override': ('class A{f(){return 1;}} class B extends A{protected override f(){return 2;}}',
                           'override signature mismatch'),
    'protected_shape': ('interface X{f():number;} class A{protected f(){return 1;}} '
                        'function test(a:A):X{return a;}', 'cannot assign'),
    'protected_constructor': ('class A{protected constructor(){}} class B extends A{} '
                              'function f(){return new B();}', 'protected member'),
    'private_constructor': ('class A{private constructor(){}} class B extends A{}', 'private constructor'),
    'private_subclass': ('class A{private n=1;} class B extends A{f(){return this.n;}}', 'private member'),
    'iterator_counter': ('function f(m: Map<number,number>){return m.iterating;}', 'private member'),
    'iterator_open': ('function f(m: Set<number>){return __tsOpenSet(m);}', 'unknown function'),
    'iterator_callback': ('function f(s: Set<number>){return Array.from(s,(x:string)=>x.length);}',
                          'cannot assign'),
    'iterator_entry': ('function f(m: Map<number,string>){for(const [k,v] of m){v.push(k);}}',
                       'unknown method'),
    'with_missing': ('function f(a: number[]){return a.with(1);}', 'wrong number of arguments'),
    'with_value': ('function f(a: readonly number[]){return a.with(-1, "bad");}', 'cannot assign'),
    'with_index': ('function f(a: number[]){return a.with(undefined, 1);}', 'cannot assign'),
    'splice_insert': ('function f(a: readonly number[]){return a.toSpliced(0, 0, "x");}', 'cannot assign'),
    'splice_count': ('function f(a: number[]){return a.toSpliced(0, undefined, 2);}', 'cannot assign'),
    'reverse_arg': ('function f(a: string[]){return a.toReversed(1);}', 'wrong number of arguments'),
    'default_class_late': ('const n=1;export default Hero;class Hero{}', 'class used before its declaration'),
    'default_class_twice': ('class Hero{}export default Hero;export {Hero as default};', 'duplicate export'),
    'recheck_empty_tag': ('function f(x:{kind:"hit"}|{kind:"wait"}|null){'
                          'const set=()=>{x={kind:"hit"};};if(x!==null)return 0;set();'
                          'return x?.kind==="hit"?42:0;}', 'optional chain has no value type'),
    'recheck_readonly': ('function f(x:{score:number|null}){const view:Readonly<{score:number|null}>=x;'
                         'if(view.score===null)return;x.score=null;if(view.score===null)view.score=1;}',
                         'cannot assign to readonly field'),
    'recheck_union': ('function f(x:{kind:"hit";score:number}|{kind:"wait";time:number}|null){'
                      'const set=()=>{x={kind:"wait",time:1};};if(x?.kind!=="hit")return 0;set();'
                      'return x?.time??42;}', "no property 'time'"),
    'nullable_view': ('interface Item{score:number}class A{score=1;}'
                      'function f(xs:(A|null)[]):readonly Item[]{return xs;}', 'cannot assign'),
    'predicate_subject': ('function f(x:string|number): y is string{return typeof x==="string";}',
                          'type predicate requires'),
    'predicate_target': ('function f(x:string|number): x is boolean{return typeof x==="number";}',
                         'type predicate does not match'),
    'predicate_rest': ('function f(...values:number[]):values is number[]{return true;}',
                       'type predicate requires'),
    'predicate_missing': ('interface Query{usable(x:number|undefined): missing is number;}',
                          'type predicate requires'),
    'predicate_interface': ('interface Query{test(v:number|string):v is boolean;}',
                            'cannot assign'),
    'predicate_override': ('class A{test(x:string|number):x is number{return typeof x==="number";}}'
                           'class B extends A{override test(x:string|number):boolean{return true;}}',
                           'override signature mismatch'),
    'predicate_position': ('interface Q{test(x:number|null,y:number|null):x is number;}'
                           'class C implements Q{test(x:number|null,y:number|null):y is number{'
                           'return y!==null;}}', 'cannot assign'),
    'predicate_opposite': ('interface Q{test(x:number|string):x is number;}'
                           'class C implements Q{test(x:number|string):x is string{'
                           'return typeof x==="string";}}', 'cannot assign'),
    'filter_type': ('function f(xs:(string|number)[]){'
                    'return xs.filter<number>((x,i):x is string=>typeof x==="string");}',
                    'type argument does not match the predicate'),
    'filter_index': ('function f(xs:(number|undefined)[]){return xs.filter<number>('
                     '(x,i:number|undefined):i is number=>i!==undefined);}', 'expected a type predicate'),
    'filter_source': ('function f(xs:(number|undefined)[]){const values:number[]=xs.filter('
                      '(x,i,all:(number|undefined)[]|undefined):all is (number|undefined)[]=>'
                      'all!==undefined);}', 'cannot assign'),
    'filter_readonly': ('function f(xs:readonly (number|undefined)[]){return xs.filter('
                        '(x,i,all)=>{all[i]=undefined;return x!==undefined;});}', 'readonly'),
    'find_type': ('function f(xs:(string|number)[]){'
                  'return xs.findLast<string>((x,i):boolean=>typeof x==="string");}',
                  'expected a type predicate'),
    'upstream_truthy': ('function f(xs:(number|null)[]){const clean:number[]=xs.filter(x=>!!x);}',
                        'cannot assign'),
    'test_explicit': ('function isValue(x:number|null):boolean{return x!==null;}'
                      'function f(xs:(number|null)[]){const a:number[]=xs.filter(isValue);}', 'cannot assign'),
    'test_mutation': ('function f(xs:(number|null)[]){const a:number[]=xs.filter(x=>{x=1;'
                      'return x!==null;});}', 'cannot assign'),
    'test_partial': ('function f(xs:(number|string)[]){const a:string[]=xs.filter(x=>'
                     'typeof x==="string"&&x.length>0);}', 'cannot assign'),
    'callback_parameter': ('class A{x=0;} class B extends A{y=1;} function narrow(b:B):A{return b;}'
                           'const run:(a:A)=>A=narrow;', 'cannot assign'),
    'callback_result': ('class A{x=0;} class B extends A{y=1;} function wide(b:A):A{return b;}'
                        'const run:(a:B)=>B=wide;', 'cannot assign'),
    'readonly_field': ('class A{x=0;} class B extends A{y=1;} interface T{readonly a:B}'
                       'function f(a:A){const item={a};const view:T=item;}', 'cannot assign'),
    'label_missing': ('function f(){for(;;)break missing;}', 'unknown label'),
    'label_noloop': ('function f(){outer:{for(;;)continue outer;}}', 'requires a loop label'),
    'label_duplicate': ('function f(){a:for(;;){a:while(true)break;}}', 'duplicate label'),
    'label_closure': ('function f(){a:for(;;){const run=()=>{break a;};}}', 'unknown label'),
    'label_return': ('function f(n:number):number{a:for(;;){for(;;){if(n)break a;return 42;}}}',
                     'fall through'),
    'upstream_increment': ('function f(){let next:string|number="";for(let i=0;i<10;i=next){'
                           'if(i===5){next="bad";continue;}next=i+1;}}', 'cannot assign'),
    'switch_duplicate': ('function f(n:number){switch(n){case 1:const x=1;break;case 2:const x=2;break;}}',
                         'duplicate binding'),
    'switch_shadow': ('function f(n:number){const x=1;switch(n){case 1:return x;case 2:const x=2;return x;}}',
                      'before initialization'),
    'inherited_conflict': ('interface A{x:number} interface B{x():number} interface C extends A,B{}',
                           'inherited method conflicts'),
    'super_field': ('class A{x=1;} class B extends A{read(){return super.x;}}', 'instance field'),
    'constructor_capture': ('class C{x:number=n;constructor(n:number){}}', 'constructor locals'),
    'for_first': ('function f(x:string|null){for(let i=0;i<1;x="hi"){return x.length;}return 0;}',
                  'no property'),
    'do_first': ('function f(x:string|null){do{x.length;}while((x="hi").length);}', 'no property'),
    'expression_name': ('function f(){const g=function inner(){return 1;};return inner();}',
                        'unknown function'),
    'expression_self': ('function f(){const g=function inner():number{inner=()=>0;return 1;};}',
                        'const binding'),
    'alias_super': ('class A{} type Base=A;class B extends Base{}', 'class constructor'),
    'mapped_readonly': ('function f(x:Readonly<{n:number}>){x.n=0;}', 'readonly'),
    'mapped_pick': ('type T=Pick<{x:number},"y">;', 'no public data property'),
    'mapped_required': ('function f(){const x:Required<{a?:number}>={};}', 'cannot assign'),
    'mapped_index': ('type T=[number,string][3];', 'expected a valid constant tuple index'),
    'mapped_key': ('function f(){const key:keyof {a:number;b:number}="c";}', 'cannot assign'),
    'mapped_duplicate': ('function f(){const x={"n":1,n:2};}', 'duplicate field'),
    'from_mapper': ('function f(){return Array.from([1],(s:string)=>s.length);}', 'cannot assign'),
    'from_scalar': ('function f(){return Array.from(42);}', 'spread requires an array'),
    'spread_push': ('function f(a:number[]){a.push(...["x"]);}', 'cannot assign'),
    'imul_arity': ('function f(){return Math.imul(1);}', 'wrong number of arguments'),
    'imul_text': ('function f(){return Math.imul(1, "2");}', 'cannot assign'),
    'clz32_bool': ('function f(){return Math.clz32(true);}', 'cannot assign'),
    'spread_math': ('function f(a:string[]){return Math.min(...a);}', 'cannot assign'),
    'chain_nullable': ('function f(x:{a:string|null}|null){if(x?.a!==null)return x.a;return "";}', 'no property'),
    'chain_absent': ('function f(x:{a?:string}|undefined){if(x?.a===undefined)return x.a;return "";}',
                     'no property'),
    'chain_typeof': ('function f(x:{a?:string}|undefined){if(typeof x?.a==="undefined")return x.a;return "";}',
                     'no property'),
    'chain_skipped': ('function f(cb:((v:string|null)=>void)|undefined,x:string|null){'
                      'cb?.(x="yes");return x.length;}', 'no property'),
    'nullish_comparison': ('function f(x:string|null|undefined,y:null|undefined){if(x!==y)return x.length;}',
                           'no property'),
    'rest_bad_type': ('function f(...xs:number){return xs;}', 'rest parameter requires an array'),
    'rest_not_last': ('function f(...xs:number[],n:number){return n;}', 'rest parameter must be last'),
    'rest_optional': ('function f(...xs?:number[]){return xs;}', 'rest parameter cannot be optional'),
    'rest_default': ('function f(...xs:number[]=[]){return xs;}', 'rest parameter cannot have a default'),
    'rest_signature': ('function f(){const x:(...xs:number[])=>number=(a:number[])=>a.length;}',
                       'cannot assign'),
    'rest_element': ('function f(...xs:number[]){return xs;} const x=f(1,"hi");', 'cannot assign'),
    'join_separator': ('function main(){return ["a"].join(null).length;}', 'cannot assign'),
    'binding_optional': ('function f({x}?:{x:number}){return x;}', 'cannot be optional'),
    'binding_excluded': ('function f({x,...rest}:{x:number;y:number}){return rest.x;}', 'no property'),
    'binding_shadow': ('function f({x}:{x:number},x:number){return x;}', 'duplicate binding'),
    'binding_late': ('function f(x:number=y,{y}:{y:number}){return x;}', 'before initialization'),
    'logical_readonly': ('function f(x:{readonly p?:number}){x.p??=2;}', 'readonly'),
    'logical_type': ('function f(x:{n?:number}){x.n||="s";}', 'cannot assign'),
    'logical_write': ('function f(a:number|undefined){let x:string|null="s";'
                      'a??(x=null); return x.length;}', 'no property'),
    'interface_instance': ('interface T{x:number} function f(x:T){return x instanceof T;}', 'class constructor'),
    'invalid_instance': ('class A{} function f(x:number){return x instanceof A;}', 'object operand'),
    'const_field': ('function main(){const x={a:{b:1}} as const; x.a.b=2;}', 'readonly'),
    'const_tuple': ('function main(){const x=[1,2] as const; x[0]=2;}', 'readonly'),
    'const_variable': ('function main(){const x=1;return x as const;}', 'requires a literal'),
    'excess_satisfies': ('function main(){const x={a:1,b:2} satisfies {a:number};}', 'excess property'),
    'invalid_satisfies': ('function main(){const x={a:1} satisfies {a:string};}', 'cannot assign'),
    # Adapted and modified from Microsoft TypeScript v5.9.3 under Apache-2.0.
    # Source paths, Git blobs and license in corpus/typescript.
    'upstream_rest': ('function foo(a:string,...b:number[]){} foo();','wrong number'),
    'upstream_pick': ('interface T{a:number;b:number;c:number} '
                      'function f(x:Pick<T,"a"|"c">){return x.b;}', 'no property'),
    'upstream_variance': ('class Parent{a=1;}class Child extends Parent{b=2;}'
                          'function f(xs:Parent[]){const ys:ReadonlyArray<Child>=xs;}', 'cannot assign'),
    'upstream_generic': ('function pair<T>(obj:{x:T,y:T},z:T){return z;}'
                         'const result=pair<number>({x:3,y:""},4);', 'cannot assign'),
    'upstream_inherited': ('class C{p=0;}class D extends C{constructor(public p?:number){super();}}',
                           'duplicate or incompatible'),
    'upstream_null': ('function f(x:{v:number|null}){const absent:null=null;'
                      'if(x.v===absent){const n:number=x.v;}}', 'cannot assign'),
    'changed_parent': ('function f(x:{a?:{b:string|null}}){if(x.a && x.a.b!==null){'
                       'x.a={b:null};return x.a.b.length;}return -1;}', 'no property'),
    'changed_field': ('function f(x:{a:string|null}){if(x.a!==null){'
                      'x.a=null;return x.a.length;}return -1;}', 'no property'),
    'changed_root': ('function f(x:{a?:string}){if(x.a){x={};return x.a.length;}return -1;}', 'no property'),
    'late_default': ('function main(x:number=y,y=2){return x;}', 'before initialization'),
    'self_default': ('function main(x:number=x){return x;}', 'before initialization'),
    'optional_default': ('function main(x?:number=2){return x;}', 'optional marker'),
    'optional_required': ('function main(x?:number,y:number){return y;}', 'required parameter'),
    'interface_default': ('interface A{f(x:number=2):number;}', 'interface cannot'),
    'required_closure': ('function main(){const fn: (x?:number)=>number = (x:number)=>x;return fn();}',
                         'cannot assign'),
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
