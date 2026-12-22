#version 300 es
precision highp float;
uniform sampler2D game, hud;
uniform vec2 output_size;
uniform vec3 ripple; // xy normalized panel position, z age seconds; -1 when idle
uniform bool show_hud;
out vec4 color;
void main(){
    vec2 pos=gl_FragCoord.xy;
    vec2 uv=pos/output_size;
    vec2 p=vec2(uv.x,1.0-uv.y);
    // No ambient animation. Only the newest real touch can disturb the water.
    if(ripple.z>=0.0&&ripple.z<.75){
        float a=length(uv-ripple.xy)-ripple.z*.50;
        p.x+=sin(a*60.0)*max(0.0,1.0-abs(a)*24.0)*(.75-ripple.z)*.012;
    }
    // The small, independent GPU snapshot is filtered once at native scanout.
    vec3 scene=texture(game,clamp(p,vec2(0.0),vec2(1.0))).rgb;
    // Linear DRM scanout row zero is the physical hinge.
    scene*=smoothstep(0.0,.92,1.0-uv.y)*vec3(.84,.92,.98);
    if(show_hud){
        // HUD is native resolution, with static rainbow already baked on dirty.
        vec4 overlay=texelFetch(hud,ivec2(pos),0);
        scene=mix(scene,overlay.rgb,overlay.a);
    }
    color=vec4(scene,1.0);
}
