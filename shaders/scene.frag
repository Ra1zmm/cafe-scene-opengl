#version 330 core
// Blinn-Phong lighting with three kinds of light and their shadow maps,
// procedural materials and glass transparency.
//   colour = ambient * albedo
//          + sum over lights  radiance * shadow * attenuation * N.L * (albedo + specular * (N.H)^shininess)

in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;

out vec4 fragColor;

// Must match MaterialKind in src/Cafe.h
const int KIND_PLAIN = 0;
const int KIND_WOOD = 1;
const int KIND_METAL = 2;
const int KIND_FABRIC = 3;
const int KIND_TILES = 4;
const int KIND_PLASTER = 5;
const int KIND_CHALK = 6;
const int KIND_GLASS = 7;
const int KIND_EMISSIVE = 8;
const int KIND_OUTDOOR = 9;
const int SPOT_COUNT = 3;

// Material
uniform int uKind;
uniform vec3 uColor;        // sRGB
uniform float uSpecular;
uniform float uShininess;
uniform float uAlpha;
uniform float uPatternScale;
uniform vec3 uEmission;     // bulbs: radiance of their light

// Frame
uniform vec3 uViewPos;
uniform float uNight;       // 0 day .. 1 night
uniform float uExposure;
uniform bool uShadows;
uniform vec3 uAmbientSky;
uniform vec3 uAmbientGround;

// Directional light (sun / moon)
uniform vec3 uDirToLight;
uniform vec3 uDirRadiance;
uniform mat4 uDirLightSpace;
uniform sampler2DArrayShadow uDirShadow;

// Point light (globe lamp)
uniform vec3 uPointPos;
uniform vec3 uPointRadiance;
uniform float uPointFar;
uniform samplerCubeShadow uPointShadow;

// Spotlights (pendant lamps)
uniform vec3 uSpotPos[SPOT_COUNT];
uniform vec3 uSpotDir[SPOT_COUNT];
uniform mat4 uSpotLightSpace[SPOT_COUNT];
uniform vec3 uSpotRadiance;
uniform float uSpotCosInner;
uniform float uSpotCosOuter;
uniform sampler2DArrayShadow uSpotShadow;

// ---- Procedural noise ------------------------------------------------------------
float hash(vec3 p) {
    p = fract(p * 0.3183099 + 0.1);
    p *= 17.0;
    return fract(p.x * p.y * p.z * (p.x + p.y + p.z));
}

float noise(vec3 x) { // value noise, smooth trilinear interpolation of lattice hashes
    vec3 i = floor(x);
    vec3 f = fract(x);
    f = f * f * (3.0 - 2.0 * f);
    return mix(mix(mix(hash(i + vec3(0, 0, 0)), hash(i + vec3(1, 0, 0)), f.x),
                   mix(hash(i + vec3(0, 1, 0)), hash(i + vec3(1, 1, 0)), f.x), f.y),
               mix(mix(hash(i + vec3(0, 0, 1)), hash(i + vec3(1, 0, 1)), f.x),
                   mix(hash(i + vec3(0, 1, 1)), hash(i + vec3(1, 1, 1)), f.x), f.y), f.z);
}

float fbm(vec3 p) { // four octaves of noise
    float sum = 0.0;
    float amplitude = 0.5;
    for (int i = 0; i < 4; ++i) {
        sum += amplitude * noise(p);
        p *= 2.03;
        amplitude *= 0.5;
    }
    return sum;
}

vec3 toLinear(vec3 c) { return pow(c, vec3(2.2)); }

// Exposure, ACES filmic tone curve, then gamma: linear HDR -> display.
vec3 finish(vec3 c) {
    c *= uExposure;
    c = (c * (2.51 * c + 0.03)) / (c * (2.43 * c + 0.59) + 0.14);
    return pow(clamp(c, 0.0, 1.0), vec3(1.0 / 2.2));
}

// ---- Materials -------------------------------------------------------------------
struct Surface {
    vec3 albedo;     // linear
    float specular;
    float shininess;
    float metal;     // 1: specular takes the albedo colour, little diffuse
};

