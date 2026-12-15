#ifdef GL_FRAGMENT_PRECISION_HIGH
precision highp float;
#else
precision mediump float;
#endif
varying vec2 v_texcoord;
uniform sampler2D u_texture;
uniform highp vec2 u_texture_size;
uniform highp vec2 u_output_size;
void main() {
    vec2 p=mod(floor(vec2(gl_FragCoord.x,480.0-gl_FragCoord.y)),2.0);
    vec2 q=(floor(v_texcoord*u_texture_size)+vec2(0.5))/u_texture_size;
    vec4 c=SWIZ(texture2D(u_texture,q));
    if(u_output_size.x==640.0 && u_output_size.y==480.0 && MASKED)
        c.rgb*=GAIN;
    gl_FragColor=vec4(c.rgb,1.0);
}
