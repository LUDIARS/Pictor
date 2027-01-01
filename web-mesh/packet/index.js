// Batch table is immutable. A new table requires a new renderer.
export const preset = 'pictor.packet.ambient.v1';
export async function loadKernel(profile='auto', load=async name=>{
  const response=await fetch(new URL(name+'.wasm',import.meta.url));
  if(!response.ok)throw Error('packet kernel unavailable: '+response.status);
  return response.arrayBuffer();
}){
  if(!['auto','simd','scalar'].includes(profile))throw RangeError('kernel profile');
  let bytes;
  if(profile!=='scalar'){
    bytes=await load('simd');
    if(WebAssembly.validate(bytes)) profile='simd';
    else if(profile==='simd')throw Error('Wasm SIMD128 unavailable');
  }
  if(profile!=='simd'){profile='scalar';bytes=await load('scalar');}
  return {profile, wasm:(await WebAssembly.instantiate(bytes)).instance.exports};
}

function setPlanes(m,p) {
  if(!(m instanceof Float32Array)||m.length!==16||!m.every(Number.isFinite))throw RangeError('viewProjection');
  for(let i=0;i<6;i++){
    const a=i>>1, s=i%2?-1:1, k=i*4;
    for(let j=0;j<4;j++)p[k+j]=m[j*4+3]+s*m[j*4+a];
    const d=Math.hypot(p[k],p[k+1],p[k+2]);
    if(!Number.isFinite(d)||d<1e-12)throw RangeError('finite normalized planes required');
    for(let j=0;j<4;j++)p[k+j]/=d;
  }
}

export class RenderPacket {
  constructor(kernel,groups,transforms){
    if(!Array.isArray(groups)||!groups.length||groups.length>64)throw RangeError('batch count');
    const w=kernel.wasm, mem=w.memory.buffer;
    this.wasm=w;this.profile=kernel.profile;
    this.count=0;
    this.groups=groups.map(({mesh,count})=>{
      if(!Number.isInteger(count)||count<=0||count>w.capacity_limit()-this.count)throw RangeError('instance count');
      const {positions,colors,normals,indices}=mesh;
      if(mesh.colorSpace!=='linear'||colors.some(v=>v<0||v>1)||!positions.length||positions.length%3||![positions,normals,colors].every(a=>
        a instanceof Float32Array && a.length===positions.length && a.every(Number.isFinite))||
        !(indices instanceof Uint32Array)||!indices.length||indices.length%3||
        indices.some(i=>i>=positions.length/3))throw RangeError('invalid indexed mesh');
      let bound=0;
      for(let i=0;i<positions.length;i+=3) {
        bound=Math.max(bound,Math.hypot(positions[i],positions[i+1],positions[i+2]));
        if(Math.hypot(normals[i],normals[i+1],normals[i+2])===0)throw RangeError('invalid normal');
      }
      if(!w.add_batch(count,bound))throw RangeError('batch capacity or radius');
      const first=this.count;this.count+=count;
      return {mesh,first,count,bound};
    });
    this.transforms=new Float32Array(mem,w.transforms(),4*this.count);
    this.ids=new Uint32Array(mem,w.visible_ids(),this.count);
    this.draws=new Uint32Array(mem,w.batches(),4*groups.length);
    this.planes=new Float32Array(mem,w.planes(),24);
    this.matrix=new Float32Array(16);
    this.dirty=new Uint32Array(128);
    this.ranges=0;this.pending=false;
    if(transforms.length!==4*this.count)throw RangeError('initial transforms length');
    this.write(0,transforms);
  }
  write(first,data){
    if(this.pending)throw Error('pending submit');
    const n=data.length/4;
    if(!(data instanceof Float32Array)||!Number.isInteger(n)||!Number.isInteger(first)||
       first<0||first+n>this.count)throw RangeError('transform window');
    if(!n)return;
    for(let j=0;j<data.length;j++)
      if(!Number.isFinite(data[j])||(j%4===3&&data[j]<=0))throw RangeError('finite xyz and positive scale required');
    this.transforms.set(data,first*4);
    this.wasm.update(first,n);
    // Sorted union of half-open ranges. Collapse to full refresh at high fragmentation.
    let end=first+n, a=0;const r=this.dirty;
    while(a<this.ranges&&r[2*a+1]<first)a++;
    let b=a;
    while(b<this.ranges&&r[2*b]<=end){
      first=Math.min(first,r[2*b]); end=Math.max(end,r[2*b+1]); b++;
    }
    if(a===b&&this.ranges===64){this.invalidate();return;}
    r.copyWithin((a+1)*2,b*2,this.ranges*2);
    r[2*a]=first; r[2*a+1]=end; this.ranges+=1+a-b;
  }
  invalidate(){
    this.dirty[0]=0; this.dirty[1]=this.count; this.ranges=1;
  }
  prepare(viewProjection,cpu=true){
    if(this.pending)throw Error('pending submit');
    setPlanes(viewProjection,this.planes);
    this.matrix.set(viewProjection);
    this.visible=cpu?this.wasm.cull():null;
    this.pending=true;
  }
}

export async function createPacketRenderer(canvas,options) {
  const {backend='auto',kernel='auto',load,groups,transforms}=options;
  if(!['auto','webgl2','webgpu'].includes(backend))throw RangeError('backend');
  const p=new RenderPacket(await loadKernel(kernel,load),groups,transforms);
  let driver,reason=null;
  if(backend!=='webgl2'){
    // Request adapter and verify feature limits before claiming a canvas context.
    const {openDevice,WebGpu}=await import('./webgpu.js');
    let device;
    try {device=await openDevice();}
    catch(e){if(backend==='webgpu')throw e;reason=e.message;}
    if(device) {
      try {driver=new WebGpu(canvas,p,device);}
      catch(e){device.destroy();throw e;}
    }
  }
  if(!driver){
    const {WebGl}=await import('./webgl.js');
    driver=new WebGl(canvas,p);
  }
  let disposed=false;
  const live=()=>{if(disposed||driver.lost)throw Error('recreate packet renderer');};
  return {
    backend:driver.name, kernel:p.profile, fallback:reason,
    write(first,data){live();p.write(first,data);},
    prepare(matrix){live();p.prepare(matrix,driver.name==='webgl2');return p.visible;},
    submit(){
      live(); if(!p.pending)throw Error('prepare first');
      const bytes=driver.submit(p);
      p.ranges=0;p.pending=false;
      return bytes;
    },
    dispose(){if(!disposed){driver.dispose();disposed=true;}},
    // Explicit instrumentation opt-in. No timer allocation or readback on the normal path.
    ...(options.instrument?{driver,packet:p}:{})
  };
}
