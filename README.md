# esporga-runner

A headless libretro frontend. It loads a core and a game, runs a fixed number of frames as fast as the core can, and
writes the frame times, screenshots and optional frame dumps. Esporga agents run it for every job; it also works on its
own for benchmarks and picture checks.

Hardware rendering through Vulkan or OpenGL ES (EGL), or the core's software renderer. On Android arm64 it can load a
custom Vulkan driver through [libadrenotools](https://github.com/bylaws/libadrenotools).

## Usage

```
esporga_runner --core <core> --rom <file> --system <dir> --saves <dir> [--frames N]
               [--shot N:<png>]... [--option key=value]... [--options <cfg>] [--dump A:B:<dir>]
               [--frame-log <file>] [--hook-dir <dir> [--driver-dir <dir> --driver-name <lib>]]
               [--api vulkan|gles|software]
esporga_runner --gl-info | --vk-info
```

`--frame-log` gets one line per frame: the frame number and its time in microseconds.

## Build

```
git clone --recursive https://github.com/onnie81/esporga-runner
```

Linux x86_64 (CMake 3.16+, a C++20 compiler):

```
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Linux aarch64, cross (`g++-aarch64-linux-gnu`):

```
cmake -S . -B build-aarch64 -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/aarch64-linux-gnu.cmake
cmake --build build-aarch64
```

Windows x86_64, cross with MinGW-w64 (`g++-mingw-w64-x86-64-posix`):

```
cmake -S . -B build-windows -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-x86_64.cmake
cmake --build build-windows
```

Android (NDK r28), giving `libesporga_runner.so` for the Android agent to start as a process:

```
cmake -S . -B build-android -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE=$ANDROID_NDK/build/cmake/android.toolchain.cmake \
  -DANDROID_ABI=arm64-v8a -DANDROID_PLATFORM=android-29 -DANDROID_STL=c++_static
cmake --build build-android
```

## Third-party code

Git submodules under `externals/`, each under its own license: lodepng (zlib), libretro-common (MIT), Vulkan-Headers
(Apache-2.0 / MIT), libadrenotools (BSD-2-Clause).

## License

MIT. See [LICENSE](LICENSE).
