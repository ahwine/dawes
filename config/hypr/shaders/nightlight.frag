#version 320 es
precision highp float;
in vec2 v_texcoord;
out vec4 fragColor;
uniform sampler2D tex;

void main() {
    vec4 pix = texture(tex, v_texcoord);
    fragColor = vec4(pix.r * 1.0000, pix.g * 0.8000, pix.b * 0.6454, pix.a);
}
