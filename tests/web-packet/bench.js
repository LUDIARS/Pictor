import {createPacketRenderer,loadKernel,RenderPacket} from '/packet/index.js';
import {createWebMeshRenderer} from '/index.js';
const W=1024,H=512;
const I=new Float32Array([1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1]);
const colors=[[.42,.18,.09],[.06,.48,.54],[.12,.22,.50],[.60,.43,.11]];
const now=()=>performance.now();
const check=(v,why)=>{if(!v)throw Error(why);};
function scene(n){
  const cols=Math.ceil(Math.sqrt(n*2)),rows=Math.ceil(n/cols);
  const step=Math.floor(Math.min(1.32*W/cols,1.32*H/rows));
  const size=Math.max(1,Math.floor(step*.55));
  const transforms=new Float32Array(n*4);
  for(let i=0;i<n;i++) {
    const x=(i%cols-(cols>>1))*step, y=(Math.floor(i/cols)-(rows>>1))*step;
    transforms.set([(x+(size%2)*.5)/512,(y+(size%2)*.5)/256,0,size/1024],i*4);
  }
  const groups=colors.map((color,j)=>({
    count:Math.floor(n*(j+1)/4)-Math.floor(n*j/4),
    mesh:{positions:new Float32Array([-1,-2,0,1,-2,0,1,2,0,-1,2,0]),
          colors:new Float32Array([...color,...color,...color,...color]),
          normals:new Float32Array([0,0,1,0,0,1,0,0,1,0,0,1]),
          indices:new Uint32Array([0,1,2,0,2,3]),colorSpace:'linear'}
  }));
  const amount=Math.max(1,Math.floor(n*.01)),start=Math.max(0,Math.floor(rows/2)*cols+Math.floor((cols-amount)/2));
  const rest=transforms.slice(start*4,(start+amount)*4),next=rest.slice();
  for(let i=0;i<amount;i++)next[i*4]+=1/512;
  return {groups,transforms,start,amount,rest,next};
}
const canvas=()=>{const c=document.createElement('canvas');c.width=W;c.height=H;document.body.append(c);return c;};
function glRead(g){
  const a=new Uint8Array(W*H*4),b=a.slice();
  g.readPixels(0,0,W,H,g.RGBA,g.UNSIGNED_BYTE,a);
  for(let i=0;i<H;i++)b.set(a.subarray(i*W*4,(i+1)*W*4),(H-1-i)*W*4);
  check(g.getError()===g.NO_ERROR,'gl readback');return b;
}
function compare(a,b){
  let changed=0,max=0,sum=0;
  for(let i=0;i<a.length;i+=4) {
    let d=0;for(let j=0;j<4;j++){let e=Math.abs(a[i+j]-b[i+j]);d=Math.max(d,e);sum+=e;}
    max=Math.max(max,d);if(d)changed++;
  }
  return {changed,max,mae:sum/a.length};
}
async function legacy(s){
  const c=canvas(),r=await createWebMeshRenderer(c,{antialias:false});
  r.setLighting({sky:[1,1,1],ground:[1,1,1],hemisphereIntensity:Math.PI,directional:[]});
  r.setSurface({roughness:1,metalness:0});
  const meshes=s.groups.map(g=>r.createMesh(g.mesh));
  const opts={width:W,height:H,viewProjection:I,cameraPosition:new Float32Array([0,0,2])};
  const t=I.slice();const start=now();
  r.beginFrame(opts);
  let i=0;
  s.groups.forEach(({count},j)=>{
    for(let k=0;k<count;k++,i++){
      t[0]=t[5]=t[10]=s.transforms[4*i+3];
      t.set(s.transforms.subarray(i*4,i*4+3),12);
      r.submit({mesh:meshes[j],transform:t});
    }
  });
  r.endFrame();const ms=now()-start;
  const bytes=glRead(c.getContext('webgl2'));r.dispose();c.remove();
  return {ms,bytes};
}
function profileGl(driver){
  const g=driver.g, timer=g.getExtension('EXT_disjoint_timer_query_webgl2');
  const wait=()=>new Promise(resolve=>setTimeout(resolve,1));
  let query;
  return {
    async read(){return glRead(g);},
    start(){if(timer){query=g.createQuery();g.beginQuery(timer.TIME_ELAPSED_EXT,query);}},
    async stop(){
      if(timer)g.endQuery(timer.TIME_ELAPSED_EXT);
      const fence=g.fenceSync(g.SYNC_GPU_COMMANDS_COMPLETE,0);
      g.flush();const end=now()+30000;
      while(g.clientWaitSync(fence,0,0)===g.TIMEOUT_EXPIRED){check(now()<end,'GL fence timeout');await wait();}
      g.deleteSync(fence);check(g.getError()===g.NO_ERROR,'GL frame');
      if(!timer)return null;
      while(!g.getQueryParameter(query,g.QUERY_RESULT_AVAILABLE)){check(now()<end,'timer timeout');await wait();}
      const elapsed=g.getParameter(timer.GPU_DISJOINT_EXT)?null:g.getQueryParameter(query,g.QUERY_RESULT)/1e6;
      g.deleteQuery(query);return elapsed;
    }
  };
}
function profileGpu(driver){
  const d=driver.device,U=GPUBufferUsage;
  const rb=n=>d.createBuffer({size:n,usage:U.COPY_DST|U.MAP_READ});
  let set,resolve,staging;
  if(d.features.has('timestamp-query')){
    set=d.createQuerySet({type:'timestamp',count:4});
    resolve=d.createBuffer({size:32,usage:U.QUERY_RESOLVE|U.COPY_SRC});staging=rb(32);
    driver.computeTimes={querySet:set,beginningOfPassWriteIndex:0,endOfPassWriteIndex:1};
    driver.renderTimes={querySet:set,beginningOfPassWriteIndex:2,endOfPassWriteIndex:3};
  }
  return {
    async read(){
      const tmp=rb(W*H*4+driver.indirect.size);
      const e=d.createCommandEncoder();
      e.copyTextureToBuffer({texture:driver.ctx.getCurrentTexture()},{buffer:tmp,bytesPerRow:4*W},[W,H]);
      e.copyBufferToBuffer(driver.indirect,0,tmp,W*H*4,driver.indirect.size);
      d.queue.submit([e.finish()]);await tmp.mapAsync(GPUMapMode.READ);
      const data=tmp.getMappedRange();
      const a=new Uint8Array(data,0,W*H*4).slice(),cmd=new Uint32Array(data,W*H*4);
      this.visible=0;
      for(let j=1;j<cmd.length;j+=5)this.visible+=cmd[j];
      tmp.unmap();tmp.destroy();return a;
    },
    start(){},
    async stop(){
      if(!set){await d.queue.onSubmittedWorkDone();return null;}
      const e=d.createCommandEncoder();
      e.resolveQuerySet(set,0,4,resolve,0);e.copyBufferToBuffer(resolve,0,staging,0,32);
      d.queue.submit([e.finish()]);await staging.mapAsync(GPUMapMode.READ);
      const t=new BigUint64Array(staging.getMappedRange());
      const ms=Number(t[1]-t[0]+t[3]-t[2])/1e6;staging.unmap();return ms;
    }
  };
}