Surface surface(vec3 p) {
    Surface s = Surface(toLinear(uColor), uSpecular, uShininess, 0.0);
    vec3 q = p * uPatternScale;
    if (uKind == KIND_WOOD) {
        // Growth rings across Y/Z, warped by noise; fine fibres along X.
        float warp = fbm(q * vec3(0.7, 5.0, 5.0));
        float rings = 0.5 + 0.5 * sin((q.y + q.z) * 38.0 + warp * 9.0);
        float fibre = noise(q * vec3(2.0, 60.0, 60.0));
        s.albedo *= mix(0.62, 1.08, rings) * (0.9 + 0.2 * fibre);
    } else if (uKind == KIND_METAL) {
        s.albedo *= 0.88 + 0.12 * noise(q * vec3(300.0, 3.0, 3.0)); // brushed streaks
        s.metal = 1.0;
    } else if (uKind == KIND_FABRIC) {
        float weave = sin(q.x * 380.0) * sin((q.z + q.y) * 380.0);
        s.albedo *= 0.85 + 0.1 * weave + 0.1 * fbm(q * 6.0);
    } else if (uKind == KIND_TILES) {
        // 50 cm black-and-white checkerboard with grout lines.
        vec2 cell = q.xz / 0.5;
        vec2 f = fract(cell);
        float checker = mod(floor(cell.x) + floor(cell.y), 2.0);
        vec3 tile = mix(toLinear(vec3(0.86, 0.83, 0.76)), toLinear(vec3(0.17, 0.16, 0.16)), checker);
        float inside = step(0.015, f.x) * step(f.x, 0.985) * step(0.015, f.y) * step(f.y, 0.985);
        s.albedo = mix(toLinear(vec3(0.50, 0.48, 0.45)), tile, inside) * (0.93 + 0.07 * noise(q * 6.0));
        s.specular *= inside;
    } else if (uKind == KIND_PLASTER) {
        // Cafe wall: green panelling below a brass rail, plaster above.
        if (p.y < 1.0) {
            s.albedo = toLinear(vec3(0.13, 0.30, 0.25));
            s.specular = 0.25;
            s.shininess = 32.0;
        } else if (p.y < 1.05) {
            s.albedo = toLinear(vec3(0.75, 0.58, 0.30));
            s.specular = 0.8;
            s.shininess = 64.0;
            s.metal = 1.0;
        }
        s.albedo *= 0.92 + 0.08 * fbm(q * 3.0);
    } else if (uKind == KIND_CHALK) {
        // Smudged board with rows of chalk "handwriting".
        s.albedo *= 0.8 + 0.5 * fbm(q * 4.0);
        float row = floor(q.y * 9.0);
        float inRow = smoothstep(0.30, 0.38, fract(q.y * 9.0)) * (1.0 - smoothstep(0.55, 0.63, fract(q.y * 9.0)));
        float along = q.x + q.z;
        float letters = step(0.5, noise(vec3(along * 40.0, row * 7.0, 1.0)));
        float lineLength = step(fract(along * 0.8 + hash(vec3(row, 3.0, 1.0))), 0.7);
        s.albedo = mix(s.albedo, toLinear(vec3(0.85)), inRow * letters * lineLength * 0.85);
    }
    return s;
}

// Painted street seen through the window and the door.
vec3 outdoor(vec2 uv) {
    uv.y = 1.0 - uv.y; // the backdrop plane's v runs downwards
    vec3 day = mix(vec3(0.78, 0.86, 0.95), vec3(0.38, 0.62, 0.92), uv.y);
    float star = step(0.996, hash(vec3(floor(uv * vec2(420.0, 170.0)), 7.0)));
    vec3 night = mix(vec3(0.06, 0.07, 0.14), vec3(0.01, 0.01, 0.04), uv.y) + star * 0.8;
    vec3 c = mix(day, night, uNight);
    float column = floor(uv.x * 12.0); // one building per column
    float top = 0.2 + 0.3 * hash(vec3(column, 1.0, 2.0));
    if (uv.y < top) {
        vec3 facade = mix(vec3(0.62, 0.55, 0.50), vec3(0.45, 0.47, 0.52), hash(vec3(column, 4.0, 5.0)));
        c = mix(facade, facade * 0.12, uNight);
        vec2 cell = vec2(uv.x * 72.0, uv.y * 34.0);
        vec2 f = fract(cell);
        float window = step(0.3, f.x) * step(f.x, 0.7) * step(0.25, f.y) * step(f.y, 0.7) * step(uv.y, top - 0.02);
        float lit = step(0.5, hash(vec3(floor(cell), 9.0)));
        vec3 pane = mix(vec3(0.35, 0.45, 0.55), vec3(1.0, 0.78, 0.42) * lit * 1.4 + vec3(0.02), uNight);
        c = mix(c, pane, window);
    }
    if (uv.y < 0.04) c = mix(vec3(0.33), vec3(0.03), uNight); // street
    return toLinear(c);
}

// ---- Shadows ---------------------------------------------------------------------
// 3x3 percentage-closer filtering in a layered 2D shadow map.
float shadowLayer(sampler2DArrayShadow map, float layer, mat4 lightSpace, vec3 position, float bias) {
    vec4 clip = lightSpace * vec4(position, 1.0);
    vec3 p = clip.xyz / clip.w * 0.5 + 0.5;
    if (clip.w <= 0.0 || p.z >= 1.0) return 1.0;
    vec2 texel = 1.0 / vec2(textureSize(map, 0).xy);
    float lit = 0.0;
    for (int x = -1; x <= 1; ++x) {
        for (int y = -1; y <= 1; ++y) lit += texture(map, vec4(p.xy + vec2(x, y) * texel, layer, p.z - bias));
    }
    return lit / 9.0;
}

