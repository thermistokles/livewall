// livewall: live wallpapers for Linux.
//
// Milestone 1: on X11, open a desktop-type window behind all others and
// render a GLSL shader into it.

#include <cstdio>

#ifndef LIVEWALL_VERSION
#define LIVEWALL_VERSION "dev"
#endif

int main() {
    std::printf("livewall %s\n", LIVEWALL_VERSION);
    return 0;
}
