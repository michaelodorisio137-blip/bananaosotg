// Final-output mask. The frontend owns the existing viewport and placement.
#if defined(GL_ES)
precision highp float;
#endif
#if defined(VERTEX)
attribute vec4 VertexCoord;
attribute vec4 TexCoord;
uniform mat4 MVPMatrix;
varying vec2 v_tex;
void main(){ gl_Position=MVPMatrix*VertexCoord; v_tex=TexCoord.xy; }
#elif defined(FRAGMENT)
varying vec2 v_tex;
uniform sampler2D Texture;
uniform vec2 OutputSize;
#pragma parameter LCD_GRID "LCD Grid" 1.0 0.0 1.0 1.0
#ifdef PARAMETER_UNIFORM
uniform float LCD_GRID;
#else
#define LCD_GRID 1.0
#endif
void main(){
    vec4 c=texture2D(Texture,v_tex);
    if(OutputSize.x==640.0 && OutputSize.y==480.0) {
        vec2 p=mod(floor(vec2(gl_FragCoord.x,480.0-gl_FragCoord.y)),2.0);
        if(LCD_GRID>0.5) { if(p.x+p.y>0.0)c.rgb*=0.875; }
        else if(p.y>0.0)c.rgb*=0.75;
    }
    gl_FragColor=c;
}
#endif
