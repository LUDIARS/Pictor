import {vertex,fragment} from './lit.js';

export class WebGl {
  constructor(canvas,p){
    const g=canvas.getContext('webgl2',{alpha:false,antialias:false});
    if(!g)throw Error('WebGL2 required');
    this.name='webgl2';this.g=g;this.resources=[];
    const own=(name)=>{const obj=g['create'+name]();this.resources.push([name,obj]);return obj;};
    try{
      const program=this.program=own('Program');
      for(const [type,text] of [[g.VERTEX_SHADER,vertex],[g.FRAGMENT_SHADER,fragment]]){
        const s=g.createShader(type);g.shaderSource(s,text);g.compileShader(s);
        const log=g.getShaderInfoLog(s);
        if(!g.getShaderParameter(s,g.COMPILE_STATUS)){g.deleteShader(s);throw Error(log);}
        g.attachShader(program,s);g.deleteShader(s);
      }
      g.linkProgram(program);
      if(!g.getProgramParameter(program,g.LINK_STATUS))throw Error(g.getProgramInfoLog(program));
      g.useProgram(program);
      const loc=k=>g.getUniformLocation(program,'u_'+k);
      this.vp=loc('view_projection');
      g.uniform3f(loc('sky'),Math.PI,Math.PI,Math.PI);
      g.uniform3f(loc('ground'),Math.PI,Math.PI,Math.PI);
      g.uniform3f(loc('camera_position'),0,0,2);
      g.uniform1f(loc('roughness'),1);
      g.uniform1i(loc('light_count'),0);
      this.texture=own('Texture');g.activeTexture(g.TEXTURE0);
      g.bindTexture(g.TEXTURE_2D,this.texture);
      g.texStorage2D(g.TEXTURE_2D,1,g.RGBA32F,256,Math.ceil(p.count/256));
      g.texParameteri(g.TEXTURE_2D,g.TEXTURE_MIN_FILTER,g.NEAREST);
      g.texParameteri(g.TEXTURE_2D,g.TEXTURE_MAG_FILTER,g.NEAREST);
      g.uniform1i(g.getUniformLocation(program,'transforms'),0);
      this.ids=own('Buffer');
      g.bindBuffer(g.ARRAY_BUFFER,this.ids);
      g.bufferData(g.ARRAY_BUFFER,p.count*4,g.DYNAMIC_DRAW);
      this.groups=p.groups.map(({mesh,first})=>{
        const vao=own('VertexArray');g.bindVertexArray(vao);
        [mesh.positions,mesh.normals,mesh.colors].forEach((data,j)=>{
          g.bindBuffer(g.ARRAY_BUFFER,own('Buffer'));g.bufferData(g.ARRAY_BUFFER,data,g.STATIC_DRAW);
          g.enableVertexAttribArray(j);g.vertexAttribPointer(j,3,g.FLOAT,false,0,0);
        });
        g.bindBuffer(g.ELEMENT_ARRAY_BUFFER,own('Buffer'));
        g.bufferData(g.ELEMENT_ARRAY_BUFFER,mesh.indices,g.STATIC_DRAW);
        g.bindBuffer(g.ARRAY_BUFFER,this.ids);g.enableVertexAttribArray(3);
        g.vertexAttribIPointer(3,1,g.UNSIGNED_INT,4,first*4);g.vertexAttribDivisor(3,1);
        return {vao,count:mesh.indices.length};
      });
      g.bindVertexArray(null);g.enable(g.DEPTH_TEST);g.depthFunc(g.LESS);
      g.disable(g.DITHER);g.clearColor(0,0,0,1);
      if(g.getError()!==g.NO_ERROR)throw Error('invalid WebGL setup');
    }catch(e){this.dispose();throw e;}
  }
  get lost(){return this.g.isContextLost();}
  submit(p){
    const g=this.g;
    g.viewport(0,0,g.drawingBufferWidth,g.drawingBufferHeight);
    g.useProgram(this.program);g.uniformMatrix4fv(this.vp,false,p.matrix);
    g.activeTexture(g.TEXTURE0);g.bindTexture(g.TEXTURE_2D,this.texture);
    let bytes=64;
    for(let j=0;j<p.ranges;j++){
      let a=p.dirty[2*j];const end=p.dirty[2*j+1];
      bytes+=16*(end-a);
      while(a<end){
        const x=a&255,rows=x?0:(end-a)>>8;
        const width=rows?256:Math.min(end-a,256-x),h=rows||1;
        g.texSubImage2D(g.TEXTURE_2D,0,x,a>>8,width,h,g.RGBA,g.FLOAT,p.transforms,4*a);
        a+=width*h;
      }
    }
    g.bindBuffer(g.ARRAY_BUFFER,this.ids);
    g.clear(g.COLOR_BUFFER_BIT|g.DEPTH_BUFFER_BIT);
    for(let j=0;j<this.groups.length;j++){
      const first=p.draws[4*j],n=p.draws[4*j+2];
      if(!n)continue;
      if(p.draws[4*j+3]){g.bufferSubData(g.ARRAY_BUFFER,first*4,p.ids,first,n);bytes+=4*n;}
      const batch=this.groups[j];
      g.bindVertexArray(batch.vao);
      g.drawElementsInstanced(g.TRIANGLES,batch.count,g.UNSIGNED_INT,0,n);
    }
    g.bindVertexArray(null);return bytes;
  }
  dispose(){this.g.useProgram(null);for(const [type,r] of this.resources)this.g['delete'+type](r);this.resources.length=0;}
}
