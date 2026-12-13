# Native game windows on macOS

Apply the Intel patch series to the pinned Wine source and configure an x86_64 build. Run

```sh
sh tests/native-window/check.sh /path/to/patched/wine /path/to/wine-build
```

The feature check feeds Win32 styles and rectangles to winemac. It covers fixed-size and resizable windows, existing client-drawn frames and Win32 fullscreen. The AppKit checks use recorders for window size limits, zoom and cursor clipping. They exercise a clip requested before the window becomes key, a later rectangle, a native Space transition, loss of focus and explicit release.

To try the policy with a game, set the string `NativeGameWindow` under `HKCU\Software\Wine\AppDefaults\<game.exe>\Mac Driver` and restart the game. Use `y` for the native fullscreen button or `free` to also release the cursor in windowed mode. Remove the value to restore the default.
