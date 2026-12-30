# Building engine-ut2004

The engine source of the UT2004 (Unreal Engine 2.5) port: native Linux and Windows binaries, an Android
library and the WebAssembly artifact the frontend serves. Game assets live out of tree; only the web link reads
two files from them (`-DUE_ASSETS_DIR`).

## Prerequisites

Package names are Debian/Ubuntu; [README.md](README.md) has the Arch equivalents. Every native preset except
`native64`/`windows64` is 32-bit (`-m32`), which needs an i386 multiarch sysroot.

```bash
# compilers and tools (the system gcc; CMake >= 3.21)
sudo apt install gcc g++ cmake git python3

# 32-bit native presets
sudo dpkg --add-architecture i386 && sudo apt update
sudo apt install gcc-multilib g++-multilib
sudo apt install libc6-dev:i386 linux-libc-dev:i386 zlib1g-dev:i386 \
                 libx11-dev:i386 libxext-dev:i386 libxrandr-dev:i386 \
                 libxcursor-dev:i386 libxi-dev:i386 libxinerama-dev:i386 \
                 libxss-dev:i386 libxxf86vm-dev:i386 libxkbcommon-dev:i386 \
                 libgl1-mesa-dev:i386 libglu1-mesa-dev:i386 libegl1-mesa-dev:i386 \
                 libgles2-mesa-dev:i386 libdrm-dev:i386 libgbm-dev:i386 \
                 libwayland-dev:i386 libdecor-0-dev:i386 \
                 libasound2-dev:i386 libpulse-dev:i386 libdbus-1-dev:i386 \
                 libibus-1.0-dev:i386 libudev-dev:i386
#   SDL2 and openal-soft are built from source and probe for each of these; a missing
#   one does not fail the configure, it drops a backend.
#   native64: the same packages without the :i386 suffix.

# web presets: Emscripten 5.0.7; source emsdk_env.sh before any wasm preset (the presets read $EMSDK)
git clone https://github.com/emscripten-core/emsdk <emsdk>
<emsdk>/emsdk install 5.0.7 && <emsdk>/emsdk activate 5.0.7

# Windows cross-builds (optional): the posix thread model
sudo apt install g++-mingw-w64-i686-posix g++-mingw-w64-x86-64-posix
```

The first configure of a build directory needs the network: SDL2, openal-soft, GL4ES and the Karma SDK +
recovered sources are FetchContent'd into `build-*/_deps/`. A branch ref is re-fetched on every configure
(`cmake --preset …`), never by a plain `cmake --build`.

## Build

Configure with the preset, then build. Each preset has its own `build-<preset>/` directory.

```bash
cmake --preset native && cmake --build --preset native -j"$(nproc)"
#   -> build-native/Source/SDLLaunch/ut2004-pixo.bin (+ libopenal.so beside it)

source <emsdk>/emsdk_env.sh
cmake --preset wasm-perf -DUE_ASSETS_DIR=<UT2004 folder> && cmake --build --preset wasm-perf -j"$(nproc)"
#   -> build-wasm-perf/Source/SDLLaunch/SDLLaunch.{js,wasm,data} + meta.json + SDLLaunch.js.symbols
```

`UE_ASSETS_DIR` is required by the web presets: it is the UT2004 folder holding `System/`, and the link embeds
`System/Build.ini` and `System/Packages.md5` from it (the two boot inis come from `Engine/Config/web`). The
configure stops early if the files are not there. The native presets read no assets at build time.

## Presets

`cmake --list-presets` lists them.

| Preset | What it builds | Output (in `build-<preset>/Source/SDLLaunch/`) |
|---|---|---|
| `native` | 32-bit Linux (the default width): SDL2Drv + OpenGLDrv + GL4ESDrv + PixoDrv in one binary, the recovered Karma | `ut2004-pixo.bin` |
| `native64` | 64-bit Linux, the same engine and Karma at LP64; no Pixomatic (32-bit only) | `ut2004.bin` |
| `native-sse` | 32-bit with SSE float math (`UE_FPMATH_SSE`), no Pixomatic: the pointer-width control of the Karma trace gate | `ut2004.bin` |
| `legacy-karma` | `native` with MathEngine's prebuilt i386 archives as the physics (`BUILD_KARMA_REF`): the A/B reference | `ut2004-legacykarma-pixo.bin` |
| `native-nokarma` | `native` without physics (`USE_KARMA_DECOMP=OFF`) | `ut2004-nokarma-pixo.bin` |
| `windows` | 32-bit Windows (MinGW-w64 cross) with Pixomatic and the recovered Karma | `ut2004-pixo.exe` + `pixomatic.dll` + `OpenAL32.dll` |
| `windows64` | 64-bit Windows (LLP64) with the recovered Karma; no Pixomatic | `ut2004.exe` + `OpenAL32.dll` |
| `windows-nokarma` | `windows` without physics | `ut2004-nokarma-pixo.exe` |
| `wasm` | the web dev build and the shipped `-debug` binary: `-O2 -g`, assertions, exception catching | `SDLLaunch.{js,wasm,data}` |
| `wasm-debug` | `-O0 -g` (GL4ES stays `-O2`): when the optimiser is the suspect | same |
| `wasm-perf` | the shipping web build: `-O3 -g0`, no assertions, a side symbol map, `-sEXCEPTION_STACK_TRACES` (a throw nothing catches, an `appError`'s or an `appThrowf`'s, reaches the page named after its type, with the stack from the throw site) | same |
| `wasm-nokarma` | `wasm-perf` without physics | same |
| `wasm-karmadecomp-debug`, `wasm-karmadecomp-perf` | aliases of `wasm-debug` / `wasm-perf` (`USE_KARMA_DECOMP` is already the default) | same |

