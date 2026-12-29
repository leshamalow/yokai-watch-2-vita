#pragma once
// vita/src/gxm/compose.cpp on Direct3D: what screen::show does on the console, into a picture to look into
#include "gxm/compose.h"
#include "hud.h"

#include <vector>

inline int compose_pc(const hud::Arrangement &a, backend::Image *const pictures[compose::SOURCES], std::vector<uint32_t> *rows) {
    static backend::Image *target = backend::create(backend::Kind::Target, compose::WIDTH, compose::HEIGHT);
    static std::vector<backend::Vertex> vertices(compose::VERTICES);
    compose::Batch batches[compose::PIECES];
    int draws = compose::build(a.pieces, a.piece_count, pictures, vertices.data(), batches);
    backend::Program *program = compose::program(), *plain = compose::plain_program(), *flat = compose::flat_program(), *fine = compose::fine_program();
    if (!target || !program) return -1;
    backend::begin(target);
    for (int i = 0; i < draws; i++) {
        backend::Uniforms u{};
        backend::Sampler s[backend::SAMPLERS];
        s[0] = {pictures[batches[i].source], true, backend::CLAMP, backend::CLAMP};
        compose::uniforms(pictures[batches[i].source], &u);
        backend::draw(batches[i].whole && batches[i].fine && fine ? fine : batches[i].whole && plain ? plain : batches[i].flat && flat ? flat : program, s, u, vertices.data() + batches[i].first, batches[i].count);
    }
    backend::end();
    rows->resize(size_t(compose::WIDTH) * compose::HEIGHT);
    backend::read(target, rows->data());
    return draws;
}
