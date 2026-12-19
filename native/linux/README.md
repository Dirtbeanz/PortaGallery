# PortaGallery Linux (Qt 6)

Native Linux app, C++20 + Qt 6 Widgets. See `native/docs/native-spec.md` for
the shared rules.

Current state: milestone 0 skeleton (empty window, app data paths helper).

## Build and test

Requires Qt 6.4 or newer, CMake 3.21+, and a C++20 compiler.

Debian/Ubuntu packages:

```sh
sudo apt install build-essential cmake qt6-base-dev qt6-base-dev-tools libgl1-mesa-dev
```

Arch Linux:

```sh
sudo pacman -S --needed base-devel cmake qt6-base
```

```sh
cmake -S native/linux -B build/native-linux -DCMAKE_BUILD_TYPE=Debug
cmake --build build/native-linux -j"$(nproc)"
ctest --test-dir build/native-linux --output-on-failure
./build/native-linux/portagallery
```
