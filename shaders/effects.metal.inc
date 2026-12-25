R"metal(
#include <metal_stdlib>
using namespace metal;
struct Params { float4 rect, fill, endColor, border, props, screen; };
struct Vertex { float4 position [[position]]; float4 color; };
float4 premul(float4 c){return float4(c.rgb*c.a,c.a);}
fragment float4 effects(Vertex v [[stage_in]], constant Params& a [[buffer(0)]],
                        texture2d<float> img [[texture(0)]], sampler smp [[sampler(0)]]) {
    float2 p=v.position.xy;
    float4 r=a.rect;
    float2 uv=(p-r.xy)/r.zw;
    int op=int(a.props.z);
    if(op>=4) {
        if(a.screen.z!=0) uv.y=1-uv.y;
        float4 c=img.sample(smp,op==4?p/a.screen.xy:uv);
        return op==4?c:premul(c);
    }
    float radius=min(a.props.x,min(r.z,r.w)*0.5f);
    float2 q=abs(p-r.xy-0.5f*r.zw)-0.5f*r.zw+radius;
    float d=length(max(q,float2(0)))+min(max(q.x,q.y),0.f)-radius;
    float coverage=saturate(0.5f-d);
    if(op==1) return premul(a.fill)*(a.props.w>0?1.f/(1.f+exp(1.7f*d/a.props.w)):coverage);
    if(op==2 || op==3){
        float2 axis=op==2?float2(1,0):float2(0,1);
        float4 sum=0;
        float weights=0;
        for(int i=-6;i<=6;i++){
            float k=float(i)*0.5f;
            float weight=exp(-0.5f*k*k);
            sum+=img.sample(smp,(p+axis*(a.props.w*k))/a.screen.xy)*weight;
            weights+=weight;
        }
        return sum/weights*(op==2?1.f:coverage);
    }
    float t=saturate(dot(p-r.xy,r.zw)/dot(r.zw,r.zw));
    float4 bg=mix(premul(a.fill),premul(a.endColor),t)*coverage;
    float4 edge=premul(a.border)*saturate(0.5f+a.props.y*0.5f-abs(d));
    return edge+bg*(1-edge.a);
}
)metal"
