# Blood's ui, with a Vulkan renderer on Linux

A copy of the `ui` packages of [Blood](https://github.com/anomalyco/blood)
0.0.29, commit `e81cbcb1b714fe58b5f7105029795fb684385674`, under the MIT
license in [THIRD_PARTY_LICENSES](../../THIRD_PARTY_LICENSES). On Linux, Blood
draws its windows through wgpu-native, a 2.9 MB library that had to go with
Venule. This copy draws through Vulkan itself, and the app links no graphics
library: it opens the system's `libvulkan.so.1` when a window opens.

The copy is of `pkg/ui` and the seven packages inside it, as `blood pkg fetch`
gets them, without their tests and examples:

| Package | Folder | blake3 of Blood's package |
| --- | --- | --- |
| ui | `ui` | `c34e02f4634a8549b322a9b78ea69443089e67f3179f0afd1a7b05e53458feb2` |
| ui.app | `ui.app` | `5611d5683b675b9d852eef67b7c073dbe9d0b7192db7c93cefd9fc70b743ee60` |
| ui.authority | `ui.authority` | `fd107a11696f5b29a609b3896efa5fab0a1b938cc36a5e587e5c06070c66720e` |
| ui.desktop | `ui.desktop` | `860c53fcf1c6d9332ecdb584763234eeeaf6b59433b9febf2c7c9cd6fe4ead40` |
| ui.doc | `ui.doc` | `a8cfa810c9774309461c7d920e3be0f92a72dc55d3ca08c1b24fd8438bc926fa` |
| ui.handoff | `ui.handoff` | `257e881cf33b912883d6dd7932979285d21a5c06f37827cf6dcbefb3fca550a2` |
| ui.render_plan | `ui.render_plan` | `8e365542b2529235c51f6e89370cb06f5167a03a08c751d9097ba1ede97f071c` |
| ui.tokens | `ui.tokens` | `af5bfe939b4dddacb9a910e3bdeb1a7caf8ab304218b64d25d1350fd54d75646` |

All eight are copied because a package in the workspace named `ui` takes the
whole `ui.` namespace.

## What is changed

- Each `package.blood` gets its other Blood packages from Blood itself
  (`source: .Blood`), and `ui.app` gets `ui` from here.
- `ui/linux/vk_linux.c`, `vk_pipe_linux.c`, `vk_frame_linux.c` and
  `vk_linux.h` are new: the device, swapchain, pipelines and frame, in place
  of `wgpu_linux.c`. They keep its draw order, blending, sRGB targets,
  glyph atlas uploads, colour emoji, exact pixel sizes at fractional scales
  and headless read back.
- `ui/linux/shaders_spv_linux.h` is `shaders.wgsl.inc`, Blood's own shaders,
  compiled to SPIR-V as wgpu compiles them for Vulkan, by naga 29.0.3 with
  the same options. So a frame draws the same pixels it did through wgpu.
- `ui/linux/measure_linux.c` is `wgpu_linux.c` without its wgpu part: text
  measurement, and the stubs a build without Vulkan headers gets.
  `ui/linux/png_linux.c` is its PNG writer. `wgpu_linux.c` and
  `shaders_wgsl.h` are gone.
- `ui/linux/ui_linux.h` looks for `vulkan/vulkan.h` in place of the wgpu
  headers, and `ui/linux/shell_linux.c` says so when it is missing.
- `ui/package.blood` lists the new C files and no longer `wgpu_native`.

## After changing shaders.wgsl.inc

```sh
cd third_party/blood-ui/tools/wgsl2spv
cargo run --release -- ../../ui/linux/shaders.wgsl.inc \
    ../../ui/linux/shaders_spv_linux.h
```

## Moving to a newer Blood

Fetch the new `ui` packages, copy them over these folders without their
tests and examples, and apply the changes above again. `wgpu_linux.c` in the
new Blood shows what the Vulkan files have to follow. Then compare the
screens of `tests/drive-linux.sh` with a build of Blood's own `ui`.
