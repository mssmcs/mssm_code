# Unit testing in mssm_code

GoogleTest is the standard framework. Tests are **opt-in** at configure time so student builds stay fast by default.

## Test tiers

| Tier | What | Typical deps | Examples |
|------|------|--------------|----------|
| **T1 — Pure unit** | Functions with no I/O | None or a single `.cpp` from the library | `SizeBound`, `distributeSizes` |
| **T2 — Library unit** | One library, small fakes | Static lib or header-only helpers | `Event` mouse bitmask helpers; `http` against a local server |
| **T3 — App integration** | One executable’s wiring | App `LIBRARIES` + gtest | Parsers, loaders on sample files |
| **T4 — Interactive** | Manual or future golden | GLFW, NanoVG, Qt | `layout_example` (`MSSM_TEST_RUN_APPS` checks that it starts, but nobody clicks) |

Default new work: **T1 and T2**. Keep teaching examples as demos, not the primary test host.

## Where tests live

| Location | Use for |
|----------|---------|
| `libraries/<lib>/tests/*.cpp` | Reusable library behavior (preferred) |
| `<app>/tests/*.cpp` | Behavior specific to one assignment |

## CMake switches

Defined in [`cmake/MssmAggregateRoot.cmake`](cmake/MssmAggregateRoot.cmake):

- **`MSSM_BUILD_TESTS`** (default `OFF`) — enables `enable_testing()`, includes [`MssmTest.cmake`](cmake/MssmTest.cmake), appends `googletest` and **`MSSM_TEST_LIBRARIES`** to the library build list.
- **`MSSM_TEST_LIBRARIES`** (default `fmt;layout;window;http;paths;fonts;mssm_webgpu;canvas_renderer;sound;mssm_graphics;game2d;game3d;physics2d;physics3d`) — libraries that expose a `tests/` subdirectory.

Each library enables its tests at the bottom of its `CMakeLists.txt`:

```cmake
if(MSSM_BUILD_TESTS)
    add_subdirectory(tests)
endif()
```

To compile a library that has no tests, add it to **`MSSM_EXTRA_LIBRARIES`** (default empty). The GitHub checks do this for several libraries.

**`MSSM_TEST_RUN_APPS`** (default `OFF`) adds a test named `run_<app>` for each app or example with a window. It runs the program for 30 frames, and fails if the program crashes, stops with an error or takes longer than 2 minutes. The GitHub checks in `mssm_examples` use it on Windows, Linux and Mac. The program closes by itself because of the environment variable `MSSM_CLOSE_AFTER_FRAMES`, which works for every app that uses `libraries/window`. Each test has its graphics back end as a label, so `ctest -LE nanovg` leaves out the apps that use NanoVG.

Test targets use **`mssm_add_gtest()`** from `MssmTest.cmake` (links `googletest_main`, runs `gtest_discover_tests`).

## Two ways to build tests

| Approach | When to use |
|----------|-------------|
| Open **`tests/`** bundle | CI, running all library tests, minimal configure (tests on by default) |
| **`examples`** or **`apps`** with `-DMSSM_BUILD_TESTS=ON` | App development with occasional unit test runs |

Test sources are shared; each build tree produces its own `*_tests` executables under that tree’s output directory.

## Configure and build

**Default on this machine (Qt Creator + MinGW, `tests` project):**

```powershell
& "C:\Qt\Tools\CMake_64\bin\cmake.exe" --build C:/github/mssm_code/tests/build/Desktop_Qt_6_11_0_MinGW_64_bit-Debug --target all
```

Open the **`tests/`** bundle in Qt Creator first so that build directory exists. Kit folder names vary; look under `tests/build/` for `Desktop_Qt_*`. Agents and scripts should use this same `--build …/Desktop_Qt_…-Debug --target all` pattern — not a fresh `cmake -G Ninja` configure from a bare shell.

**Alternate (headless CI / no Qt kit):**

```powershell
cmake -S C:/github/mssm_code/tests -B C:/github/mssm_code/tests/build/agent -G Ninja
cmake --build C:/github/mssm_code/tests/build/agent --target all
```

Requires `g++` on `PATH` (or an explicit `CMAKE_CXX_COMPILER`).

**Examples with tests:**

```powershell
& "C:\Qt\Tools\CMake_64\bin\cmake.exe" --build C:/github/mssm_code/examples/build/Desktop_Qt_6_11_0_MinGW_64_bit-Debug --target all
```

Or configure from scratch with `-DMSSM_BUILD_TESTS=ON` if the kit tree is not present yet.

In Qt Creator: open the **`tests`** project → **Build** → **Build All** (same as `--target all` above).

## Running from Qt Creator or an agent shell (Windows MinGW)

**Build** (always use `--target all` on the Qt kit tree):

```powershell
& "C:\Qt\Tools\CMake_64\bin\cmake.exe" --build C:/github/mssm_code/tests/build/Desktop_Qt_6_11_0_MinGW_64_bit-Debug --target all
```

**Run all discovered tests:**

```powershell
& "C:\Qt\Tools\CMake_64\bin\cmake.exe" -E chdir C:/github/mssm_code/tests/build/Desktop_Qt_6_11_0_MinGW_64_bit-Debug ctest --output-on-failure
```

**Run one executable directly** (9 tests in `layout_sizebound_tests` only — not the full suite):

```powershell
& "C:/github/mssm_code/tests/build/Desktop_Qt_6_11_0_MinGW_64_bit-Debug/local_library/layout/tests/layout_sizebound_tests.exe"
```

