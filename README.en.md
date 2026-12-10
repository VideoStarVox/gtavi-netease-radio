<p align="center">
  <img src="./assets/banner-en.png" alt="NetEase Radio for GTA VI" width="100%" />
</p>

<p align="center">
  <a href="./README.md">简体中文</a> · <strong>English</strong>
</p>

---

I wanted to cruise around in GTA VI (on Larp) listening to my own NetEase Cloud Music playlists without keeping the desktop app running in the background or installing the full Kerosene menu stack—so I put together this standalone car radio plugin.

The idea started from [spotify-radio-kerosene](https://github.com/Yannam-Builds/spotify-radio-kerosene), then ended up as a ground-up rewrite: no Kerosene dependency at all, just a lightweight `ViceHook.dll` hook. It talks directly to NetEase Cloud Music, plays audio natively via Windows Media Foundation (`MFPlay`), and hosts a tiny local web page (`127.0.0.1:16380`) so you can scan a QR code with your phone once and keep the cookie saved locally.

## What it does

- **Local web QR login with saved cookie**: Spins up a dark local web console bound strictly to `127.0.0.1:16380` with offline-generated QR codes. Scan once with the NetEase Cloud Music mobile app and your cookie is stored locally for future sessions. There is also a manual cookie paste box in case QR login ever acts up.
- **Your library, right in the car**: Daily Recommendations, Personal FM (auto-refills as you listen), your created and subscribed playlists (including Liked Songs), Top/New/Rising charts, plus live track search.
- **Syncs with the in-car radio**: Hop in a car and turn the in-game radio **Off**—NetEase picks right up. Switch back to an in-game station or step out of the car and it pauses automatically (you can toggle pause-on-exit off in the menu if you want the music to keep going on foot).
- **Standalone in-game menu & HUD card**: Press `F5` (or `RB + D-Pad Left` on a controller) to open the built-in menu to switch playlists, change volume or audio quality (`128k` / `320k` / `FLAC`), reposition or resize the translucent now-playing card, or jump straight to the browser console.
- **Zero Kerosene, no desktop player required**: Only needs `ViceHook.dll`. Runs cleanly alongside MenyooDX12, weather fixes, and frame generation setups.

## Installation

1. Make sure you already have `ViceHook.dll` in `Larp\mods\` (Kerosene is **not** needed).
2. Grab the latest release archive from [Releases](../../releases) (e.g. `NetEaseRadio-v0.1.0-Windows-x64.zip`).
3. Extract it straight into your `Larp\` folder so the layout looks like this:

```text
Larp\
├── 网易云电台网页控制台.cmd
└── mods\
    ├── ViceHook.dll
    ├── NetEaseRadio.asi
    └── NetEaseRadio\
        └── NetEaseRadioWeb.exe
```

> Note: Larp loads plugins directly from `mods\`. Do not drop legacy `dxgi.dll` or `xinput1_4.dll` proxies into your game folder.

## First-time login

Both ways share the exact same `cookie.txt` and `config.ini`:

- **Before launching the game (recommended)**: Double-click `Larp\网易云电台网页控制台.cmd`. Your browser will open `http://127.0.0.1:16380`—scan the QR code with the NetEase Cloud Music mobile app, test a song if you like, close the window, and launch the game.
- **From inside the game**: Press `F5` and pick the first menu item to open the local browser console.

Your login cookie is saved strictly to `Larp\mods\NetEaseRadio\cookie.txt` on your own machine and is never sent anywhere else. To switch accounts, hit Logout in the web UI or simply delete `cookie.txt`.

## Controls

| Action | Keyboard | Controller (default) |
| --- | --- | --- |
| Toggle in-game radio menu | `F5` | `RB + D-Pad Left` |
| Navigate / adjust menu | Arrow keys or Numpad `8/2/4/6` | D-Pad |
| Confirm / back | `Enter` / `Backspace` (or Numpad `5/0`) | `A` / `B` |
| Play / Pause (global) | `Alt + P` | Hold `R3 + D-Pad Up` (in car) |
| Next / Previous track | `Alt + →` / `Alt + ←` | Hold `R3 + D-Pad Right / Left` (in car) |

Controller bindings can be switched in the `F5` menu between `R3 + D-Pad`, `A (Play/Pause) / X (Next)`, or `Off`.

## A few things worth knowing

- **Account permissions & greyed-out tracks**: Playback strictly respects whatever your NetEase account has access to—no DRM or VIP bypassing. Unplayable or region/VIP-locked tracks are skipped automatically (up to 5 consecutive hops).
- **Works even with a system proxy on**: Requests and audio downloads try a direct connection first and only fall back to the Windows system proxy if direct fails, so running a VPN/proxy while playing usually won't break domestic CDN playback.
- **Clean local cache**: Cover art and temporary audio files live under `Larp\mods\NetEaseRadio\cache\`. Audio playback rotates between two file slots so it never piles up on disk or litters your `C:` drive.
- **Port fallback**: The local web server binds to `16380` by default and automatically tries up to `16389` if the port is already taken.
- **UI language**: The in-game overlay and local web console UI are currently in Simplified Chinese (matching the NetEase Cloud Music ecosystem).

## Building from source

No Visual Studio required—any `llvm-mingw` (UCRT `x86_64`) toolchain works out of the box. Put `llvm-mingw\bin` in your `PATH`, or pass `-MingwRoot`:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File .\build_mingw.ps1 -MingwRoot "D:\tools\llvm-mingw-ucrt-x86_64"
```

Outputs land in `dist\NetEaseRadio.asi` and `dist\NetEaseRadioWeb.exe`, statically linked with zero extra MinGW runtime DLLs needed.

## Credits & License

- Concept and player card layout inspired by Pranav's [spotify-radio-kerosene](https://github.com/Yannam-Builds/spotify-radio-kerosene) (MIT).
- Bundled/used third-party libraries: [ViceHook SDK](https://github.com/ACDevkit/Kerosene) (MIT; native database under CC BY 4.0), [Project Nayuki QR-Code-generator](https://github.com/nayuki/QR-Code-generator) (MIT), and [nlohmann/json](https://github.com/nlohmann/json) (MIT). See [THIRD_PARTY_NOTICES.md](./THIRD_PARTY_NOTICES.md) for full details.
- Source code in this repository is released under the [MIT License](./LICENSE). GTA VI and NetEase Cloud Music are trademarks of their respective owners; this is an unofficial fan mod with no affiliation to Rockstar Games, Take-Two, or NetEase.
