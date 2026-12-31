# Blood's ui, with a Vulkan renderer on Linux

A copy of the `ui` packages of [Blood](https://github.com/anomalyco/blood)
0.0.28, commit `c3b7430d145ebedb7248e0b92a86780d14c8c211`, under the MIT
license in [THIRD_PARTY_LICENSES](../../THIRD_PARTY_LICENSES). On Linux, Blood
draws its windows through wgpu-native, a 2.9 MB library that had to go with
Venule. This copy draws through Vulkan itself, and the app links no graphics
library: it opens the system's `libvulkan.so.1` when a window opens.

The copy is of `pkg/ui` and the seven packages inside it, as `blood pkg fetch`
gets them, without their tests and examples:

| Package | Folder | blake3 of Blood's package |
| --- | --- | --- |
| ui | `ui` | `7cda25d0f2e611193ac7998adc1b53ac2fc0fe71621ee56f2705c575b18e3605` |
| ui.app | `ui.app` | `ec85a5fee10504e11992bad1c6a0310f76ec1b1c49a1f3f93a3bdaf1062fc7c5` |
| ui.authority | `ui.authority` | `03a9a861fa9041a69aee4f439762f7b5bbb8444fdbf477a6d15b9d01f0764974` |
| ui.desktop | `ui.desktop` | `e4e07d8590da911b14f8192064170dc51ec9303924499fd6263daef58aa12a50` |
| ui.doc | `ui.doc` | `8a7de6e42ff28a701c5145590b059b4c9d581cc603f8b1aa90e731148d2a9095` |
| ui.handoff | `ui.handoff` | `2c70316937e7668ffcbb8a6ca004480e9f27dd47ff4691f6fe615681a2c1020e` |
| ui.render_plan | `ui.render_plan` | `5e5fc37e6b5f9264c57dd13f5239fdd6ccf05be56ab323d97057b21afbd81771` |
| ui.tokens | `ui.tokens` | `31ef755682bc2da878b71a018b72d8f5aeb74424e2382530dba1ae7bb5067b59` |

All eight are copied because a package in the workspace named `ui` takes the
whole `ui.` namespace.

## What is changed

- Each `package.blood` gets its other Blood packages from Blood itself
  (`source: .Blood`), and `ui.app` gets `ui` from here.
- `ui/linux/vk_linux.c`, `vk_pipe_linux.c`, `vk_frame_linux.c` and
  `vk_linux.h` are new: the device, swapchain, pipelines and frame, in place
  of `wgpu_linux.c`. They keep its draw order, blending, sRGB targets,
  glyph atlas uploads and headless read back.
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
