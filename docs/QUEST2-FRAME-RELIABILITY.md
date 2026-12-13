# Quest 2 Lab 5: stereo frame reliability

Each eye gets one bounded OpenXR image wait per renderable frame (one tenth of
the runtime prediction period, capped at 1.5 ms). OpenXR can exceed the
requested wait; this is not a hard real-time guarantee. A timed-out image is
retried on the same swapchain without acquiring another, drawing into it, or
releasing it before a successful wait. World actions and drawing run only
when both images are available. Otherwise the app ends the frame with no
projection layer. On frames that the runtime doesn't want drawn, the app
polls outstanding images with a zero timeout and retires only writable ones.

GLES invalidates the temporary depth attachment after the eye pass. It does
not discard the color image the compositor needs. A begun frame is also
closed without a layer on rendering errors. Outstanding graphics work is
finished before destroying swapchains, not every frame.

This is a Lab 5 runtime patch only: no change to gameplay, input bindings,
resolution, refresh target, save format, or desktop releases. No measured
FPS or headset verification is implied by a successful Android build.

Host regression:
```sh
c++ -std=c++20 -O2 -Wall -Wextra -Werror tests/vr-swapchain-test.cpp -o /tmp/scale-vr-swapchain
/tmp/scale-vr-swapchain
```

Physical check: verify both eyes, snap turn, teleport, digging and shrinking
on Quest 2. Open and dismiss the system menu and briefly suspend and resume.
Check that gameplay doesn't act on a held control after a rejected frame.
Look for repeated `Stereo image deadline missed` messages and record frame
pacing with headset metrics separately from CPU submission logs.

References: [OpenXR swapchain image wait](https://registry.khronos.org/OpenXR/specs/1.0/man/html/xrWaitSwapchainImage.html)
and [OpenXR frame submission](https://registry.khronos.org/OpenXR/specs/1.0/man/html/xrEndFrame.html).
