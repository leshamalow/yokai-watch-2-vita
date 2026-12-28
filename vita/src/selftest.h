#pragma once
// Checks of the parts this port replaces that need no game: run by the eboot when it has no game
// code, and by the host tests (vita/tests). Returns how many ran; `ok` holds each result.
constexpr int SELFTEST_MAX = 10;
int selftest(bool *ok);
