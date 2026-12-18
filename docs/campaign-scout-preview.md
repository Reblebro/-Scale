# Campaign scout submarine (Leviathan desktop preview)

At normal size in a modern campaign, swim into open water. A scout sub moors once
per session at a nearby navigable location; it is not added to saved terrain.
In the default preview seed the acceptance route starts in the water around
X=-100, Z=-4, west of camp. Other seeds may place it in a different pool.
The HUD shows distance and the binding to board when you are nearby. Swim up
to the hull and use **E** (default keyboard) or **B / Circle** (default controller
Interact/Back). The same button exits the hatch after releasing thrust and
waiting for the scout to slow. If the hatch has no clear exit, move into open
water first.

- **WASD / left stick**: thrust and strafe.
- **Mouse / right stick**: look and steer. Hull heading follows with a limited
  turn rate rather than snapping with the view.
- **Space / A / Cross**: rise. **Q / right-stick click**: dive.
- Steering uses the campaign water/terrain collision, with a conservative hull
  and bounded thrust. It is a scout helm, not the full Leviathan fluid solver,
  the Bathyal walkable submarine, or a docking/customization system.
- The scout craft has no save record. If you quit at the helm, you reload at
  the boarding location as a swimmer. Stable worlds use the same save format.

Regression checks:

```sh
./scale-frontier --campaign-sub-test
./scale-frontier --campaign-sub-play-test --software --no-save
```

The first check is display-free. The second uses the packaged world with the
default seeded campaign and renders both the hull and helm. A hardware
gamepad is not needed for the simulated controller interaction in the check.
