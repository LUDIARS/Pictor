#version 450
layout(set=0,binding=0) uniform Scene {
    mat4 view;
    mat4 projection;
    vec4 lightDirection;
    vec4 lightColor;
    vec4 camera;
};
layout(location=0) out vec3 worldRay;
void main() {
    vec2 p = vec2((gl_VertexIndex << 1) & 2, gl_VertexIndex & 2) * 2.0 - 1.0;
    vec4 ray = inverse(projection) * vec4(p, 1.0, 1.0);
    worldRay = transpose(mat3(view)) * ray.xyz;
    gl_Position = vec4(p, 0.0, 1.0);
}
