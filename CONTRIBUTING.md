# Contributing to PortaGallery

Thanks for considering contributing! PortaGallery is a small, early-stage
project, so even bug reports and screenshots help a lot.

## Ways to help

- **Report bugs** using the bug report issue template. Include your OS, app
  version (Settings → Version), and steps to reproduce. A diagnostic log
  (Settings → Diagnostic log location → Copy to Downloads) is very helpful.
- **Test on real hardware** — especially Android devices with USB drives and
  different Linux distributions.
- **Improve the documentation**, including the
  [known issues](README.md#known-issues-and-limitations) list.
- **Pick up a roadmap item** or an existing issue.

## Development setup

1. Install the [Flutter SDK](https://flutter.dev) (stable, 3.29 or newer).
2. Clone the repository and fetch dependencies:

   ```sh
   flutter pub get
   ```

3. Linux desktop builds need `clang`, `ninja`, `pkg-config`, GTK3 headers and
   `mpv`. Android builds need the Android SDK (platform 36), NDK 27, and
   JDK 17.

4. Run the app:

   ```sh
   flutter run -d linux
   flutter run -d android
   ```

## Before submitting a change

```sh
flutter analyze
flutter test
```

Both must pass. Add a test when you fix a bug or add logic that can be tested
without a device — the `test/` directory has examples for EXIF parsing, the
gallery grid, import and provider behavior.

Guidelines:

- Keep changes focused; one fix or feature per pull request.
- Match the existing structure: screens in `lib/screens`, logic in
  `lib/services` and `lib/providers`, shared helpers in `lib/utils`.
- Do not commit build artifacts (`dist/`, `build/`) or personal paths.
- If you change behavior, update the README (features, performance, known
  issues).

## Pull requests

- Describe what changed and why.
- Link the issue it addresses, if any.
- Note how you tested it (platforms and devices).
- For large features, open an issue first to discuss the approach.

## License

By contributing, you agree that your contributions are licensed under the
[MIT License](LICENSE).
