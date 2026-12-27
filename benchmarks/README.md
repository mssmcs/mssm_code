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

To see what optimizing the libraries does in a Debug build, compare with `-DMSSM_OPTIMIZE_LIBRARIES=OFF`, in a different build folder.

Hold the space bar when it's done to see a picture with one of each kind of thing.

## vulkan_benchmark_old and vulkan_benchmark_new

The same program with Vulkan. The old one uses `mssm_graphics_vulk`, like programs do now. The new one uses `mssm_graphics_vulk_new`, which is going to replace it. They are only built if you have the Vulkan SDK.

Compare them in a Release build. In Debug, Vulkan's validation layers check every command, and that takes much longer than the drawing:

```bat
cmake -S benchmarks -B benchmarks\build\release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build benchmarks\build\release
```

The console says which graphics card they use. Both use the same one. If the computer has several, you can choose one by a part of its name, such as `set MSSM_GPU=AMD` before you run them. That works for every program that uses Vulkan.

If OBS Studio is installed, it adds itself to every Vulkan program. `set DISABLE_VULKAN_OBS_CAPTURE=1` stops that.