async function run(s,backend,kernel,iterations,full=false){
  const c=canvas();
  const r=await createPacketRenderer(c,{groups:s.groups,transforms:s.transforms,backend,kernel,instrument:true});
  const d=r.driver,gl=r.backend==='webgl2';
  const timer=gl?profileGl(d):profileGpu(d);
  if(!gl)d.device.pushErrorScope('validation');
  if(!gl)d.device.onuncapturederror=e=>console.error(e.error.message);
  const visible=r.prepare(I);const initialBytes=r.submit();
  // Copy before the next requestAnimationFrame releases the WebGPU canvas.
  const initial=await timer.read();
  const visible0=gl?visible:timer.visible;
  check(initial.some((v,i)=>i%4!==3&&v>0),'blank frame');
  r.write(s.start,s.next);r.prepare(I);r.submit();const moved=await timer.read();
  check(compare(initial,moved).changed>0,'moving range had no effect');
  r.prepare(I);const idleBytes=r.submit();
  const rows=[];
  for(let i=-5;i<iterations;i++){
    const t=now();r.write(s.start,i%2?s.next:s.rest);
    if(full)r.packet.invalidate();
    const t1=now();r.prepare(I);const t2=now();
    timer.start();const t3=now();const bytes=r.submit();const t4=now();
    const gpu=await timer.stop();
    if(i>=0)rows.push({update:t1-t,prepare:t2-t1,submit:t4-t3,gpu,bytes,wait:now()-t4});
  }
  const errors=gl?null:await d.device.popErrorScope();
  check(!errors,errors?.message);
  const stats={backend:r.backend,kernel:r.kernel,full,visible:visible0,initialBytes,idleBytes,rows};
  r.dispose();c.remove();return {initial,moved,stats};
}
function summary(rows){
 const obj={};
 for(const k of Object.keys(rows[0])){
   const a=rows.map(r=>r[k]).filter(x=>x!==null).sort((a,b)=>a-b);
   obj[k]=a.length?[a[Math.ceil(a.length*.5)-1],a[Math.ceil(a.length*.95)-1]]:null;
 }
 return obj;
}
export async function test(n,it,withGPU=true,withLegacy=false){
  const s=scene(n), out={n,width:W,height:H,dirty:s.amount,paths:[]};
  const base=await run(s,'webgl2','scalar',it,true);
  if(withLegacy){
    const old=await legacy(s);out.legacy={ms:old.ms,diff:compare(base.initial,old.bytes)};
  }
  for(const data of [base,await run(s,'webgl2','simd',it),...(withGPU?[await run(s,'webgpu','simd',it)]:[])]){
    const r=data.stats;
    out.paths.push({...r,summary:summary(r.rows),initialDiff:compare(base.initial,data.initial),movingDiff:compare(base.moved,data.moved)});
    check(r.visible===base.stats.visible,'visibility mismatch');
  }
  return out;
}
export async function fallback(){
 const s=scene(1000),c=canvas();
 const r=await createPacketRenderer(c,{...s,load:async k=>k==='simd'?new Uint8Array(0):(await fetch('/packet/scalar.wasm')).arrayBuffer()});
 r.prepare(I);r.submit();const result=[r.backend,r.kernel,r.fallback];r.dispose();c.remove();return result;
}

