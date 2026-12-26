# benchmarks bundle

Programs that measure how fast the libraries are. Run them before and after a change that should make something faster.

## graphics_benchmark

Draws thousands of shapes, images, texts and meshes with `mssm_graphics_webgpu`, and shows how long a frame takes for each. It takes less than a minute.

1. Open `benchmarks/CMakeLists.txt` in Qt Creator, or build it from a command prompt in the `mssm_code` folder:

   ```bat
   cmake -S benchmarks -B benchmarks\build\debug -G Ninja -DCMAKE_BUILD_TYPE=Debug
   cmake --build benchmarks\build\debug
   ```

2. Run it, and leave the window alone until it shows the results. They're also in the console.

| Column | Meaning |
|--------|---------|
| `CPU` | How long the program itself worked on each frame. Compare this one. |
| `frame` | The time from one frame to the next. It can't be shorter than the monitor's, which is 16.7 ms at 60 frames per second. |

If `CPU` is short but `frame` is long, the graphics card is what's slow.

To see what optimizing the libraries does in a Debug build, compare with `-DMSSM_OPTIMIZE_LIBRARIES=OFF`, in a different build folder. To measure Vulkan, change `mssm_graphics_webgpu` to `mssm_graphics_vulk` in `graphics_benchmark/CMakeLists.txt`.
