#version 450

layout(set = 0, binding = 0) uniform sampler2D image;

layout(location = 0) out vec4 outColor;

const float Pi = 3.14159265;

// Makes the blurred copies of a sky, as the WebGPU shader does. See NumBlurredSkies in canvasbackend.h. Each pixel is what a
// surface of that roughness reflects if it's seen from the front, with the GGX formula for materials.
void main() {
    float copy = floor(gl_FragCoord.y / 128.0);
    float roughness = 0.125 * exp2(0.5 * copy);
    uint numLookups = copy > 5.5 ? 256u : 64u; // the last one looks at half of the sky
    float a2 = pow(roughness, 4.0);

    // The direction of this pixel, and two others at right angles to it
    float across = (gl_FragCoord.x / 256.0 - 0.5) * 2.0 * Pi;
    float down = (gl_FragCoord.y / 128.0 - copy) * Pi;
    vec3 middle = vec3(sin(down) * sin(across), cos(down), -sin(down) * cos(across));
    vec3 right = vec3(cos(across), 0.0, sin(across));
    vec3 up = cross(right, middle);

    float height = float(textureSize(image, 0).y);
    float numCopies = float(textureQueryLevels(image));
    vec3 sum = vec3(0.0);
    float weights = 0.0;
    for (uint i = 0u; i < numLookups; i++) {
        // The lookups are spread evenly over the directions that matter the most
        float part = (float(i) + 0.5) / float(numLookups);
        float around = 2.0 * Pi * float(bitfieldReverse(i)) / 4294967296.0;
        float tilt = sqrt((1.0 - part) / (1.0 + (a2 - 1.0) * part)); // cosine of the tilt of a tiny mirror
        float weight = 2.0 * tilt * tilt - 1.0; // cosine of the angle to what it reflects
        if (weight <= 0.0) {
            continue;
        }
        float sideways = 2.0 * tilt * sqrt(1.0 - tilt * tilt);
        vec3 toward = weight * middle + sideways * (cos(around) * right + sin(around) * up);

        // Each lookup is the average of its part of the picture, which is larger where there are fewer
        float spread = tilt * tilt * (a2 - 1.0) + 1.0;
        float size = sqrt(4.0 * Pi * spread * spread / (a2 * float(numLookups))); // in radians
        float smaller = clamp(log2(size * height / Pi) + 1.0, 0.0, numCopies - 1.0);
        float edge = min(0.5 * exp2(ceil(smaller)) / height, 0.5);
        vec2 place = vec2(0.5 + atan(toward.x, 1e-20 - toward.z) / (2.0 * Pi),
                          clamp(atan(length(toward.xz), toward.y) / Pi, edge, 1.0 - edge));
        sum += weight * textureLod(image, place, smaller).rgb;
        weights += weight;
    }
    outColor = vec4(sum / weights, 1.0);
}
