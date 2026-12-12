# Native Steam and game windows

On macOS, apply the Intel patches to the pinned Wine source and configure its
x86_64 build. Run:

```sh
sh tests/native-window/check.sh /path/to/patched/wine /path/to/wine-build
```

The first check calls the driver's window feature and title-change functions
with Win32 window data. It covers the Steam opt-in, renaming the library
window, auxiliary windows, fixed-size and resizable games, client-drawn
frames and Win32 fullscreen. The second check records the size limits set
by the AppKit methods in windowed mode, on entry to a Space and on exit.
Neither check starts Steam or needs a logged-in account. Actual window
appearance and fullscreen transitions require a desktop session.
