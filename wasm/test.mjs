// node wasm/test.mjs : renders the same thing through the wasm build and prints the same checksum
import fs from 'node:fs';
const bytes=fs.readFileSync(new URL('./cosmix.wasm',import.meta.url));
let mem;const wasi={fd_write:()=>0,fd_close:()=>0,fd_seek:()=>0,fd_fdstat_get:()=>0,proc_exit:()=>{},environ_get:()=>0,environ_sizes_get:()=>0,clock_time_get:()=>0,random_get:(p,n)=>{new Uint8Array(mem.buffer,p,n).fill(7);return 0},args_get:()=>0,args_sizes_get:()=>0};
const {instance}=await WebAssembly.instantiate(bytes,{wasi_snapshot_preview1:new Proxy(wasi,{get:(t,k)=>t[k]||(()=>0)})});
const e=instance.exports;mem=e.memory;if(e._initialize)e._initialize();
const h=e.cx_create(48000),str=s=>{const b=new TextEncoder().encode(s+'\0'),p=e.cx_alloc(b.length);new Uint8Array(mem.buffer,p,b.length).set(b);return p};
const set=(k,v)=>e.cx_set(h,str(k),v);
set('a_table',2);set('a_pos',.4);set('cut',3000);set('res',.3);set('fx1_type',4);set('l1_rate',3);set('m1_src',1);set('m1_dst',1);set('m1_amt',.5);
e.cx_note_on(h,48,.9);e.cx_note_on(h,55,.8);let sum=0,sq=0,bad=0;
for(let b=0;b<400;b++){if(b===200){e.cx_note_off(h,48);e.cx_note_off(h,55)}const pl=e.cx_render(h,128)>>2,pr=e.cx_right(h)>>2,f=new Float32Array(mem.buffer);for(let i=0;i<128;i++){const l=f[pl+i],r=f[pr+i];if(!isFinite(l)||!isFinite(r))bad++;sum+=l+r;sq+=l*l+r*r}}
console.log(sum.toFixed(6),sq.toFixed(6),'bad',bad,'active',e.cx_active(h));
console.log('memory MB',mem.buffer.byteLength/1048576);
