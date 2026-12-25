R"metal(
#include <metal_stdlib>
using namespace metal;
struct Params { float4 rect, fill, endColor, border, props, screen, optics; };
struct Vertex { float4 position [[position]]; float4 color; };
float4 premul(float4 c){return float4(c.rgb*c.a,c.a);}
float roundBox(float2 p,float4 r,float radius){
    float2 q=abs(p-r.xy-0.5f*r.zw)-0.5f*r.zw+radius;
    return length(max(q,float2(0)))+min(max(q.x,q.y),0.f)-radius;
}
float3 saturateColor(float3 c,float s){
    float lum=dot(c,float3(0.2126f,0.7152f,0.0722f));
    return mix(float3(lum),c,s);
}
fragment float4 effects(Vertex v [[stage_in]], constant Params& a [[buffer(0)]],
                        texture2d<float> img [[texture(0)]], sampler smp [[sampler(0)]]) {
    float2 p=v.position.xy;
    float4 r=a.rect;
    float2 uv=(p-r.xy)/r.zw;
    int op=int(a.props.z);
    if(op>=4 && op!=6 && op!=7) {
        if(a.screen.z!=0) uv.y=1-uv.y;
        float4 c=img.sample(smp,op==4?p/a.screen.xy:uv);
        return op==4?c:premul(c);
    }
    float radius=min(a.props.x,min(r.z,r.w)*0.5f);
    float d=roundBox(p,r,radius);
    float coverage=saturate(0.5f-d);
    if(op==1) return premul(a.fill)*(a.props.w>0?1.f/(1.f+exp(1.7f*d/a.props.w)):coverage);
    if(op==2 || op==3 || op==7){
        float2 axis=op==2?float2(1,0):float2(0,1);
        float4 sum=0;
        float weights=0;
        for(int i=-8;i<=8;i++){
            float k=float(i)*0.4f;
            float weight=exp(-0.5f*k*k);
            sum+=img.sample(smp,(p+axis*(a.props.w*k))/a.screen.xy)*weight;
            weights+=weight;
        }
        float4 c=sum/weights;
        if(op!=2) c.rgb=saturateColor(c.rgb,a.optics.y);
        if(op==3) c*=coverage;
        return c;
    }
    if(op==6){
        float strength=a.optics.x;
        float inside=max(-d,0.f);
        float dx=roundBox(p+float2(1,0),r,radius)-roundBox(p-float2(1,0),r,radius);
        float dy=roundBox(p+float2(0,1),r,radius)-roundBox(p-float2(0,1),r,radius);
        float2 g=float2(dx,dy);
        float glen=length(g);
        g=glen>1e-5f?g/glen:float2(0,-1);
        float feather=max(radius*0.85f,6.f);
        float bend=exp(-inside/feather);
        float lens=min(radius*0.55f,min(r.z,r.w)*0.12f)*strength;
        float2 shift=-g*lens*bend;
        float disp=0.10f*strength*bend;
        float2 su=(p+shift)/a.screen.xy;
        float2 sr=(p+shift*(1.f+disp))/a.screen.xy;
        float2 sb=(p+shift*(1.f-disp))/a.screen.xy;
        float3 back=float3(img.sample(smp,sr).r,img.sample(smp,su).g,img.sample(smp,sb).b);
        back=saturateColor(back,a.optics.y);
        float t=saturate(dot(p-r.xy,r.zw)/dot(r.zw,r.zw));
        float4 tint=mix(a.fill,a.endColor,t);
        float3 col=mix(back,tint.rgb,tint.a);
        float2 lightDir=normalize(float2(-0.45f,-0.89f));
        float facing=max(dot(g,lightDir),0.f);
        float rimWidth=max(radius*0.22f,2.f);
        float rim=exp(-inside/rimWidth);
        float spec=strength*rim*(0.18f+0.82f*facing*facing);
        float low=exp(-inside/(rimWidth*1.7f))*max(-dot(g,lightDir),0.f);
        col+=float3(1.f)*spec*0.8f;
        col+=float3(0.82f,0.90f,1.f)*low*0.10f*strength;
        col*=1.f-0.05f*strength*exp(-inside/max(radius*0.5f,4.f))*(1.f-facing);
        float4 body=premul(float4(col,1.f))*coverage;
        float4 edge=premul(a.border)*saturate(0.5f+a.props.y*0.5f-abs(d));
        return edge+body*(1.f-edge.a);
    }
    float t=saturate(dot(p-r.xy,r.zw)/dot(r.zw,r.zw));
    float4 bg=mix(premul(a.fill),premul(a.endColor),t)*coverage;
    float4 edge=premul(a.border)*saturate(0.5f+a.props.y*0.5f-abs(d));
    return edge+bg*(1.f-edge.a);
}
)metal"
