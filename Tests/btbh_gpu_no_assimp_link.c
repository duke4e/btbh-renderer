/* The library without assimp (since 0.33.0): CMakeLists.txt compiles the library's sources once more with
   BTBH_GPU_HAS_ASSIMP undefined, as SwiftPM builds them off macOS, Windows and Linux, and links them whole into this
   program, so a symbol that only the assimp build defines fails the build. It runs nothing. */
int main(void) {
    return 0;
}
