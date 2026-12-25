# Native game windows on macOS

Apply the Intel patch series to the pinned Wine source and configure an x86_64 build. Run

```sh
sh tests/native-window/check.sh /path/to/patched/wine /path/to/wine-build
```

The feature check feeds Win32 styles and rectangles to winemac. It covers fixed-size and resizable windows, existing client-drawn frames and Win32 fullscreen. The AppKit checks use recorders for window size limits, zoom and cursor clipping. They exercise a clip requested before the window becomes key, a later rectangle, a native Space transition, loss of focus and explicit release.

To try the policy with a game, set the string `NativeGameWindow` under `HKCU\Software\Wine\AppDefaults\<game.exe>\Mac Driver` and restart the game. Use `y` for the native fullscreen button or `free` to also release the cursor in windowed mode. Remove the value to restore the default.

## Desktop probe

Build the probe and run it in a test prefix with `NativeGameWindow=free` set for `SpaceProbe.exe`.

```sh
x86_64-w64-mingw32-gcc space-probe.c -o SpaceProbe.exe -luser32
wine SpaceProbe.exe
```

The program requests a clip before showing its fixed 640 × 480 client. Wine may clear this first request when the foreground changes. Press F6 to request a 65 × 45 rectangle while the window has focus and check that the host pointer can still leave it. Use the green button to enter the Space. The client should grow, and the pointer should now stay inside the requested rectangle. On exit, the client should return to 640 × 480 and the pointer should move freely again. Press F7 and enter the Space once more to check an explicit release. F8 prints the Win32 client and clip rectangles.
