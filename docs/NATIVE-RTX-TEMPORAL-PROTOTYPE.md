# Native ray-query and temporal prototype

Independent of normal OpenGL gameplay and the stable release. Optional Vulkan 1.2 executable enables the actual ray-query, acceleration-structure and buffer-address features, creates BLAS/TLAS, dispatches a GLSL compute shader and checks exact hit/miss readback. A software ICD pass is not NVIDIA RTX validation. Exit 77 means missing device capability; nonzero other than 77 is failure.

Linux build: install libvulkan-dev and glslang-tools; compile experiments/rtx/ray-query.cpp with C++20 and -lvulkan; compile ray-query.comp with glslangValidator --target-env vulkan1.2 -V. Pass the SPIR-V file to the executable. No SDK binaries bundled. Windows native Vulkan build and device execution remain unverified.

temporal-motion.hpp supplies a double-precision camera-relative reference for unjittered previous-minus-current render-pixel vectors and history resets for discontinuities. It supports independent previous/current object positions, not a complete motion-vector render attachment. NVIDIA Streamline/NGX is NOT initialized or dispatched. The next integration boundary is native scene submission, HDR/depth/velocity buffers and genuine SDK evaluation. Do not expose an active RTX or DLSS setting until end-to-end GPU evidence exists.

References: https://docs.vulkan.org/tutorial/latest/Building_a_Simple_Engine/Advanced_Topics/Ray_Query_Rendering.html and https://github.com/NVIDIA-RTX/Streamline/blob/main/docs/ProgrammingGuideDLSS.md .

The optional second shader renders a 320x180 diagnostic scene using primary ray queries and a secondary directional shadow query. Its readback must contain sky, lit floor, shadow floor, and wall pixels; successful execution saves a PPM. It is not the game's terrain/character renderer and does not supply DLSS textures. The first hit/miss proof runs before this image test.
