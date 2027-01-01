// Optional WebAssembly hot loop. One isolated instance per renderer.
// Coordinates use column-major OpenGL clip space, normalized plane normals.
#ifdef __wasm_simd128__
#include <wasm_simd128.h>
#endif
using u32 = unsigned int;
static_assert(sizeof(float) == 4 && sizeof(u32) == 4);

namespace {
constexpr u32 capacity = 131072;
constexpr u32 max_batches = 64;
struct Transform {float x, y, z, scale;};
struct Batch {u32 first, size, count, changed;};
struct Plane {float x, y, z, w;};
struct Scene {
    alignas(64) float x[capacity], y[capacity], z[capacity], radius[capacity];
    alignas(64) Transform gpu[capacity];
    alignas(64) u32 visible[capacity];
    alignas(64) Plane planes[6];
    alignas(64) Batch batches[max_batches];
    alignas(64) float bound[max_batches];
    u32 size, groups;
};
Scene s;
bool inside(u32 i) {
    for (const auto& p : s.planes) {
        float side = s.x[i]*p.x + s.y[i]*p.y + s.z[i]*p.z + p.w;
        if (side < -s.radius[i]) return false;
    }
    return true;
}
#ifdef __wasm_simd128__
u32 four(u32 i) {
    const auto x=wasm_v128_load(s.x+i), y=wasm_v128_load(s.y+i), z=wasm_v128_load(s.z+i);
    const auto limit=wasm_f32x4_neg(wasm_v128_load(s.radius+i));
    auto mask=wasm_i32x4_splat(-1);
    for (const auto& p:s.planes) {
        auto d=wasm_f32x4_add(wasm_f32x4_mul(x,wasm_f32x4_splat(p.x)),
                              wasm_f32x4_mul(y,wasm_f32x4_splat(p.y)));
        d=wasm_f32x4_add(d,wasm_f32x4_mul(z,wasm_f32x4_splat(p.z)));
        d=wasm_f32x4_add(d,wasm_f32x4_splat(p.w));
        mask=wasm_v128_and(mask,wasm_f32x4_ge(d,limit));
    }
    return wasm_i32x4_bitmask(mask);
}
#endif
}

extern "C" {
u32 capacity_limit(){return capacity;}
Transform* transforms(){return s.gpu;}
Plane* planes(){return s.planes;}
Batch* batches(){return s.batches;}
u32* visible_ids(){return s.visible;}
int add_batch(u32 length,float bound) {
    if(!length || length>capacity-s.size || s.groups>=max_batches ||
       !__builtin_isfinite(bound) || bound<=0) return 0;
    s.batches[s.groups]={s.size,length,0,1};
    s.bound[s.groups++]=bound;
    s.size+=length;
    return 1;
}
// One call per contiguous input range. Caller validates the interop view before writing.
int update(u32 first,u32 n) {
    if(first>s.size || n>s.size-first) return 0;
    const u32 end=first+n;
    for(u32 j=0;j<s.groups && first<end;++j) {
        const auto& b=s.batches[j];
        for(;first<end && first<b.first+b.size;++first) {
            auto& t=s.gpu[first];
            s.x[first]=t.x; s.y[first]=t.y; s.z[first]=t.z; s.radius[first]=t.scale*s.bound[j];
        }
    }
    return 1;
}
// Stable compaction into a fixed slice per mesh/material batch. Untouched slices
// require no WebGL upload, including camera motion that preserves the visible set.
u32 cull() {
    u32 total=0;
    for(u32 j=0;j<s.groups;++j) {
        auto& b=s.batches[j];
        const u32 end=b.first+b.size;
        u32 i=b.first, out=b.first, changed=0;
        auto append=[&](u32 id){
            changed |= s.visible[out]!=id;
            s.visible[out++]=id;
        };
#ifdef __wasm_simd128__
        for(;i+4<=end;i+=4) {
            u32 bits=four(i);
            while(bits) {append(i+__builtin_ctz(bits)); bits&=bits-1;}
        }
#endif
        for(;i<end;++i) if(inside(i)) append(i);
        changed |= b.count!=out-b.first;
        b.count=out-b.first; b.changed=changed;
        total+=b.count;
    }
    return total;
}
}
