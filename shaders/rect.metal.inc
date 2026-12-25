R"metal(
#include <metal_stdlib>
using namespace metal;
struct Rectangle { float4 bounds; float4 color; };
struct Vertex { float4 position [[position]]; float4 color; };
vertex Vertex rectVertex(uint id [[vertex_id]], constant Rectangle& r [[buffer(0)]]) {
    constexpr float2 corners[] = {float2(0,0),float2(1,0),float2(0,1),
                                  float2(0,1),float2(1,0),float2(1,1)};
    return {float4(r.bounds.xy + corners[id] * r.bounds.zw, 0, 1), r.color};
}
fragment float4 rectFragment(Vertex v [[stage_in]]) { return v.color; }
)metal"
