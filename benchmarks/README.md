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
| `card` | How long the graphics card worked on each frame. It's a `?` if the card can't measure it. |
| `frame` | The time from one frame to the next. It can't be shorter than the monitor's, which is 16.7 ms at 60 frames per second. |

If `CPU` is short but `frame` is long, compare `card`. If that is long too, the graphics card is what's slow. Otherwise the program waited for the monitor.

The trees have real leaves with WebGPU. With Vulkan, their leaves are blended and have no shadows, so don't compare those two lines between the libraries.

To see what optimizing the libraries does in a Debug build, compare with `-DMSSM_OPTIMIZE_LIBRARIES=OFF`, in a different build folder.

Hold the space bar when it's done to see a picture with one of each kind of thing.

## vulkan_benchmark

The same program with `mssm_graphics_vulk`. It's only built if you have the Vulkan SDK.

Measure it in a Release build. In Debug, Vulkan's validation layers check every command, and that takes much longer than the drawing:

```bat
cmake -S benchmarks -B benchmarks\build\release -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build benchmarks\build\release
```

The console says which graphics card both benchmarks use. If the computer has several, you can choose one by a part of its name, such as `set MSSM_GPU=AMD` before you run them. That works for every program that uses Vulkan or WebGPU. Only compare results from the same card.

If OBS Studio is installed, it adds itself to every Vulkan program. `set DISABLE_VULKAN_OBS_CAPTURE=1` stops that.

## loading_benchmark

Loads a 4096 x 4096 picture and a model with 300,000 triangles and eight pictures, with `mssm_graphics_webgpu`. First it uses `startLoading`, and then it loads them at once. `vulkan_loading_benchmark` is the same program with `mssm_graphics_vulk`. Use a Release build. It makes the files itself, which takes a few seconds.

| Column | Meaning |
|--------|---------|
| `typical` | The time of a frame in the middle: half of them were shorter |
| `longest` | The longest frame. This is what a player notices. |
| `together` | All of the frames together, so how long that part took |

The longest frame while it loads in the background should be close to the one before loading, and much shorter than when it loads at once.

## frame_pacing

For when programs sometimes run slower than the screen. It draws a simple 3D scene with Vulkan. Leave it running for a few minutes, and then close its window. It prints a line every 10 seconds, and compares the late frames with the others at the end. All times are medians, in milliseconds.

| Column | Meaning |
|--------|---------|
| `program` | The program's own work for a frame |
| `waiting` | Waiting for the graphics card and the screen |
| `drawing` | How long the graphics card worked on a frame. This is a part of `waiting`. |
| `late` | How many frames missed at least one refresh of the screen |

- If `drawing` is much longer in the late frames, the graphics card is slow then. It could be saving power, or drawing something for another program.
- If only `waiting` is longer, the card was done in time, but Windows, the driver or a program such as OBS showed the frame later. With an NVIDIA card, try **Vulkan/OpenGL present method: Prefer native** in the NVIDIA Control Panel, under **Manage 3D settings**.
- If `program` is longer, something else used the processor.

`set MSSM_VSYNC=0` before you run a program makes it run as fast as it can, without waiting for the screen. That is only for measuring. It uses a lot of power, and the picture can have a visible line in it where two frames meet.
