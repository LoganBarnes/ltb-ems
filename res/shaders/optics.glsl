// Fresnel equations and the GGX microfacet distribution, evaluated at four wavelengths at
// once. Include after sampling.glsl. The Fresnel functions match `ltb/ems/optics.hpp`.

// The fraction of unpolarized light reflected where a medium with refractive index
// `eta_outside` meets one with `eta_inside`, arriving at `cos_incident` to the normal from
// outside. 1 under total internal reflection.
vec4 fresnel_dielectric(float cos_incident, vec4 eta_outside, vec4 eta_inside) {
    float cos_i  = clamp(cos_incident, 0.0, 1.0);
    vec4  eta    = eta_outside / eta_inside;
    vec4  sin2_t = eta * eta * (1.0 - cos_i * cos_i);
    vec4  cos_t  = sqrt(max(vec4(0.0), 1.0 - sin2_t));

    vec4 parallel      = (eta_inside * cos_i - eta_outside * cos_t) / (eta_inside * cos_i + eta_outside * cos_t);
    vec4 perpendicular = (eta_outside * cos_i - eta_inside * cos_t) / (eta_outside * cos_i + eta_inside * cos_t);
    vec4 reflectance   = 0.5 * (parallel * parallel + perpendicular * perpendicular);
    return mix(reflectance, vec4(1.0), greaterThanEqual(sin2_t, vec4(1.0)));
}

// The fraction of unpolarized light a conductor with complex refractive index n + ik
// reflects, arriving from air at `cos_incident` to the normal. The exact Fresnel equations
// in real arithmetic (Pharr et al., Physically Based Rendering, 3rd ed., 8.2.1).
vec4 fresnel_conductor(float cos_incident, vec4 n, vec4 k) {
    float cos_i = clamp(cos_incident, 0.0, 1.0);
    float cos2  = cos_i * cos_i;
    float sin2  = 1.0 - cos2;

    vec4 t0         = n * n - k * k - sin2;
    vec4 a2_plus_b2 = sqrt(t0 * t0 + 4.0 * n * n * k * k);
    vec4 t1         = a2_plus_b2 + cos2;
    vec4 a          = sqrt(max(vec4(0.0), 0.5 * (a2_plus_b2 + t0)));
    vec4 t2         = 2.0 * cos_i * a;
    vec4 r_s        = (t1 - t2) / (t1 + t2);
    vec4 t3         = cos2 * a2_plus_b2 + sin2 * sin2;
    vec4 t4         = t2 * sin2;
    vec4 r_p        = r_s * (t3 - t4) / (t3 + t4);
    return 0.5 * (r_s + r_p);
}

// GGX (Trowbridge-Reitz) microfacets with roughness `alpha` (Walter et al., "Microfacet
// Models for Refraction through Rough Surfaces", EGSR 2007). Directions are in the
// surface's frame, with the normal along z.

// The density of microfacet normals `m` (per steradian of m, projected onto the surface).
float ggx_distribution(vec3 m, float alpha) {
    float alpha2 = alpha * alpha;
    float d      = m.z * m.z * (alpha2 - 1.0) + 1.0;
    return alpha2 / (pi * d * d);
}

// Smith's Lambda for direction `v`.
float ggx_lambda(vec3 v, float alpha) {
    float cos2 = v.z * v.z;
    float tan2 = max(0.0, 1.0 - cos2) / max(cos2, 1e-8);
    return 0.5 * (sqrt(1.0 + alpha * alpha * tan2) - 1.0);
}

// The fraction of microfacets visible from `v` (Smith, masking only).
float ggx_masking(vec3 v, float alpha) {
    return 1.0 / (1.0 + ggx_lambda(v, alpha));
}

// The fraction visible from both `v` and `l` (Smith, height-correlated).
float ggx_masking_shadowing(vec3 v, vec3 l, float alpha) {
    return 1.0 / (1.0 + ggx_lambda(v, alpha) + ggx_lambda(l, alpha));
}

// A microfacet normal seen from `v` (z > 0), with a density proportional to how much of it
// `v` sees (Heitz, "Sampling the GGX Distribution of Visible Normals", JCGT 2018).
vec3 sample_ggx_visible_normal(vec3 v, float alpha, vec2 random) {
    vec3  stretched = normalize(vec3(alpha * v.x, alpha * v.y, v.z));
    float length2   = stretched.x * stretched.x + stretched.y * stretched.y;
    vec3  t1        = length2 > 0.0 ? vec3(-stretched.y, stretched.x, 0.0) * inversesqrt(length2) : vec3(1.0, 0.0, 0.0);
    vec3  t2        = cross(stretched, t1);

    float radius = sqrt(random.x);
    float angle  = 2.0 * pi * random.y;
    float p1     = radius * cos(angle);
    float p2     = radius * sin(angle);
    float s      = 0.5 * (1.0 + stretched.z);
    p2           = (1.0 - s) * sqrt(1.0 - p1 * p1) + s * p2;

    vec3 normal = p1 * t1 + p2 * t2 + sqrt(max(0.0, 1.0 - p1 * p1 - p2 * p2)) * stretched;
    return normalize(vec3(alpha * normal.x, alpha * normal.y, max(1e-6, normal.z)));
}
