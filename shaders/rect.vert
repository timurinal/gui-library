#version 450
layout(set = 1, binding = 0) uniform Rectangle {
    vec4 bounds;
    vec4 color;
};
layout(location = 0) out vec4 tint;
const vec2 corners[6] = vec2[](
    vec2(0,0), vec2(1,0), vec2(0,1),
    vec2(0,1), vec2(1,0), vec2(1,1)
);
void main() {
    gl_Position = vec4(bounds.xy + corners[gl_VertexIndex] * bounds.zw, 0, 1);
    tint = color;
}