There are **two** gtest executables in the layout library (`layout_sizebound_tests`, `window_event_mask_tests`) and one each in the window, http, paths and fonts libraries (`window_tests`, `http_tests`, `paths_tests`, `fonts_tests`). Running one exe reports only its own tests; **`ctest` runs all** discovered cases.

### Qt Creator: run all tests with `ctest`

The default Run configuration for a single `*_tests` target only runs that executable. To run the full suite from Qt Creator:

**Projects → Run → Add → Custom Executable** (name it e.g. “All tests (ctest)”):

| Field | Value |
|--------|--------|
| **Executable** | `%{CMake:Executable:Path}/ctest` |
| **Working directory** | `%{buildDir}` |
| **Command line arguments** | `--output-on-failure` |
| **Run in terminal** | **checked** |

Use the **(Variables)** button next to each field to pick `%{CMake:Executable:Path}` and `%{buildDir}` from the list. Kit folder names vary; those macros stay correct when the build tree moves.

**Run in terminal** is required for reliable `ctest` output (progress and pass/fail lines). Without it, Application Output may truncate or hide results.

Per-exe macros (for the **active** run config only): `%{RunConfig:Executable:FilePath}`, `%{RunConfig:Executable:Path}`. Build paths to other test exes from `%{buildDir}`, e.g. `%{buildDir}/local_library/layout/tests/window_event_mask_tests.exe`.

**MinGW runtime DLLs:** On Windows MinGW builds, [`cmake/MssmWindowsRuntime.cmake`](cmake/MssmWindowsRuntime.cmake) copies `libgcc_s_seh-1.dll`, `libstdc++-6.dll`, and `libwinpthread-1.dll` next to each app and gtest executable at link time. You do **not** need `C:/Qt/Tools/mingw1310_64/bin` on `PATH` to run tests or examples from their output folder.

If you see `libgcc_s_seh-1.dll was not found`, rebuild the target so POST_BUILD copy runs, or check that the exe and DLLs sit in the same directory.

The same pattern applies to example apps (e.g. `layout_example`) under `examples/build/Desktop_Qt_.../`.

## Run tests

**`ctest` (after `--target all` build):**

```powershell
& "C:\Qt\Tools\CMake_64\bin\cmake.exe" -E chdir C:/github/mssm_code/tests/build/Desktop_Qt_6_11_0_MinGW_64_bit-Debug ctest --output-on-failure
ctest -R layout_sizebound
```

Exact exe paths depend on kit; use the link line from the build log if the kit folder name differs.

## Reference: layout tests

- Sources: [`layout/tests/`](layout/tests/)
- Targets: `layout_sizebound_tests` (compiles `sizebound.cpp` only), `window_event_mask_tests` (the mouse helpers in `windowevents.h`)
- See [`layout/ARCHITECTURE.md`](layout/ARCHITECTURE.md) for layout-specific notes.

## Reference: http tests

- Sources: [`http/tests/`](http/tests/)
- Target: `http_tests` (links the `http` library, which builds libcurl; Linux needs `libssl-dev`)
- `testserver.h` is a small HTTP server on `127.0.0.1` with a free port. Tests never use the public internet, and can hold back a response or drop a connection on purpose.

## Reference: graphics window tests

- Source: [`mssm_graphics/tests/graphics_window_test.cpp`](mssm_graphics/tests/graphics_window_test.cpp), which each graphics back end builds with its own `graphics.h`
- Targets: `nanovg_window_tests`, `vulkan_window_tests`, `webgpu_window_tests`. Add `mssm_graphics_nanovg`, `mssm_graphics_vulk` or `mssm_graphics_webgpu` to `MSSM_EXTRA_LIBRARIES` to build them.
- They open real windows and look at the pixels on the screen, so that they notice images that don't show up. They only work on Linux with X11. The GitHub checks run them on an invisible screen (`xvfb-run -a ctest`), and without a screen they are skipped.
- The Vulkan tests need `glslangValidator` to compile the shaders.

## Automatic checks

[`.github/workflows/tests.yml`](../.github/workflows/tests.yml) builds the `tests/` bundle and runs `ctest` on Linux (GCC), Windows (MinGW) and macOS (Apple Clang) for every pull request and every push to `main`.

## Adding tests to another library

1. Add `libraries/<lib>/tests/` with `CMakeLists.txt` calling `mssm_add_gtest`.
2. Add `if(MSSM_BUILD_TESTS) add_subdirectory(tests)` to `libraries/<lib>/CMakeLists.txt`.
3. Append `<lib>` to `MSSM_TEST_LIBRARIES` in `MssmAggregateRoot.cmake` (or override the cache variable when configuring). Existing build directories keep their cached list, so clear `MSSM_TEST_LIBRARIES` there or start a new build directory.

## Related docs

- [`docs/BUNDLES.md`](../docs/BUNDLES.md) — bundle model
- [`tests/README.md`](../tests/README.md) — tests bundle entry point
- Root [`README.md`](../README.md) — short overview and links

## Drawing tests for back ends

`canvas_renderer/tests/canvasbackend2d_test.cpp` and `canvasbackend3d_test.cpp` draw to a picture without a window and check its pixels. Every back end that implements `CanvasBackend` can run them. To add one, implement `createOffscreenCanvas` (see `canvasbackendtest.h`) in its test program and call `mssm_add_canvas_backend_tests`, as in `mssm_webgpu/tests`. The Vulkan one, `vulkan_canvas_tests`, is built with `mssm_graphics_vulk` in `MSSM_EXTRA_LIBRARIES`. It needs `glslangValidator` too, but no window, so it also works on Windows.
