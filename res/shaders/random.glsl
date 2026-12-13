// Random numbers for sampling: a PCG hash (Jarzynski and Olano, "Hash Functions for GPU
// Rendering", JCGT 2020) used as a generator by hashing its own output.

uint pcg_hash(uint value) {
    uint state = value * 747796405u + 2891336453u;
    uint word  = ((state >> ((state >> 28u) + 4u)) ^ state) * 277803737u;
    return (word >> 22u) ^ word;
}

// A different starting state for every pixel and sample.
uint random_seed(uvec2 pixel, uint sample_index) {
    return pcg_hash(pixel.x + pcg_hash(pixel.y + pcg_hash(sample_index)));
}

// A random number in [0, 1).
float random_float(inout uint state) {
    state = pcg_hash(state);
    return float(state) / 4294967296.0;
}

vec2 random_vec2(inout uint state) {
    float x = random_float(state);
    return vec2(x, random_float(state));
}
