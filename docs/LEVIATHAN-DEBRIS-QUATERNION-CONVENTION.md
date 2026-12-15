# Quaternion angle convention for W03 partial-wet tests

The fragment orientation uses a unit quaternion whose scalar component is the cosine of half the physical rotation angle. A 45-degree rotation about Z is therefore `{0, 0, sin(pi/8), cos(pi/8)}`, not `sin(pi/4), cos(pi/4)` (which represents 90 degrees).

The acceptance test uses this 45-degree tilt so the unit cube's vertical half-extent exceeds the COM depth while the COM face stencil remains in fully admitted water cells. This creates partial body immersion without relaxing the conservative fluid mask.
