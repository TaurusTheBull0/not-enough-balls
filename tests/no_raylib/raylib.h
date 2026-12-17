// Not raylib. CMakeLists.txt puts this folder first on the include path of the modules that must
// compile without raylib (see "The raylib boundary" in docs/ARCHITECTURE.md), so that including
// raylib from one of them stops the build here.
#error "this module must compile without raylib: move the raylib call behind renderer.*, sound.* or a ui_*.cpp file"
