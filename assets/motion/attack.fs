#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
out vec4 finalColor;
uniform sampler2D texture0;
uniform sampler2D firstPose;
uniform sampler2D lastPose;
uniform vec3 firstFrame;
uniform vec3 lastFrame;
uniform float phase;

const vec2 canvas = vec2(512,384);
const vec2 foot = vec2(208,352);
vec4 flow(vec2 p) {
    return textureLod(texture0, p/canvas, 0.0)*255.0 - 128.0;
}

vec4 samplePose(sampler2D sprite, vec3 frame, vec2 p) {
    vec2 uv = (p-foot)/(320.0*frame.xy) + vec2(frame.z,1);
    // Use the undistorted gradients for stable mip selection on thin lines.
    vec2 base = fragTexCoord*canvas/(320.0*frame.xy);
    vec4 color = textureGrad(sprite, uv, dFdx(base), dFdy(base));
    if (any(lessThan(uv, vec2(0))) || any(greaterThan(uv, vec2(1)))) return vec4(0);
    return vec4(color.rgb*color.a, color.a);
}

void main() {
    vec2 p = fragTexCoord * canvas;
    vec2 a = p, b = p;
    // Invert each displacement at this instant, in the common boot coordinate space.
    for (int i=0; i<3; ++i) {
        float stepSize = i == 0 ? 1.0 : .55;
        a = mix(a, p - phase*flow(a).xy, stepSize);
        b = mix(b, p - (1.0-phase)*flow(b).zw, stepSize);
    }
    vec4 left = samplePose(firstPose, firstFrame, a);
    vec4 right = samplePose(lastPose, lastFrame, b);
    float mismatch = length((b-a)-flow(a).xy)+length((a-b)-flow(b).zw);
    // Favor the nearer exposure on occlusion or conflicting outlines.
    float confidence = 1.0-smoothstep(3.,13.,mismatch);
    float disagreement = smoothstep(.24,.75,length(left-right));
    float weight = mix(smoothstep(.45,.55,phase),phase,confidence*(1.-disagreement));
    vec4 color = mix(left, right, weight);
    finalColor = vec4(color.rgb/max(color.a,.001),color.a)*fragColor;
}
