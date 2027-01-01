import type {WebMeshInput} from '../index.js';
export const preset:'pictor.packet.ambient.v1';
export interface PacketOptions {
  backend?:'webgl2'|'webgpu'|'auto';
  kernel?:'simd'|'scalar'|'auto';
  load?:(variant:'simd'|'scalar')=>Promise<ArrayBuffer | Uint8Array>;
  groups:Array<{mesh:WebMeshInput & {colorSpace:'linear'},count:number}>;
  /** Four floats per instance: translation.xyz, positive uniform scale. */
  transforms:Float32Array;
}
export interface PacketRenderer {
  readonly backend:'webgl2'|'webgpu';
  readonly kernel:'simd'|'scalar';
  readonly fallback:string|null;
  write(startInstance:number, transforms:Float32Array):void;
  /** Column-major GL clip matrix. WebGPU returns null to avoid a synchronous readback. */
  prepare(viewProjection:Float32Array):number|null;
  /** Submit once per prepare. Returns host-to-driver payload bytes. */
  submit():number;
  dispose():void;
}
export function createPacketRenderer(canvas:HTMLCanvasElement,options:PacketOptions):Promise<PacketRenderer>;