The binary name says what it contains beyond the base set: `-legacykarma` or `-nokarma` for the physics, `-pixo`
for Pixomatic. The web keeps the `SDLLaunch` name; Android builds `libUT2004.so`.

Every Linux and Windows preset also builds the command-line tool, headless (no render device, viewport or audio):
`build-<preset>/Source/UCC/ucc-bin` on Linux, `ucc.exe` on Windows. It runs the dedicated server
(`./ucc-bin server "DM-Rankin?game=XGame.xDeathMatch" -port=7777`) and the commandlets but `make` and the editor
ones (no Editor target is built); it reads `UT2004.ini` and writes `ucc.log`. SIGTERM (Linux) or the console's
Ctrl-C (Windows) asks a server to exit cleanly; Ctrl-C before its main loop, or in another commandlet, ends the program
at once. `./ucc-bin help` lists the commandlets.

The Linux binaries carry the RUNPATH `.` and nothing else (CMake's build RPATH is off): they find `libopenal.so` and
anything else shipped beside them from their `System/` folder.

## Options

| Option | Default | Effect |
|---|---|---|
| `UE_ALLOW_64BIT` | OFF | x86 Linux/Windows build x86_64 instead of `-m32` (`native64`, `windows64`). `UE_PTR_BYTES` is the width the build produces. |
| `UE_ASSETS_DIR` | (none) | web presets: the UT2004 folder holding `System/` (required). |
| `UE_WEB_PERF`, `UE_WEB_DEBUG` | OFF | the web build mode: `-O3 -g0` / `-O0 -g`; neither = `-O2 -g`. Set by the presets. |
| `UE_WEB_ASSERTIONS` | OFF | assertions + exception catching on top of the perf build (a diagnostic build). |
| `UE_WITH_PROXYNET` | ON | web: build ProxyNetDrv (joining native servers through a game proxy) and link its shim. |
| `UE_BUNDLED_OPENAL` | ON | native Linux: build openal-soft (EAX on) and put `libopenal.so` beside the binary; OFF dlopens the system library. |
| `UE_FPMATH_SSE` | OFF | 32-bit x86: `-msse2 -mfpmath=sse` (the `native-sse` preset). |
| `USE_KARMA_DECOMP` | ON | link the recovered Karma (`metoolkit_decomp::all`). |
| `BUILD_KARMA_REF` | OFF | link MathEngine's prebuilt i386 archives instead (32-bit x86 Linux only; refused elsewhere). |
| `USE_PIXOMATIC` | OFF (ON in the 32-bit native and Windows presets) | build PixoDrv (32-bit x86 only; refused at 64-bit). |
| `UE_PIXODRV_O0` | OFF | compile PixoDrv at `-O0` (a diagnostic). |
| `UE_KARMA_O2_FILES`, `UE_KARMA_O2_OPTIONS`, `UE_KARMA_PIN_WEB` | empty, `-O2`, OFF | measure the recovered Karma's `-O0` pin (below). |
| `UE_ENGINE_TU_FILES`, `UE_ENGINE_TU_OPTIONS` | empty | extra compile options for matching Engine sources (a bisect aid). |
| `UE_BUILD_GLTEST` | OFF | native Linux: build `GLTest`, which draws synthetic scenes through OpenGLDrv or OpenGL4Drv without game assets; `tools/dev/gltest/run.sh <build dir> <out dir>` compares them. |
| `KD_CENSUS` | OFF | instrument the recovered Karma with a per-function call counter (never a shipping build). |
| `GL4ES_GIT_REPOSITORY`, `GL4ES_GIT_TAG` | `10-p/gl4es`, `ufront` | the GL4ES source; stock upstream is `ptitSeb/gl4es` `v1.1.6` (wrong cubemaps). |
| `KARMA_DECOMP_GIT_TAG` | `main` | the metoolkit-karma-decomp revision. |

A local checkout replaces any fetched dependency: `-DFETCHCONTENT_SOURCE_DIR_GL4ES=…`,
`-DFETCHCONTENT_SOURCE_DIR_METOOLKITKARMADECOMP=…` (also how to build offline).

## Karma

Karma (MathEngine `metoolkit`) is UT2004's physics: Onslaught vehicles and ragdolls. The SDK and its recovery as
portable C live in [10-p/metoolkit-karma-decomp](https://github.com/10-p/metoolkit-karma-decomp), fetched at
configure time; this repository holds the engine-side bridge (`Source/Engine/Src/K*.cpp`, `KarmaSupport.cpp`) and
the CMake that links it. Three arms:

| | links | presets |
|---|---|---|
| `USE_KARMA_DECOMP=ON` (default) | `metoolkit_decomp::all`, the recovered sources | every preset that does not say otherwise, Android included |
| `BUILD_KARMA_REF=ON` | MathEngine's shipped i386 Linux archives (+ `KarmaGlibcCompat.c`) | `legacy-karma` |
| both OFF | nothing (`NO_KARMA=1`) | `*-nokarma` |

- `BUILD_KARMA_REF` is 32-bit x86 Linux only. Windows is refused: MinGW links MathEngine's win32 archives, but GNU
  ld drops their cross-object COMDAT relocations (`call` with displacement 0 at 42 sites in the collision core), so
  the binary would corrupt its stack in collision detection.
- The recovered C is compiled at `-O0` on native and Windows while the engine keeps `-O2`: at `-O2` GCC's
  value-range propagation folds two matrix loops of
  `MdtKea/keaCalcIworldandNonInertialForceandVhmf_vanilla.c` whose decompiled subscripts run past the inner array.
  The web builds it at `-O2`/`-O3` (clang does not draw that inference). `UE_KARMA_O2_FILES` (a regex over source
  basenames) and `UE_KARMA_O2_OPTIONS` compile matching sources with other options; `UE_KARMA_PIN_WEB` applies the
  pin to the web build.
- `-KTRACE=<path>` (requires `-FIXEDFPS=<n>`) writes one CSV row per simulated body per frame; `-KTRACECONTACTS`,
  `-KTRACEBONES`, `-KTRACEEVERY=`, `-KTRACEFRAMES=`, `-KTRACECONSOLE` refine it. The trace gates are that
  repository's `decomp/test/ut2004/`.
- A build directory configured with `USE_KARMA_DECOMP=OFF` keeps it (an existing cache wins over the default);
  the configure says `Physics: NO_KARMA` every time.

## The web build

- A bare loader: `SDLLaunch.{js,wasm,data}` (`loaderStyle=global-module`), injected by the frontend's host page,
  which also injects the browser glue. Only the thin shims in `vendor/glue/` are baked in (`net-shim.js`,
  `wasmfs-shim.js`, `proxynet-shim.js`, and `webgl-shim.js`, Emscripten's canvas resize made to survive a lost WebGL
  context); `vendor/glue/ue_abi.h` is the ABI (version 2) and the source of `meta.json`'s `abiVersion`.
- The engine runs on a worker (`-sPROXY_TO_PTHREAD`, `#canvas` transferred to it). The viewport creates the WebGL
  context itself, WebGL 2 only (`-sMIN_WEBGL_VERSION=2`), on which GL4ES runs its OpenGL ES 3 back end; a browser
  without WebGL 2 gets no render device (`Could not create WebGL 2 context on the worker`). Each frame yields to the
  worker's event loop until the display's next frame (`-TIMERFRAMES`: from timers, e.g. for a benchmark).
- Files go through WasmFS with a JS-implemented backend that forwards every file operation to the host.
- `meta.json` records the ABI version, the git sha, the emcc version and every fetched dependency as
  `<repo>@<branch|tag>` (`local:<path>` for a local override; `cmake/ArtifactDeps.cmake`).
- The link raises Emscripten's client-array temp buffer (`MAX_TEMP_BUFFER_SIZE`) to 16 MB and verifies the patch.
- The perf build writes `SDLLaunch.js.symbols`, a side symbol map that resolves a crash offset to a function name
  offline. It names every private engine symbol: never publish it.
- Not used: Closure (would mangle the baked JS) and LTO (could drop the `AUTO_INITIALIZE_REGISTRANTS_*`
  constructors that `--whole-archive` keeps).

## Audio

ALAudio runs on openal-soft everywhere: the `10-p/openal-soft-web` fork (`ufront/web`) is linked static into the
wasm and built shared for Android and native Linux; Windows stages OpenAL Soft's official DLL as `OpenAL32.dll`
(`cmake/OpenALMingw.cmake`). ALAudio loads `AL_DLL` first (`libopenal.so` / `OpenAL32.dll`) and falls back to the
system library (`libopenal.so.1`; the retail `DefOpenAL32.dll` on Windows). The library is dlopen'd at audio init,
never linked as DT_NEEDED. A run tree that takes the Linux binary takes `libopenal.so` with it. On Android it plays
through OpenSL ES and is built without C++20 modules (`ALSOFT_ENABLE_MODULES=OFF`) and without RTKit.

Voice chat is in every build: the Speex codec from `Thirdparty/Speex`, and OpenAL's capture device as the microphone
(the web's is in the fork's `web` backend). It is opened at the first press of the talk key (`VoiceTalk`, F) in a network
game and records while the key is held; Android and the browser ask the player then. A game without teams talks on the
Local channel by default (`[Engine.PlayerController] DefaultActiveChannel`), which reaches 1000 units.

## Render devices and drivers

| Switch | Render device | Built in |
|---|---|---|
| `-GL4ESRENDERER` | `GL4ESDrv.GL4ESRenderDevice` | every build (the default on the web and Android) |
| `-OPENGLRENDERER` | `OpenGLDrv.OpenGLRenderDevice` | native and Windows (the native ini's default) |
| `-OPENGL4RENDERER` | `OpenGL4Drv.OpenGL4RenderDevice` | every build (never the default) |
| `-SOFTWARERENDERER` | `PixoDrv.PixoRenderDevice` | 32-bit native and Windows (`USE_PIXOMATIC`) |
| `-NULLRENDERER` | `Engine.NullRenderDevice` | every build |

The first `-*RENDERER` switch on the command line decides; a device the build lacks is logged (`render device <X> not
available`) and the default stays. The switch's settings are session values until its device has started (the
client's viewport has it after `Engine->Init`, its first mode set done); then they are written to the ini. Whatever
ends the game before that, an error, a crash or a signal, leaves the ini as it was. A device that gets no window or GL
context stops the game with `Render device <X> could not start` (after the `SDL_GL_CreateContext failed` warning). GL4ESDrv needs an OpenGL ES context: on Windows a driver with
`WGL_EXT_create_context_es2_profile`, or `libEGL.dll` and `libGLESv2.dll` (ANGLE) beside the exe. With no switch, the launcher replaces any `ViewportManager`,
`RenderDevice` or `AudioDevice` the ini names but the build lacks: the viewport with `SDL2Drv.SDL2Client`, the
render device with OpenGLDrv then GL4ESDrv, the audio device with ALAudio (or `UseSound=False`); on the web a stock
`IpDrv.TcpNetDriver` becomes `WebRTCDrv.WebRTCNetDriver`. `-NoReplaceViewport` and `-NoReplaceRenderDevice` turn
the first two replacements off.

- `[<Device>] NumAASamples` (OpenGLDrv, GL4ESDrv; 0 = off): MSAA sample count. The native ini ships 0, the web ini
  4. On the web it decides the WebGL `antialias` flag only. An ini without the key is read through the old
  `MultisampleBuffers`/`MultisampleSamples` pair.
- OpenGL4Drv draws every pass with a GLSL program, on an OpenGL 4.1 core context (the newest macOS has), an OpenGL ES
  3.0 one or WebGL 2; `[OpenGL4Drv.OpenGL4RenderDevice] UseOpenGLES=True` asks for ES 3.0 on the desktop, and a GPU
  without OpenGL 4.1 gets it anyway. `Source/OpenGL4Drv/Src/OpenGL4Programs.cpp` generates a program per kind of pass
  and draws with one general program until the driver has built the pass's own in the background.
  `UseGeneralShader=True` there draws with the general program only; `-UFRONTLOG` logs what is built. World-space
  texture coordinates and spotlight directions follow D3D9Drv.
  Terrain layers are blended in one pass: `ATerrainInfo::GenerateMergedPasses` groups the triangles by the layers they
  show and `SetTerrainLayers` blends up to four bitmap layers in one program; triangles whose layers few others share
  have a pass for each layer, as the other devices give every triangle.
- DXT textures (GL4ESDrv, OpenGL4Drv) go to the GPU as they are where it has S3TC. Where it has not, they are
  transcoded at upload to ASTC 4x4 (decoded at 8-bit precision where the GPU offers it) or ETC2, and only with neither
  decoded to RGBA8 (`LIBGL_AVOID16BITS` in gl4es). gl4es does it for GL4ESDrv; OpenGL4Drv does it itself
  (`Source/OpenGL4Drv/Src/GL4Transcode.cpp`) with the encoders of gl4es's `texencoders` library. The transcode
  happens in the texture precache at level load (`Finished precaching textures in <s> seconds`).
- OpenGLDrv and GL4ESDrv share their quality settings: render targets on (`UseRenderTargets`), 16x anisotropic
  filtering clamped to the GPU's maximum, all texture units, trilinear; an ini without the device's section gets
  them as compiled defaults.
- `[<Device>] UseHardwareGamma` (OpenGLDrv, GL4ESDrv, PixoDrv; default False; `-NOGAMMA` forces it off): the
  in-game gamma reprograms the display's ramp; RestoreGamma puts back the ramp found at startup.
- `UseBicubicLightmaps` in `[OpenGLDrv.OpenGLRenderDevice]` and `[GL4ESDrv.GL4ESRenderDevice]` (compiled default
  True, so an ini without the key filters; the shipped inis do not set it; read when the device starts): the
  passes that carry a lightmap (BSP) draw through GLSL programs that do what their fixed-function texture stages do
  and read the lightmap as a cubic B-spline; every other pass stays fixed function. Where the lightmap is magnified
  the read takes four bilinear taps of its base level, elsewhere the stage's own lookup. It costs those taps and
  the B-spline weights in the fragment stage of lightmapped pixels, and one program per kind of lightmap pass,
  compiled the first time such a pass is drawn. `Source/OpenGLDrv/Inc/FixedFunctionPrograms.h` generates the
  programs for both devices (gl4es converts them on GL ES and WebGL). The device needs GLSL (and, under gl4es,
  highp fragment floats); without it, or with False, every pass is fixed function, and a pass whose program does not
  compile or link (a warning with the source) draws fixed function too. The mode set logs the filter once a process:
  `OpenGL: Lightmap filter: ...` or `GL4ES: Lightmap filter: ...`, then `bicubic (cubic B-spline, GLSL programs)`,
  `bilinear (fixed function)` (False) or `bilinear (fixed function: UseBicubicLightmaps needs ...)`. The lightmaps
  of a level share 512x512 atlases and the vertices carry no lightmap rectangle, so at a surface's edge the filter
  reads the neighbouring texel of the atlas at 1/48 of the weight per axis (1/24 in a corner).
- Pixomatic's JIT runs code from the heap: on Linux the launcher re-execs itself with `READ_IMPLIES_EXEC` when the
  resolved render device is Pixomatic.

## Settings and commands of this port

- `-ini:<File>:[<Section>]:<Key>=<Value>` writes a config value straight after the config cache loads (`User` /
  `System` are the generic file names); one `Ini override:` log line each.
- `-UFRONTLOG` adds the port's diagnostic and repeated log lines: `[AutoFOV]` and `[AutoFOVUI]`, the 10 s
  `[NET-TRAFFIC]` traffic and replication windows, the `[NET-TRAFFIC]` join steps on stdout (the server's accepted
  connection, `NETSPEED`, `LOGIN`, `WelcomePlayer`, `JOIN request` and `JOIN SUCCEEDED`; the client's `WELCOME`,
  `Sending JOIN` and `HandleClientPlayer`), the `[WebRTC]` receive counts, the `[ENGINE-DBG]` boot steps,
  the menu-cursor handover (`SDL2: menu cursor:`), GL4ES's initialization steps, the `UseHardwareGamma=` (OpenGLDrv,
  GL4ESDrv) and `Vertex buffers:` (GL4ESDrv) lines of every mode set, OpenGLDrv's and GL4ESDrv's device information
  of every mode set after the process's first (the `GL_VENDOR`/`GL_RENDERER`/`GL_VERSION` lines, the `Device
  supports:` list, the buffer formats, anisotropy, multisampling, pixel shaders, render targets and the lightmap
  filter), and the EAX room-effect line. Status lines, warnings, errors and command answers are logged either way.
- `[ufront.AutoFOV]` (`AutoFOV`, `ReferenceAspect`, `WeaponScale`, `AutoFOVUI`, `UIScale`, `UIFit`): aspect-correct
  field of view, HUD scale, and the HUD, menus and loading screens in a centred 4:3 rectangle (both `Default.ini`
  sets document the keys).
- `[ufront.Shadows]` `CullDistance` / `FadeExponent`: the pawn-shadow range and fall-off (retail 1200 / 2.0; the
  native, web and Android inis ship 4800).
- `[Engine.Engine] FrameRateCap=<fps>`: caps a game with no tick rate of its own.
- `[Engine.GameEngine] FpsLogSeconds=<s>` / `FPSLOG <s>`: an `FPS:` log line per interval.
- `WHEREAMI` / `TELEPORT <x> <y> <z> [<yaw> [<pitch>]]`: allowed in a standalone game and for a listen server's
  host; `[Engine.GameEngine] AllowNetCheats=True` (test harnesses only) opens them elsewhere.
- `FLUSHCONFIG`: write the config cache to disk now.
- `RELAUNCH [<arguments>]` (Epic's command; the menus' restart and a mod's activation, `-mod=<folder>`, use it): the
  game exits and its running executable starts again with the arguments (Linux and Windows; Android and the web only
  exit). With `-server` (Host Game's Dedicated button: `<url> -server`) the UCC takes over instead: `./ucc-bin server
  <url>` on Linux (in an `xterm` when one is installed), `ucc.exe server <url>` on Windows; on the web it is a fatal
  error, `Failed to launch process. Relaunch: <arguments>`. On a server's level, and while one of its scripts is left,
  the command is refused and logged. Its line can name the settings files in use, a log and an installed mod, and no
  other file, command or setting. A key's binding or an alias never runs it. With `[ufront.Servers]
  OriginalServerScripts=True` none of this applies.
- Fullscreen: Alt+Enter and `TOGGLEFULLSCREEN` switch between the window and fullscreen, and `[SDL2Drv.SDL2Client]
  StartupFullscreen` starts in fullscreen. Alt+Enter switches once per press (held, its key repeat switches nothing),
  and its Enter never reaches the menus, the console or the game, also when Alt is let go first. On the native desktop, with `BorderlessFullscreen` (True) fullscreen is
  SDL's desktop fullscreen: the window covers its display at the display's own resolution, the game renders at that
  size (`SDL2Viewport: borderless fullscreen at <w>x<h>`), `FullscreenViewportX/Y` are left as they are, and a
  fullscreen `SETRES` (the Display settings' resolution) is not applied there (`SETRES <w>x<h> not applied: borderless
  fullscreen stays at <w>x<h>`); a windowed `SETRES` at the borderless size (the Display settings' Full Screen box)
  leaves fullscreen as Alt+Enter does. With `False` fullscreen is exclusive: the display changes to the mode nearest
  `FullscreenViewportX/Y`, and `SETRES` changes the mode and keeps its size there. Leaving fullscreen gives the window
  back `WindowedViewportX/Y`. The web and Android builds do not read the key.
- `[SDL2Drv.SDL2Client] UseJoystick` (on by default): game pads, one pad (the first connected), the shared button
  map, sticks sent as rates. In play the left stick is the move stick: its deadzone is radial (0.12, rescaled from its
  edge for a spectator), so every direction between the axes keeps both parts. Out of it a player with a pawn gets the
  direction at full length on the axes, so it sets off at once as on a key, and, with `[SDL2Drv.SDL2Client] PadTiltSpeed` (on unless the ini says False), the tilt past the dead zone is that share of full speed (`GMoveStickPawn`, `GMoveStickSpeed`, read in `APawn::calcVelocity`). On a client of a server the server moves the player at its own speed and corrects the client. With the switch off, a tilt below `[SDL2Drv.SDL2Client] PadWalkTilt` (0.5 of the stick's travel; 0 never) walks, as the Walking button does: the stick keeps a bit of its own set in the player's `bRun` (the Walking
  key writes the whole byte; the stick sets its bit again the next update), and the moves a client sends to its server
  carry `bRun`. While a menu is up, any pad button or a stick leaving its rest position takes the
  cursor until the mouse moves: the GUI draws it and the system cursor is hidden. Only while the pad has the cursor
  (that press included) do its controls act on the menu; in play and while the mouse has the cursor they give their
  game keys and axes. The left stick moves the cursor, linear past the deadzone, across the viewport's width in
  `[SDL2Drv.SDL2Client] PadCursorSeconds` (3.0) at full tilt (in fullscreen, where the GUI adds up the mouse axes
  itself, times the menu mouse sensitivity). Primary fire (right trigger and bumper) clicks the left button and alt
  fire the right; A clicks the control under the pad's cursor as primary fire does, and with no control there (or
  before the pad's cursor shows) is Enter, which activates the focused control; B is Escape (back), and the D-pad the
  arrow keys, an arrow no control uses moving the focus as Tab does (down and right to the next control, up and left
  to the previous one). A key-binding page waiting for a key gets the pad's own keys. The right stick's click is `Joy9`, Use (entering a vehicle); the left stick's click is `Joy8`, Duck.
- `-usehomedir`: user files under `~/.ut2004` instead of beside the game (the default).
- A key-less install generates its CD key (63 bits of OS entropy) and saves it to `System/cdkey`.
- `UT_NO_FAULT_HANDLER=1` (Android: `adb shell setprop debug.ut2004.nofault 1`): leave hardware faults to the OS's
  crash reporter instead of the engine's handler.

## Windows

The MinGW-w64 cross build uses `cmake/toolchain-mingw-w64.cmake` (the presets select it; its thread model is
`posix`, which the engine needs; an MSYS2 `MINGW32` prompt builds the same presets without it). `UnUnix.cpp` is the
platform layer there too (LoadLibrary/GetProcAddress with `--export-all-symbols`); the C++ runtime and winpthread
are linked statically, so the exe needs only system DLLs plus `OpenAL32.dll` (and `pixomatic.dll` on the 32-bit
preset, a load-time import). The game is a Windows-subsystem program: no console window, the log is
`System/UT2004.log` (stdout carries it only when the program inherits one). A hardware fault, `std::terminate` and
`abort` log the image base and raw addresses for `addr2line -e ut2004.exe`. `ucc.exe`, the retail UCC's name, is a
console program that imports system DLLs only; it reads its arguments as `ucc-bin` does (the ones after the
commandlet's name), and a SIGINT to the wine process reaches it as Ctrl-C.

## Android

`Android/` is a Gradle/NDK project (Android Gradle plugin 9.4.0, Gradle 9.6.0 through the wrapper) whose
`externalNativeBuild` points at this repository's root `CMakeLists.txt` (`targets SDLLaunch ut2004_android_bridge
OpenAL`), built for `armeabi-v7a`, `arm64-v8a` and `x86_64` in one APK (x86 Chromebooks and the emulator run the
last). It needs platform 36 (`compileSdk`; `targetSdk` is 34, `minSdk` 24), build-tools 36.0.0, NDK
28.2.13676358 and CMake 4.1.2 or newer. Ubuntu's packages install the SDK parts into `/usr/lib/android-sdk`;
`local.properties` names it and the distribution's CMake:

```bash
sudo apt install openjdk-17-jdk cmake ninja-build adb google-android-cmdline-tools-19.0-installer \
  google-android-platform-36-installer google-android-build-tools-36.0.0-installer google-android-ndk-r28c-installer
printf 'sdk.dir=/usr/lib/android-sdk\ncmake.dir=/usr\n' > Android/local.properties
```

```bash
cd Android
./gradlew :app:assembleRelease      # -> app/build/outputs/apk/release/app-release.apk (assembleDebug: debuggable)
#   -PnoKarma            no physics
#   -PkarmaDir=<path>    a local metoolkit-karma-decomp checkout
#   -Psdl2Dir=<path>     a local SDL2 checkout (or SDL2_SOURCE_DIR)
#   -Pgl4esDir=<path>    a local gl4es checkout (or GL4ES_SOURCE_DIR)
#   -Px86abi             also 32-bit x86 (an emulator control, not for shipping)
```

- Signing: every variant is signed with the key the Gradle property `ueAndroidSigning` names, a properties file kept
  outside the repository (`storeFile`, `storePassword`, `keyAlias`, `keyPassword`), set in `~/.gradle/gradle.properties`
  or as `UE_ANDROID_SIGNING`. One key signs every release, so each APK installs over the last; without the property
  the build uses the debug key.
- The Android inis (`Engine/Config/android/Default.ini` and `DefUser.ini`, generated by `tools/dev/sync-android-ini.py`
  from the native ones: `RenderDevice=GL4ESDrv.GL4ESRenderDevice`; `--check` fails when they are not that) are in the
  APK and installed into the game folder's `System/` before every start, only where they differ, so the pad layout
  (the right stick's click is Use) comes with the app. `UT2004.ini` and `User.ini` are never installed: the engine
  derives them from these on a folder without them, and a `User.ini` that exists keeps its own bindings.
- The Gradle daemon runs on an installed JDK 17 (`Android/gradle/gradle-daemon-jvm.properties`), whatever `java` is
  on the `PATH` or Android Studio's own JDK.
- The SDK in `/usr/lib/android-sdk` is read-only, so a part the Gradle plugin would download instead fails the build
  with its name.

In play the touch overlay (`GameActivity.java`, into `Source/SDL2Drv/Src/SDL2Viewport.cpp`) has a move stick on the
left half, drag-look on the right and FIRE, ALTFIRE, JUMP, CROUCH, NEXTWEAPON and MENU buttons. The move stick moves
in the drag's direction and tilts fully as the launcher's "Touch move stick" settings say: full speed at a drag of
12 dp from where the finger is held (4 to 60) and a dead zone of 3 dp for a resting finger (0 to 10, always below full
speed), saved with the launcher's other settings and handed to the game when it starts
(`GameActivity.EXTRA_MOVE_FULL_TILT_DP`, `EXTRA_MOVE_DEAD_ZONE_DP`); past full tilt the held point follows the finger.
It never walks. A real pad's button, or a stick, trigger or hat pushed half way (Android's input events,
`GameActivity.dispatchKeyEvent`/`dispatchGenericMotionEvent`), hides the overlay; a touch on the screen shows it again
(in play that touch does nothing else; in a menu it is still the menu's mouse click).

Gyro aiming is the launcher's "Gyro aiming" switch (off by default) and its horizontal and vertical sensitivities (0.1
to 5, 1 by default), saved with the other settings and handed to the game when it starts (`GyroAim.EXTRA_GYRO_AIM`,
`EXTRA_GYRO_YAW_SCALE`, `EXTRA_GYRO_PITCH_SCALE`). A sensitivity is view degrees per device degree: at 1 the view
turns as far as the device. `GyroAim.java` reads the gyroscope and gravity while the game is in front, in either
landscape: tilting the device's top edge towards the player looks up; left and right is the turn about the world's
vertical ("player space": turning the device, and twisting it like a wheel once it is tilted back), never more than
the device's own turn and twist. In play `USDL2Viewport::UpdateInput` adds the turn to the player's `aTurn` and
`aLookUp` in whole rotation units (65536 a turn, the rest carried to the next tick), past ReadInput's and
PlayerInput's scales, so the mouse's sensitivity, smoothing and inversion do not change it. The zoom slows it as it
slows the mouse: the turn is times `DesiredFOV / DefaultFOV` (the lightning gun's and the sniper rifle's zoom; 1
unzoomed, at any aspect ratio, since AutoFOV widens only the drawn view). While a menu is up, or over a load (the game
not ticking for half a second), it is dropped. There is no smoothing, acceleration or dead zone. With `-UFRONTLOG` the
log has the totals once the gyro rests (`Gyro: <yaw> degrees right and <pitch> up in play in all, <n> yaw and <n> pitch
units (zoom <z>)`: the degrees before the zoom, the units after it, the zoom of the last turn).

In the background (the home screen, the recent apps, another app on top) the game is suspended. SDL's activity
pauses on `onStop`, and its event pump then blocks the game thread until the app returns, so nothing ticks; ALAudio
pauses its OpenAL device (`alcDevicePauseSOFT`, ALC_SOFT_pause_device) on SDL's `SDL_APP_DIDENTERBACKGROUND`, just
before the block, so openal-soft's mixer and the OpenSL ES output stop and no sound plays, and resumes it on
`SDL_APP_WILLENTERFOREGROUND`; the overlay stops redrawing while it cannot be seen. Back in the foreground SDL
restores the GL context on the new surface and the game goes on where it was (`ALAudio: output paused (the app is in
the background)` / `output resumed` in the log).

The launcher's renderer selection, at the bottom of its page (the game's choice, then GL4ES; Null for debugging),
adds that render device's `-*RENDERER` switch after any command line the launcher was started with. The game keeps
the device it last started with, also under "The game's choice": a device whose GPU draws the default wrong is
switched once.

The engine reads its game folder by path (the JNI bridge sets `UT2004_ANDROID_BASEDIR` and the cwd); the launcher
(`MainActivity`) chooses which:

- Internal storage (`/data/data/com.ut2004.android/files/UT2004`): fast, deleted with the app, no permission.
  "Choose the UT2004 folder" opens Android's folder picker, which gives the app that folder only, and "Copy to
  internal storage" copies it in (only what is new or changed: a stopped copy resumes); with no folder chosen yet it
  opens the picker first. "Copy settings and saves" writes the internal copy's `System/UT2004.ini`,
  `System/User.ini` and `Save/` back to the chosen folder.
- A UT2004 folder in place: `Android/data/com.ut2004.android/files/UT2004` on shared storage or an SD card needs no
  permission; `/sdcard/UT2004` or `UT2004` at the top of an SD card needs All files access (the storage permission
  on Android 10 and earlier), which the launcher asks for, with the copy as the alternative, only when the game is
  started from there.

A travel URL can be passed from adb:

```bash
adb shell am start -n com.ut2004.android/.MainActivity \
  --es com.ut2004.android.ARGS 'ONS-Dria?Game=Onslaught.ONSOnslaughtGame?bAutoNumBots=True?QuickStart=True?bPlayerMustBeReady=False'
```

`GameActivity` is not exported; launch `MainActivity`. GLog goes to logcat (tag `UT2004`).

## Verifying a build

```bash
# Every compiled-in device is in the native binary:
nm -C build-native/Source/SDLLaunch/ut2004-pixo.bin | grep -c UOpenGLRenderDevice
nm -C build-native/Source/SDLLaunch/ut2004-pixo.bin | grep -c UGL4ESRenderDevice
nm -C build-native/Source/SDLLaunch/ut2004-pixo.bin | grep -c UPixoRenderDevice
# The web artifact's descriptor:
python3 -c "import json;print(json.load(open('build-wasm-perf/Source/SDLLaunch/meta.json'))['abiVersion'])"
```

CI checks every build of a push ("CI", below).

## Release archives

`vendor/release/package.py` makes the release archives, the same way in CI and for a versioned release. It is
vendored from the frontend (`packages/build/engine-release/package.py`, written and checked by its
`packages/build/bin/vendor-release.mjs`): re-vendor it, never edit it here. This game's data is
`release/release.json`: each platform's files in its build tree, the default inis the archives ship, and the text of
their `README.txt`.

```bash
python3 vendor/release/package.py check                     # release.json names files that exist
python3 vendor/release/package.py version                   # 1.2.0 at a release tag, else git describe
python3 vendor/release/package.py archive linux-x86_64 --version 1.2.0 --out <dir> --kind release
python3 vendor/release/package.py notes --version 1.2.0 --kind release   # the release text's install part
```

`archive <platform>` writes `ut2004-<version>-<platform>`: `linux-x86` (`.tar.gz`, from `build-native`:
`ut2004-pixo.bin`, `libopenal.so` and `ucc-bin`), `linux-x86_64` (from `build-native64`: `ut2004.bin`, `libopenal.so`
and `ucc-bin`), `windows-x86` (`.zip`, from `build-windows`: `ut2004-pixo.exe`, `pixomatic.dll`, `OpenAL32.dll` and
`ucc.exe`) and `windows-x86_64` (from `build-windows64`: `ut2004.exe`, `OpenAL32.dll` and `ucc.exe`). Each holds
`System/` with those files and `Engine/Config/Default.ini` and `DefUser.ini`, and a `README.txt` for its platform.
`archive android` copies the APK Gradle's `assembleRelease` wrote as `ut2004-<version>-android-test.apk`, or
`-android-release.apk` with `--kind release`.

## CI

`.github/workflows/build.yml` runs on every push and pull request, and on demand. It checks the generated inis
(`tools/dev/sync-android-ini.py --check`) and `release/release.json`; builds `native`, `native64` and the physics
reference `legacy-karma` (in an `ubuntu:24.04` container), `windows` and `windows64`, `wasm-perf` and the Android
APK; asserts the physics each binary carries, the Windows imports, the web descriptor and that the APK packages all
three ABIs and is signed with the key the job made; and uploads each platform's release archive and the APK
(`ut2004-<version>-android-test.apk`, `assembleRelease` signed with that throwaway key: it cannot update an installed
release) for 2 days, the physics reference's binaries as they are. The web build links empty stand-ins for two asset
files and uploads nothing. The version is `package.py version`'s. A push to `main` also replaces the rolling `latest`
release with the archives, the APK and the packer's notes. CI does not run the game, and it makes no versioned
release.

## Input test channel

`-INPUTTEST=<file>` opens the input test channel (`Source/SDL2Drv/Src/SDL2InputTest.h`): commands appended to the file
drive a virtual SDL game controller that takes the pad's place, run console commands and watch the view and the pawn
once per input update. `tools/dev/inputtest/run.sh <run-tree> <scenario> <out-dir> [<args>]` runs the native build
under Xvfb with it and feeds it a scenario (`move.scen`: the move stick's speed against tilt and its directions on
DM-Rankin); `rate.py` gives the turn rate, the speed, the move direction and the walking share from the log.

## Layout

| Dir | What |
|---|---|
| `Source/` | the engine C++: Core, Engine, Fire, IpDrv, XGame, XInterface, UWeb, Onslaught, ALAudio, the render/viewport/net drivers, the `SDLLaunch`/`UCC` launchers (plus Epic's Windows/editor code the build does not compile) |
| `Thirdparty/` | zlib, Vorbis, Speex, the OpenAL headers, Pixomatic (the closed library, vendored on purpose), `metoolkit_dummy` (Epic's stub Karma libraries; the build does not use them) |
| `Engine/Config/` | the tracked inis: the native set, `android/` (the set the APK installs) and `web/`, the set the web link embeds ([Engine/Config/README.md](Engine/Config/README.md)) |
| `vendor/glue/` | the ABI header and shims the web build bakes in |
| `Android/` | the Gradle/NDK project |
| `cmake/` | CMake modules and the MinGW toolchain file |
| `tools/dev/sync-android-ini.py` | regenerates `Engine/Config/android/` from the native inis (`--check` verifies) |
| `tools/dev/inputtest/` | the input test channel's runner, its scenarios and `rate.py` |