// Cube map of linear distances: compare |fragment - light| / far with five taps.
float shadowPoint(vec3 position) {
    vec3 d = position - uPointPos;
    float reference = length(d) / uPointFar - 0.002;
    float r = 0.01 * length(d);
    float lit = texture(uPointShadow, vec4(d, reference));
    lit += texture(uPointShadow, vec4(d + vec3(r, r, r), reference));
    lit += texture(uPointShadow, vec4(d + vec3(-r, -r, r), reference));
    lit += texture(uPointShadow, vec4(d + vec3(-r, r, -r), reference));
    lit += texture(uPointShadow, vec4(d + vec3(r, -r, -r), reference));
    return lit / 5.0;
}

// ---- Lighting ----------------------------------------------------------------------
vec3 gDiffuse = vec3(0.0);  // sum of radiance * N.L
vec3 gSpecular = vec3(0.0); // sum of radiance * N.L * (N.H)^shininess

void addLight(vec3 N, vec3 V, vec3 L, vec3 radiance, float shininess) {
    float NdotL = dot(N, L);
    if (NdotL <= 0.0) return;
    vec3 H = normalize(L + V); // Blinn's half vector
    gDiffuse += radiance * NdotL;
    gSpecular += radiance * NdotL * pow(max(dot(N, H), 0.0), shininess);
}

void main() {
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N; // double-sided surfaces: lamp shades, inner glass walls
    vec3 V = normalize(uViewPos - vWorldPos);

    if (uKind == KIND_OUTDOOR) {
        fragColor = vec4(finish(outdoor(vUV)), 1.0);
        return;
    }
    if (uKind == KIND_EMISSIVE) { // light bulbs: unlit, glow with their light
        fragColor = vec4(finish(toLinear(uColor) * 0.25 + uEmission), 1.0);
        return;
    }

    Surface s = surface(vWorldPos);
    // Normal offset: look shadows up slightly above the surface (less acne).
    vec3 shadowPos = vWorldPos + N * 0.02;

    if (dot(uDirRadiance, uDirRadiance) > 0.0) {
        float lit = uShadows ? shadowLayer(uDirShadow, 0.0, uDirLightSpace, shadowPos, 0.0005) : 1.0;
        addLight(N, V, uDirToLight, uDirRadiance * lit, s.shininess);
    }
    if (dot(uPointRadiance, uPointRadiance) > 0.0) {
        vec3 toLight = uPointPos - vWorldPos;
        float d = length(toLight);
        float attenuation = 1.0 / (1.0 + 0.22 * d + 0.20 * d * d);
        float lit = uShadows ? shadowPoint(shadowPos) : 1.0;
        addLight(N, V, toLight / d, uPointRadiance * attenuation * lit, s.shininess);
    }
    if (dot(uSpotRadiance, uSpotRadiance) > 0.0) {
        for (int i = 0; i < SPOT_COUNT; ++i) {
            vec3 toLight = uSpotPos[i] - vWorldPos;
            float d = length(toLight);
            vec3 L = toLight / d;
            // Soft cone edge between the outer and inner angle.
            float cone = smoothstep(uSpotCosOuter, uSpotCosInner, dot(-L, uSpotDir[i]));
            if (cone <= 0.0) continue;
            float attenuation = 1.0 / (1.0 + 0.25 * d + 0.30 * d * d);
            float lit = uShadows ? shadowLayer(uSpotShadow, float(i), uSpotLightSpace[i], shadowPos, 0.0003) : 1.0;
            addLight(N, V, L, uSpotRadiance * cone * attenuation * lit, s.shininess);
        }
    }

    vec3 ambient = mix(uAmbientGround, uAmbientSky, 0.5 + 0.5 * N.y); // hemisphere light
    vec3 specColor = mix(vec3(1.0), s.albedo, s.metal);

    if (uKind == KIND_GLASS) {
        // Schlick-style Fresnel: glass reflects more at grazing angles.
        float fresnel = pow(max(1.0 - abs(dot(N, V)), 0.0), 5.0); // dot can exceed 1 by rounding
        float alpha = clamp(uAlpha + 0.6 * fresnel, 0.0, 0.95);
        vec3 body = finish((ambient + gDiffuse) * s.albedo);
        vec3 highlight = finish(gSpecular * s.specular + ambient * fresnel);
        fragColor = vec4(body * alpha + highlight, alpha); // premultiplied alpha
        return;
    }

    vec3 diffuseAlbedo = s.albedo * (1.0 - 0.8 * s.metal);
    vec3 color = (ambient + gDiffuse) * diffuseAlbedo + gSpecular * specColor * s.specular
               + ambient * specColor * s.metal * 0.6; // metals pick up the room's colour
    fragColor = vec4(finish(color), 1.0);
}
