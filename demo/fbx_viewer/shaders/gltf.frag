#version 450

layout(location=0) in vec3 worldPosition;
layout(location=1) in vec3 worldNormal;
layout(location=2) in vec2 uv;
layout(location=3) in flat uint instanceID;
layout(location=0) out vec4 color;

layout(set=0,binding=0) uniform Scene {
    mat4 view;
    mat4 proj;
    vec4 lightDir;
    vec4 lightColor;
    vec4 cameraPos;
};
struct Instance { mat4 model; vec4 baseColor; uvec4 skinInfo; };
layout(std430,set=0,binding=1) readonly buffer Instances { Instance instance[]; };
layout(set=1,binding=0) uniform sampler2D baseMap;
layout(set=1,binding=1) uniform sampler2D roughMetalMap;
layout(set=1,binding=2) uniform sampler2D normalMap;
layout(push_constant) uniform Material {
    float metal;
    float rough;
    float normalScale;
    float coat;
    float coatRough;
    float hasNormal;
};
const float pi = 3.14159265;

vec3 surfaceNormal() {
    vec3 dp1 = dFdx(worldPosition), dp2 = dFdy(worldPosition);
    vec3 n = normalize(dot(worldNormal,worldNormal)>1e-12 ? worldNormal : cross(dp1,dp2));
    if (!gl_FrontFacing) n = -n;
    if (hasNormal == 0.0) return n;
    vec2 duv1 = dFdx(uv), duv2 = dFdy(uv);
    float det = duv1.x * duv2.y - duv1.y * duv2.x;
    if (abs(det) < 1e-10) return n;
    vec3 t = (dp1*duv2.y - dp2*duv1.y)/det;
    t -= dot(n,t)*n;
    if (dot(t,t)<1e-12) return n;
    t = normalize(t);
    vec3 bitangent = (dp2*duv1.x-dp1*duv2.x)/det;
    vec3 b = cross(n,t)*sign(dot(cross(n,t),bitangent));
    vec3 map = texture(normalMap,uv).xyz*2.0-1.0;
    return normalize(t*map.x*normalScale + b*map.y*normalScale + n*map.z);
}

float ggx(float roughness,float nh,float nl,float nv) {
    float a = max(0.002, roughness*roughness), a2 = a*a;
    float d = nh*nh*(a2-1.0)+1.0;
    float visibility = 0.5/max(nl*sqrt(nv*nv*(1.0-a2)+a2) + nv*sqrt(nl*nl*(1.0-a2)+a2),1e-6);
    return a2*visibility/(pi*d*d);
}
void main() {
    vec4 base = instance[instanceID].baseColor*texture(baseMap,uv);
    vec4 mr = texture(roughMetalMap,uv);
    float metallic = metal*mr.b;
    vec3 n = surfaceNormal(), l = normalize(lightDir.xyz), v = normalize(cameraPos.xyz-worldPosition);
    vec3 h = normalize(v+l);
    float nl=max(dot(n,l),0.0), nv=max(dot(n,v),1e-5), nh=max(dot(n,h),0.0);
    float f90 = pow(1.0-clamp(dot(v,h),0.0,1.0),5.0);
    vec3 fresnel = mix(mix(vec3(0.04),base.rgb,metallic),vec3(1.0),f90);
    vec3 diffuse = base.rgb*(1.0-metallic);
    vec3 brdf = (1.0-fresnel)*diffuse/pi + fresnel*ggx(rough*mr.g,nh,nl,nv);
    float coatF = coat*mix(0.04,1.0,f90);
    brdf = brdf*(1.0-coatF) + vec3(coatF*ggx(coatRough,nh,nl,nv));
    color = vec4(diffuse*lightColor.a + brdf*lightColor.rgb*lightDir.w*nl,base.a);
}
