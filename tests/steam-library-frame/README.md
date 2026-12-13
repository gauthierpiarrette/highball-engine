# Steam library frame on macOS

Apply the Intel patch series to the pinned Wine source and configure an x86_64 build. Run

```sh
sh tests/steam-library-frame/check.sh /path/to/patched/wine /path/to/wine-build
```

The fixture passes window titles and styles to winemac and records its calls to AppKit. Renaming a window to or from `Steam` must send the original 800 × 600 content rectangle after updating the style. A second title update on the same side of the match must keep that frame. Auxiliary windows keep their original decoration.

To try the frame in Steam, set the string `NativeSteamLibraryWindow` to `y` under `HKCU\Software\Wine\AppDefaults\steamwebhelper.exe\Mac Driver`, then restart Steam. Steam keeps its own controls below the AppKit title bar. Remove the value and restart Steam to restore the default.
