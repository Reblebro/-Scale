# Native Vulkan RTX ray-query and DLSS temporal groundwork

Original PR: https://github.com/Reblebro/-Scale/pull/8
Head: ca8b8cc78eeb59ecfb5a40df23da802410460331

Parallel Seth.Main graphics development. Adds an optional native Vulkan 1.2 acceleration-structure + ray-query dispatch with hit/miss readback; feature negotiation and explicit unsupported-device skip. Adds scale-aware unjittered camera/object velocity reference and history resets, with micro-coordinate regression. No gameplay backend switch, no SDK redistribution, no DLSS dispatch, and no stable publication. CI compiles SPIR-V/C++ and attempts native ICD execution; NVIDIA hardware verification still required. References Khronos and NVIDIA Streamline integration guides.
