# PortaGallery native apps

This folder holds the native apps that will replace the Flutter app:

- `android/` — Kotlin + Jetpack Compose app for Android.
- `linux/` — Qt 6 (Widgets) + C++ app for Linux desktop.
- `docs/` — the shared spec, the parity checklist, and the frozen SQLite schema.

The two apps have separate codebases. They share no code. They share only the
rules in `docs/native-spec.md` and the same on-disk data as the Flutter app.

The Flutter app stays in the repository root until the native apps reach
parity on both platforms.

## Plan

Android goes first, to full parity with the Flutter app. Linux follows with
the same features on the same data.

See `docs/native-spec.md` for the rules and `docs/parity-checklist.md` for the
feature list and current status.

## Build and test

Android (JDK 17, Android SDK platform 36):

```sh
cd native/android
./gradlew :app:testDebugUnitTest :app:assembleDebug
```

Linux (Qt 6.4 or newer, CMake, C++ compiler):

```sh
cmake -S native/linux -B build/native-linux -DCMAKE_BUILD_TYPE=Debug
cmake --build build/native-linux -j"$(nproc)"
ctest --test-dir build/native-linux --output-on-failure
```

Linux AppImage:

```sh
./native/linux/packaging/build_appimage.sh
```

This writes `dist/PortaGallery-x86_64.AppImage`. It needs `appimagetool`.

CI runs both in `.github/workflows/native-ci.yml`.