// Exercise visibility re-entry, a range crossing two texture rows and group
// boundaries, and lifetime checks outside the timing loop.
export async function conformance(){
  const s=scene(1000), paths=[];
  const groups=[{mesh:s.groups[0].mesh,count:249},{mesh:s.groups[1].mesh,count:751}];
  const partial=s.transforms.slice(245*4,535*4);
  for(let i=0;i<partial.length;i+=4)partial[i]+=.25;
  const side=I.slice();side[12]=-3.2;
  const shifted=I.slice();shifted[13]=.15;
  for(const backend of ['webgl2','webgpu']){
    const c=canvas();
    const r=await createPacketRenderer(c,{backend,groups,transforms:s.transforms,instrument:true});
    const timer=backend==='webgl2'?profileGl(r.driver):profileGpu(r.driver);
    const frames=[];
    for(const [idx,m] of [I,side,I,shifted,I].entries()){
      if(idx===3)r.write(245,partial);
      let visible=r.prepare(m);
      const bytes=r.submit();
      const a=await timer.read();visible??=timer.visible;
      frames.push({visible,bytes,a});
    }
    check(frames[1].visible===0,'empty cull');
    check(compare(frames[0].a,frames[2].a).max===0,'re-entry');
    check(compare(frames[0].a,frames[4].a).changed>0,'dirty range spanning texture rows');
    r.dispose();r.dispose();c.remove();
    let ok=false;
    try{r.prepare(I);}catch{ok=true;}
    check(ok,'disposed renderer was accepted');
    paths.push(frames);
  }
  return paths[0].map((f,j)=>{
    const g=paths[1][j],diff=compare(f.a,g.a);
    check(f.visible===g.visible&&diff.max<=1,'cross-backend mismatch');
    return {visible:f.visible,glBytes:f.bytes,gpuBytes:g.bytes,diff};
  });
}
