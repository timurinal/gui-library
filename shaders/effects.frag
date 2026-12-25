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
    vec4 optics; // glass strength, saturation, reserved, reserved
};
#ifdef VULKAN
layout(location=0) in vec4 tint;
#endif
layout(location=0) out vec4 color;
vec4 premul(vec4 c) { return vec4(c.rgb*c.a,c.a); }
float roundBox(vec2 p,vec4 r,float radius) {
    vec2 q=abs(p-r.xy-0.5*r.zw)-0.5*r.zw+radius;
    return length(max(q,vec2(0)))+min(max(q.x,q.y),0.0)-radius;
}
vec3 saturateColor(vec3 c,float s) {
    float lum=dot(c,vec3(0.2126,0.7152,0.0722));
    return mix(vec3(lum),c,s);
}
void main(){
    vec2 p=gl_FragCoord.xy;
    vec2 uv=(p-rect.xy)/rect.zw;
    int op=int(props.z);
    if(op>=4 && op!=6 && op!=7) {
        if(screen.z!=0) uv.y=1-uv.y;
        vec4 c=texture(image,op==4?p/screen.xy:uv);
        color=op==4?c:premul(c);
        return;
    }
    float radius=min(props.x,min(rect.z,rect.w)*0.5);
    float d=roundBox(p,rect,radius);
    float coverage=clamp(0.5-d,0.0,1.0);
    if(op==1) {
        // Approximate the integrated Gaussian at the rounded edge.
        float a=props.w>0?1.0/(1.0+exp(1.7*d/props.w)):coverage;
        color=premul(fill)*a;
    } else if(op==2 || op==3 || op==7) {
        vec2 axis=op==2?vec2(1,0):vec2(0,1);
        vec4 sum=vec4(0);
        float weights=0;
        for(int i=-8;i<=8;i++) {
            float k=float(i)*0.4;
            float weight=exp(-0.5*k*k);
            sum+=texture(image,(p+axis*(props.w*k))/screen.xy)*weight;
            weights+=weight;
        }
        vec4 c=sum/weights;
        if(op!=2) c.rgb=saturateColor(c.rgb,optics.y);
        if(op==3) c*=coverage;
        color=c;
    } else if(op==6) {
        // Liquid glass: refract the blurred backdrop inward near the rim,
        // tint it, and add a directional specular rim highlight.
        float strength=optics.x;
        float inside=max(-d,0.0);
        float dx=roundBox(p+vec2(1,0),rect,radius)-roundBox(p-vec2(1,0),rect,radius);
        float dy=roundBox(p+vec2(0,1),rect,radius)-roundBox(p-vec2(0,1),rect,radius);
        vec2 g=vec2(dx,dy);
        float glen=length(g);
        g=glen>1e-5?g/glen:vec2(0,-1);
        float feather=max(radius*0.85,6.0);
        float bend=exp(-inside/feather);
        float lens=min(radius*0.55,min(rect.z,rect.w)*0.12)*strength;
        vec2 shift=-g*lens*bend;
        float disp=0.10*strength*bend;
        vec2 su=(p+shift)/screen.xy;
        vec2 sr=(p+shift*(1.0+disp))/screen.xy;
        vec2 sb=(p+shift*(1.0-disp))/screen.xy;
        vec3 back=vec3(texture(image,sr).r,texture(image,su).g,texture(image,sb).b);
        back=saturateColor(back,optics.y);
        float t=clamp(dot(p-rect.xy,rect.zw)/dot(rect.zw,rect.zw),0.0,1.0);
        vec4 tint=mix(fill,endColor,t);
        vec3 col=mix(back,tint.rgb,tint.a);
        vec2 lightDir=normalize(vec2(-0.45,-0.89));
        float facing=max(dot(g,lightDir),0.0);
        float rimWidth=max(radius*0.22,2.0);
        float rim=exp(-inside/rimWidth);
        float spec=strength*rim*(0.18+0.82*facing*facing);
        float low=exp(-inside/(rimWidth*1.7))*max(-dot(g,lightDir),0.0);
        col+=vec3(1.0)*spec*0.8;
        col+=vec3(0.82,0.90,1.0)*low*0.10*strength;
        col*=1.0-0.05*strength*exp(-inside/max(radius*0.5,4.0))*(1.0-facing);
        vec4 body=premul(vec4(col,1.0))*coverage;
        vec4 edge=premul(border)*clamp(0.5+props.y*0.5-abs(d),0.0,1.0);
        color=edge+body*(1.0-edge.a);
    } else {
        float t=clamp(dot(p-rect.xy,rect.zw)/dot(rect.zw,rect.zw),0.0,1.0);
        vec4 bg=mix(premul(fill),premul(endColor),t)*coverage;
        vec4 edge=premul(border)*clamp(0.5+props.y*0.5-abs(d),0.0,1.0);
        color=edge+bg*(1.0-edge.a);
    }
}
