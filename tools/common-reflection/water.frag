#version 300 es
precision highp float;
uniform sampler2D game, hud;
uniform vec2 output_size;
uniform vec4 picture; // normalized active game area in the producer texture
uniform float water_time;
uniform vec4 waves[4]; // xy in panel pixels, z age seconds
uniform bool show_hud;
out vec4 color;
vec3 frame_at(vec2 p){
    vec2 uv=clamp(p/output_size,vec2(0.0),vec2(1.0));
    return texture(game,picture.xy+uv*picture.zw).rgb;
}
void main(){
    vec2 pos=gl_FragCoord.xy;
    vec2 p=pos;
    p.x+=sin(p.y*0.024+water_time)*1.2;
    for(int i=0;i<4;i++){
        vec2 d=pos-waves[i].xy;
        float r=length(d),t=waves[i].z;
        if(t>=0.0&&t<1.2){
            float a=r-235.0*t;
            p+=d/max(r,1.0)*sin(a*.19)*exp(-abs(a)*.035)*(1.2-t)*8.0;
        }
    }
    p.y=output_size.y-p.y;
    vec3 scene=frame_at(p)*.40+.15*(frame_at(p+vec2(6,0))+frame_at(p-vec2(6,0))
        +frame_at(p+vec2(0,6))+frame_at(p-vec2(0,6)));
    float edge=smoothstep(0.0,1.0,pos.y/output_size.y);
    scene*=mix(.74,.96,edge)*vec3(.96,.995,1.02);
    if(show_hud){
        vec4 overlay=texelFetch(hud,ivec2(pos),0);
        if(overlay.a>.99)overlay.rgb=.70+.30*cos(pos.x*.014+vec3(0.0,2.0944,4.1888));
        scene=mix(scene,overlay.rgb,overlay.a);
    }
    color=vec4(scene,1);
}
