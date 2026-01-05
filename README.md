# LumenTrace

LumenTrace is a C++20 renderer under development.

## Build

Install CMake 3.25 or later and a C++20 toolchain. Use Visual Studio
Build Tools with the C++ workload on Windows, or GCC and Make on Linux.

```sh
cmake -S . -B build
cmake --build build --config Debug
ctest --test-dir build -C Debug --output-on-failure
```

The CLI is `build/Debug/lumentrace.exe` with Visual Studio and
`build/lumentrace` with Make. Run it with `--help` for usage.

## First render

From the repository root on Windows, run the following command.

    .\build\Debug\lumentrace.exe 256 build\sphere.ppm

With Make or Ninja, run the same arguments through the executable at
`build/lumentrace`. The demo writes a white sphere silhouette on a
black background using one camera ray per pixel.
