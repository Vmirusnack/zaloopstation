/* ============ Cosmix in WebAssembly: the same DSP as the app and the VST3, running in an AudioWorklet ============
   Used when there is no native engine (browser, phone). Source: wasm/cxw.js, built into index.html by wasm/embed.py. */
const CXW_B64='__B64__';
const CXW={bytes:null,nodes:new Set(),id:0,err:''};
function cxwEngine(APr,reg,sr,now){
  class CX extends APr{
    constructor(o){
      super();this.q=[];this.owner={};this.ids={};this.f=null;this.dead=false;this.said=false;
      try{
        const mod=new WebAssembly.Module(o.processorOptions.wasm),imp={};let mem=null;
        WebAssembly.Module.imports(mod).forEach(i=>{(imp[i.module]=imp[i.module]||{})[i.name]=i.name==='random_get'?(p,n)=>{new Uint8Array(mem.buffer,p,n).fill(7);return 0}:()=>0});
        const ins=new WebAssembly.Instance(mod,imp);this.e=ins.exports;mem=this.mem=this.e.memory;if(this.e._initialize)this.e._initialize();
        this.h=this.e.cx_create(sr);this.kp=this.e.cx_alloc(160);
      }catch(err){this.dead=true;this.port.postMessage({err:String(err&&err.message||err)})}
      this.port.onmessage=m=>{try{this.msg(m.data)}catch(err){this.port.postMessage({err:String(err&&err.message||err)})}};
      this.port.postMessage({ready:!this.dead});
    }
    set(k,v){const b=new Uint8Array(this.mem.buffer,this.kp,160),n=Math.min(k.length,150);for(let i=0;i<n;i++)b[i]=k.charCodeAt(i);b[n]=0;this.e.cx_set(this.h,this.kp,v)}
    msg(d){
      if(this.dead)return;const e=this.e;
      if(d.p)for(const kv of d.p)this.set(kv[0],kv[1]);
      if(d.tb!==undefined){const a=d.data,bytes=a.length*4,p=e.cx_alloc(bytes);new Float32Array(this.mem.buffer,p,a.length).set(a);e.cx_table(this.h,d.tb,p,a.length);e.cx_free(p)}
      if(d.ev){const ev=d.ev;let i=this.q.length;while(i>0&&this.q[i-1].t>ev.t)i--;this.q.splice(i,0,ev)}
      if(d.kill!==undefined){this.q=this.q.filter(x=>x.id!==d.kill);const p=this.ids[d.kill];if(p!==undefined){if(this.owner[p]===d.kill){e.cx_note_off(this.h,p);delete this.owner[p]}delete this.ids[d.kill]}}
      if(d.panic){this.q=[];this.owner={};this.ids={};e.cx_all_off(this.h)}
    }
    apply(ev){
      const e=this.e;
      if(ev.on){this.owner[ev.p]=ev.id;this.ids[ev.id]=ev.p;e.cx_note_on(this.h,ev.p,ev.v)}
      else{if(this.owner[ev.p]===ev.id){e.cx_note_off(this.h,ev.p);delete this.owner[ev.p]}delete this.ids[ev.id]}
    }
    process(ins,outs){
      const out=outs[0];if(!out||!out[0])return true;const L=out[0],R=out[1]||out[0],N=L.length;if(this.dead)return true;
      const t0=now(),e=this.e;let pos=0;
      while(pos<N){
        while(this.q.length&&Math.round((this.q[0].t-t0)*sr)<=pos)this.apply(this.q.shift());
        let end=N;if(this.q.length)end=Math.min(N,Math.round((this.q[0].t-t0)*sr));
        const n=end-pos;if(n<=0)continue;
        const pl=e.cx_render(this.h,n)>>2,pr=e.cx_right(this.h)>>2;
        if(!this.f||this.f.buffer!==this.mem.buffer)this.f=new Float32Array(this.mem.buffer);
        L.set(this.f.subarray(pl,pl+n),pos);if(R!==L)R.set(this.f.subarray(pr,pr+n),pos);pos=end;
      }
      if(!this.said){this.said=true;this.port.postMessage({alive:1})}
      return true;
    }
  }
  reg('cosmix-wasm',CX);
}
const CXW_WK='('+cxwEngine.toString()+')(AudioWorkletProcessor,registerProcessor,sampleRate,()=>currentTime);';
function cxwBytes(){if(!CXW.bytes){const s=atob(CXW_B64),u=new Uint8Array(s.length);for(let i=0;i<s.length;i++)u[i]=s.charCodeAt(i);CXW.bytes=u}return CXW.bytes}
function loadCxw(ctx){
  if(ctx._cxwP)return ctx._cxwP;
  if(!ctx.audioWorklet||typeof AudioWorkletNode==='undefined'||typeof WebAssembly==='undefined'){CXW.err='this browser has no AudioWorklet or WebAssembly';return ctx._cxwP=Promise.resolve(false)}
  let p;try{const url=URL.createObjectURL(new Blob([CXW_WK],{type:'application/javascript'}));p=ctx.audioWorklet.addModule(url).finally(()=>URL.revokeObjectURL(url))}catch(e){p=Promise.reject(e)}
  p=p.catch(()=>ctx.audioWorklet.addModule('data:application/javascript;base64,'+btoa(unescape(encodeURIComponent(CXW_WK)))));
  return ctx._cxwP=p.then(()=>{ctx._cxw=true;return true}).catch(e=>{CXW.err=String(e&&e.message||e);console.warn('Cosmix WebAssembly worklet did not load',e);return false});
}
function cxwAttach(t){
  const ch=t.ch;if(!ch||!ac||!ac._cxw||ch.cxn||EB.avail())return;
  let n;try{n=new AudioWorkletNode(ac,'cosmix-wasm',{numberOfInputs:0,numberOfOutputs:1,outputChannelCount:[2],processorOptions:{wasm:cxwBytes()}})}catch(e){CXW.err=String(e&&e.message||e);return}
  n._t=t;n._last={};n._tb=[null,null,null,null];n._ready=false;
  n.port.onmessage=e=>{const d=e.data||{};if(d.ready)n._ready=true;if(d.err){CXW.err=d.err;console.warn('Cosmix WASM error',d.err);try{toast('Cosmix (browser engine): '+d.err)}catch(x){}}if(d.alive)n._alive=true;if(typeof EB.paint==='function')EB.paint()};
  n.connect(ch.in);ch.cxn=n;CXW.nodes.add(n);cxwSync(t);
}
function cxwSync(t){
  const n=t.ch&&t.ch.cxn;if(!n)return;
  const full=lsFull(t),ch=[];for(const k in full){const v=+full[k];if(n._last[k]!==v){n._last[k]=v;ch.push([k,v])}}
  if(ch.length)n.port.postMessage({p:ch});
  for(let i=0;i<4;i++){const u=S.lsUser&&S.lsUser[i],key=u?u.b64:null;
    if(n._tb[i]!==key){n._tb[i]=key;if(u&&u.b64){try{const s=atob(u.b64),b=new Uint8Array(s.length);for(let j=0;j<s.length;j++)b[j]=s.charCodeAt(j);const f=new Float32Array(b.buffer,0,b.length>>2);n.port.postMessage({tb:i,data:f})}catch(e){}}}}
}
function cxwTick(){
  if(EB.avail()||!ac||!ac._cxw)return;
  CXW.nodes.forEach(n=>{if(!S.tracks.includes(n._t)||n._t.type!=='ls'||!n._t.ch||n._t.ch.cxn!==n){try{n.port.postMessage({panic:1});n.disconnect()}catch(e){}if(n._t.ch&&n._t.ch.cxn===n)n._t.ch.cxn=null;CXW.nodes.delete(n)}});
  S.tracks.forEach(t=>{if(t.type!=='ls'||!t.ch)return;if(!t.ch.cxn)cxwAttach(t);else cxwSync(t)});
}
function cxwAttachAll(){S.tracks.forEach(t=>{if(t.type==='ls')cxwAttach(t)})}
function cxwPanic(){CXW.nodes.forEach(n=>{try{n.port.postMessage({panic:1})}catch(e){}})}
setInterval(cxwTick,90);
function cxwVoice(t,p,when,vel){
  const n=t.ch&&t.ch.cxn;if(!n){if(ac&&Date.now()-(cxwVoice._w||0)>4000){cxwVoice._w=Date.now();toast(CXW.err?'Cosmix (browser engine): '+CXW.err:'Cosmix is loading…')}return null}
  cxwSync(t);const id=++CXW.id,v=Math.max(.01,vel/127);
  n.port.postMessage({ev:{t:Math.max(when,ac.currentTime),on:1,id,p,v}});
  const voice={kill(){try{n.port.postMessage({kill:id})}catch(e){}voices.delete(voice)},
    off(time){const tt=Math.max(time||0,when,ac.currentTime);n.port.postMessage({ev:{t:tt,on:0,id,p}});setTimeout(()=>voices.delete(voice),Math.max(0,(tt-ac.currentTime)*1000)+4000)}};
  voices.add(voice);return voice;
}
