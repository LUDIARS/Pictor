"""Stage optional artifacts alongside the existing web-mesh package."""
from pathlib import Path
import os,subprocess,json,re,shutil,sys
here=Path(__file__).resolve().parent
root=here.parents[1]
out=Path(sys.argv[1])/'packet'
out.mkdir(exist_ok=True,parents=True)
for name,profile in [('scalar',['-fno-vectorize','-fno-slp-vectorize']),('simd',['-msimd128'])]:
    subprocess.run([os.getenv('WASM_CXX','clang++'),'--target=wasm32','-nostdlib','-std=c++20','-O3','-ffp-contract=off',
        '-Wall','-Wextra','-Werror','-Wl,--no-entry','-Wl,--export-memory','-Wl,--strip-all',
        *['-Wl,--export='+f for f in 'capacity_limit transforms planes batches visible_ids add_batch update cull'.split()],
        *profile,root/'src/webgl/packet_kernel.cpp','-o',out/(name+'.wasm')],check=True)
text=(root/'src/webgl/web_mesh_shaders.h').read_text()
vs,fs=re.findall(r'R"GLSL\((.*?)\)GLSL"',text,re.S)
assert vs.count('uniform mat4 u_model;')==1 and vs.count('void main() {')==1
vs=vs.replace('uniform mat4 u_model;',"""layout(location=3) in highp uint iid;
uniform highp sampler2D transforms;""").replace('void main() {',"""void main() {
    vec4 t=texelFetch(transforms,ivec2(int(iid&255u),int(iid>>8u)),0);
    mat4 u_model=mat4(t.w);u_model[3]=vec4(t.xyz,1.);""")
(out/'lit.js').write_text('export const vertex='+json.dumps(vs)+', fragment='+json.dumps(fs)+';\n')
for f in here.glob('*.js'):shutil.copy(f,out/f.name)
shutil.copy(here/'index.d.ts',out/'index.d.ts')
shutil.copy(here/"README.md",out/"README.md")
# Extend only the staged manifest, leaving normal builds / consumers unaffected.
pkg=json.loads((here.parent/'package.json').read_text())
pkg['exports']['./packet']={'types':'./packet/index.d.ts','import':'./packet/index.js'}
pkg['files'].append('packet')
(out.parent/'package.json').write_text(json.dumps(pkg,indent=2)+'\n')
