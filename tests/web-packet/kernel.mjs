import {readFile} from 'node:fs/promises';
import {pathToFileURL} from 'node:url';
import {resolve} from 'node:path';
import assert from 'node:assert/strict';
const root=resolve(process.argv[2]||'web-mesh','packet');
const {RenderPacket,loadKernel}=await import(pathToFileURL(root+'/index.js'));
const load=k=>readFile(root+'/'+k+'.wasm');
const mesh={colorSpace:"linear",
 positions:Float32Array.of(-1,0,0,1,0,0,0,1,0),
 colors:new Float32Array(9).fill(.4),normals:Float32Array.of(0,0,1,0,0,1,0,0,1),
 indices:Uint32Array.of(0,1,2)
};
const I=Float32Array.of(1,0,0,0,0,1,0,0,0,0,1,0,0,0,0,1);
const seed=n=>{
 const data=new Float32Array(n*4);
 for(let i=0;i<n;i++){
  data[4*i]=Math.sin(i*3.14)*1.21;
  data[4*i+1]=Math.cos(i*.01)*1.08;
  data[4*i+2]=Math.sin(i*27)*1.05;
  data[4*i+3]=.03;
 }
 return data;
};
async function packet(profile,sizes){
 const kernel=await loadKernel(profile,load);
 return new RenderPacket(kernel,sizes.map(count=>({count,mesh})),seed(sizes.reduce((a,b)=>a+b,0)));
}
for(const profile of ['simd','scalar']){
 const p=await packet(profile,[1,2,3,4,5,6,37,257]);
 p.prepare(I);
 assert.throws(()=>p.write(0,seed(1)));
 assert.throws(()=>p.prepare(I));
 p.pending=false;
 const ids=[];
 for(let i=0;i<p.count;i++)if(Math.max(...p.transforms.slice(i*4,i*4+3).map(Math.abs))<=1.03)ids.push(i);
 const got=[];
 for(let i=0;i<p.groups.length;i++) {
  const [a,,n]=p.draws.subarray(4*i,4*i+4);
  got.push(...p.ids.subarray(a,a+n));
 }
 assert.deepEqual(got,ids);
 p.prepare(I);
 for(let i=3;i<p.draws.length;i+=4)assert.equal(p.draws[i],0);
 p.pending=false;p.ranges=0;
 p.write(8,seed(4));p.write(2,seed(3));p.write(5,seed(3));
 assert.deepEqual([p.ranges,...p.dirty.slice(0,2)],[1,2,12]);
 p.write(14,seed(2));p.write(13,seed(1));p.write(11,seed(4));
 assert.deepEqual([p.ranges,...p.dirty.slice(0,2)],[1,2,16]);
 p.ranges=0;
 for(let i=0;i<65;i++)p.write(i*2,seed(1));
 assert.deepEqual([p.ranges,...p.dirty.slice(0,2)],[1,0,p.count]);
 assert.throws(()=>p.write(-1,seed(1)));
 assert.throws(()=>p.write(p.count,seed(1)));
 assert.throws(()=>p.write(0,Float32Array.of(NaN,1,2,3)));
 assert.throws(()=>p.write(0,Float32Array.of(0,0,0,-1)));
 assert.throws(()=>p.prepare(new Float32Array(16)));
 assert.equal(p.wasm.update(0xffffffff,17),0);
 const q=await packet(profile,[7]);
 const off=seed(7);for(let i=0;i<7;i++)off[4*i]=3;
 q.write(0,off);q.prepare(I);assert.equal(q.visible,0);q.pending=false;
 q.write(0,Float32Array.of(2,0,0,1));q.prepare(I);assert.equal(q.visible,1);
 assert.equal(q.ids[0],0);assert.equal(q.draws[3],1);
 await assert.rejects(()=>packet(profile,[131073]));
 await assert.rejects(()=>packet(profile,new Array(65).fill(1)));
}
assert.equal((await loadKernel('auto',k=>k==='simd'?new Uint8Array():load(k))).profile,'scalar');
console.log('PASS scalar and SIMD: independent inclusive bounds, batch tails, empty, unchanged, re-entry, dirty unions, overflow, invalid input, fallback');
for(const n of [1000,10000,50000,100000]){
 const aa=await packet('scalar',[n-11,11]),bb=await packet('simd',[n-11,11]);
 const results=[];
 for(const p of [aa,bb]){
  p.prepare(I);
  for(let i=0;i<100;i++)p.wasm.cull();
  const times=[];
  for(let i=0;i<120;i++){
   const start=process.hrtime.bigint();
   for(let j=0;j<8;j++)p.wasm.cull();
   times.push(Number(process.hrtime.bigint()-start)/8e6);
  }
  times.sort((a,b)=>a-b);results.push([times[59],times[113]]);
 }
 assert.deepEqual(aa.draws,bb.draws);assert.deepEqual(aa.ids,bb.ids);
 console.log(JSON.stringify({n,visible:aa.visible,scalar_ms:results[0],simd_ms:results[1]}));
}
