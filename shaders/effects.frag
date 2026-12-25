#version 450
#ifdef VULKAN
layout(set=2,binding=0) uniform sampler2D image;
layout(set=3,binding=0) uniform Parameters {
#else
uniform sampler2D image;
layout(std140) uniform Parameters {
#endif
    vec4 rect;
    vec4 fill;
    vec4 endColor;
    vec4 border;
    vec4 props; // corner radius, stroke width, operation, blur sigma
    vec4 screen; // target dimensions, flip Y, reserved
};
#ifdef VULKAN
layout(location=0) in vec4 tint;
#endif
layout(location=0) out vec4 color;
vec4 premul(vec4 c) { return vec4(c.rgb*c.a,c.a); }
void main(){
    vec2 p=gl_FragCoord.xy;
    vec2 uv=(p-rect.xy)/rect.zw;
    int op=int(props.z);
    if(op>=4) {
        if(screen.z!=0) uv.y=1-uv.y;
        vec4 c=texture(image,op==4?p/screen.xy:uv);
        color=op==4?c:premul(c);
        return;
    }
    float radius=min(props.x,min(rect.z,rect.w)*0.5);
    vec2 q=abs(p-rect.xy-0.5*rect.zw)-0.5*rect.zw+radius;
    float d=length(max(q,vec2(0)))+min(max(q.x,q.y),0.0)-radius;
    float coverage=clamp(0.5-d,0.0,1.0);
    if(op==1) {
        // Approximate the integrated Gaussian at the rounded edge.
        float a=props.w>0?1.0/(1.0+exp(1.7*d/props.w)):coverage;
        color=premul(fill)*a;
    } else if(op==2 || op==3) {
        vec2 axis=op==2?vec2(1,0):vec2(0,1);
        vec4 sum=vec4(0);
        float weights=0;
        for(int i=-6;i<=6;i++) {
            float k=float(i)*0.5;
            float weight=exp(-0.5*k*k);
            sum+=texture(image,(p+axis*(props.w*k))/screen.xy)*weight;
            weights+=weight;
        }
        color=sum/weights*(op==2?1.0:coverage);
    } else {
        float t=clamp(dot(p-rect.xy,rect.zw)/dot(rect.zw,rect.zw),0.0,1.0);
        vec4 bg=mix(premul(fill),premul(endColor),t)*coverage;
        vec4 edge=premul(border)*clamp(0.5+props.y*0.5-abs(d),0.0,1.0);
        color=edge+bg*(1-edge.a);
    }
}
