// No indirect-first-instance feature needed. Each batch binds a visible-ID slice.
const wgsl=`
struct View { vp: mat4x4f, planes: array<vec4f,6> }
struct Group { first: u32, batch: u32, bound: f32 }
struct Command {
  indexCount:u32, count:atomic<u32>, firstIndex:u32, baseVertex:i32, firstInstance:u32
}
@group(0) @binding(0) var<uniform> view: View;
@group(0) @binding(1) var<storage,read> transforms: array<vec4f>;
@group(0) @binding(2) var<storage,read> groups: array<Group>;
@group(0) @binding(3) var<storage,read_write> ids: array<u32>;
@group(0) @binding(4) var<storage,read_write> draws: array<Command>;
@compute @workgroup_size(64)
fn cull(@builtin(global_invocation_id) gid: vec3u){
  let i=gid.x;
  if (i>=arrayLength(&transforms)) {return;}
  let t=transforms[i];let g=groups[i];
  for(var j=0u;j<6u;j++) {
    if (dot(view.planes[j],vec4f(t.xyz,1.0)) < -t.w*g.bound){return;}
  }
  let n=atomicAdd(&draws[g.batch].count,1u);
  ids[g.first+n]=i;
}
struct Out { @builtin(position) pos:vec4f, @location(0) color:vec3f }
@vertex fn vs(@location(0) position:vec3f, @location(1) color:vec3f, @location(2) id:u32)->Out{
  let t=transforms[id];
  let clip=view.vp*vec4f(position*t.w+t.xyz,1.);
  return Out(vec4f(clip.xy,(clip.z+clip.w)*.5,clip.w),color);
}
@fragment fn fs(v:Out)->@location(0) vec4f{
  let c=clamp(v.color,vec3f(0.),vec3f(1.));
  return vec4f(select(c*12.92,1.055*pow(c,vec3f(1./2.4))-.055,c>=vec3f(.0031308)),1.);
}`;

export async function openDevice(){
  const adapter=await globalThis.navigator?.gpu?.requestAdapter();
  if(!adapter||adapter.limits.maxStorageBuffersPerShaderStage<4||
     adapter.limits.maxComputeInvocationsPerWorkgroup<64)throw Error('WebGPU compute/storage unavailable');
  return adapter.requestDevice({requiredFeatures:adapter.features.has('timestamp-query')?['timestamp-query']:[]});
}
export class WebGpu{
  constructor(canvas,p,device){
    this.name='webgpu';this.device=device;this.lost=false;
    device.lost.then(()=>{this.lost=true;});
    const ctx=this.ctx=canvas.getContext('webgpu');
    if(!ctx)throw Error('WebGPU canvas unavailable');
    this.format='rgba8unorm';
    ctx.configure({device,format:this.format,alphaMode:'opaque',
      usage:GPUTextureUsage.RENDER_ATTACHMENT|GPUTextureUsage.COPY_SRC});
    const U=GPUBufferUsage;
    const make=(data,usage)=>{
      const n=typeof data==='number'?data:data.byteLength;
      const buf=device.createBuffer({size:n,usage:usage|U.COPY_DST});
      if(typeof data!=='number')device.queue.writeBuffer(buf,0,data);
      return buf;
    };
    const table=new Uint32Array(3*p.count),f=new Float32Array(table.buffer);
    const commands=new Uint32Array(5*p.groups.length);
    this.batches=p.groups.map(({mesh,first,count,bound},j)=>{
      for(let k=first;k<first+count;k++){table[k*3]=first;table[k*3+1]=j;f[k*3+2]=bound;}
      commands[5*j]=mesh.indices.length;
      return {positions:make(mesh.positions,U.VERTEX),colors:make(mesh.colors,U.VERTEX),
        indices:make(mesh.indices,U.INDEX),first,count};
    });
    this.transforms=make(16*p.count,U.STORAGE);
    this.view=make(160,U.UNIFORM);
    this.template=make(commands,U.COPY_SRC);
    this.indirect=make(commands.byteLength,U.STORAGE|U.INDIRECT|U.COPY_SRC);
    this.ids=make(4*p.count,U.STORAGE|U.VERTEX);
    this.dispatch=Math.ceil(p.count/64);
    const module=device.createShaderModule({code:wgsl});
    this.compute=device.createComputePipeline({layout:'auto',compute:{module,entryPoint:'cull'}});
    this.render=device.createRenderPipeline({layout:'auto',vertex:{module,entryPoint:'vs',buffers:[
      {arrayStride:12,attributes:[{format:'float32x3',offset:0,shaderLocation:0}]},
      {arrayStride:12,attributes:[{format:'float32x3',offset:0,shaderLocation:1}]},
      {arrayStride:4,stepMode:'instance',attributes:[{format:'uint32',offset:0,shaderLocation:2}]}]},
      fragment:{module,entryPoint:'fs',targets:[{format:this.format}]},
      depthStencil:{format:'depth24plus',depthWriteEnabled:true,depthCompare:'less'}});
    const bind=(pipeline,list)=>device.createBindGroup({layout:pipeline.getBindGroupLayout(0),
      entries:list.map((buffer,binding)=>({binding,resource:{buffer}}))});
    this.computeBind=bind(this.compute,[this.view,this.transforms,make(table,U.STORAGE),this.ids,this.indirect]);
    this.renderBind=bind(this.render,[this.view,this.transforms]);
  }
  submit(p){
    const d=this.device,q=d.queue;
    q.writeBuffer(this.view,0,p.matrix);q.writeBuffer(this.view,64,p.planes);
    let bytes=160;
    for(let j=0;j<p.ranges;j++){
      const a=p.dirty[j*2],n=p.dirty[j*2+1]-a;
      q.writeBuffer(this.transforms,16*a,p.transforms,4*a,4*n);bytes+=16*n;
    }
    const enc=d.createCommandEncoder();
    enc.copyBufferToBuffer(this.template,0,this.indirect,0,this.indirect.size);
    const cs=enc.beginComputePass({timestampWrites:this.computeTimes});
    cs.setPipeline(this.compute);cs.setBindGroup(0,this.computeBind);cs.dispatchWorkgroups(this.dispatch);cs.end();
    const frame=this.ctx.getCurrentTexture();
    if(!this.depth||this.depth.width!==frame.width||this.depth.height!==frame.height){
      this.depth?.destroy();
      this.depth=d.createTexture({size:[frame.width,frame.height],format:'depth24plus',usage:GPUTextureUsage.RENDER_ATTACHMENT});
    }
    const pass=enc.beginRenderPass({
      colorAttachments:[{view:frame.createView(),loadOp:'clear',clearValue:[0,0,0,1],storeOp:'store'}],
      depthStencilAttachment:{view:this.depth.createView(),depthLoadOp:'clear',depthClearValue:1,depthStoreOp:'discard'},
      timestampWrites:this.renderTimes});
    pass.setPipeline(this.render);pass.setBindGroup(0,this.renderBind);
    for(let j=0;j<this.batches.length;j++){
      const b=this.batches[j];
      pass.setVertexBuffer(0,b.positions);pass.setVertexBuffer(1,b.colors);
      pass.setVertexBuffer(2,this.ids,b.first*4,b.count*4);
      pass.setIndexBuffer(b.indices,'uint32');
      pass.drawIndexedIndirect(this.indirect,j*20);
    }
    pass.end(); q.submit([enc.finish()]);return bytes;
  }
  dispose(){this.ctx.unconfigure();this.device.destroy();}
}
