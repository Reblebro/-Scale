# Field Journal review slice

This review branch starts from the combined 0.8.28 candidate, not the
published stable feed. It doesn’t change version selection, the updater,
or existing packages.

Open **Survey Map** (M by default, or the controller command wheel).
Switch to **Field Journal** with Right; Left returns to the map. Up/Down selects a story and
Enter / A / Cross tracks (or untracks) it. A tracked field goal is marked
on the north-up Survey Map. Far from camp the map recenters on you, and
a small gold marker on the edge points toward an off-map objective. The
field HUD shows distance, compass bearing, and which way to turn. At the
wreck it also tells you when to dive. This is a bearing, not a plotted path
around cliffs or other obstacles.
All three threads can progress in parallel, whether or not pinned.
Mouse players can use the visible Map, Journal and Workshop tabs. Clicking a
story or kit selects it; only its separate Track or Install button confirms
the action. Scrolling changes the focused row without tracking or spending.

There is no main-story prerequisite, timer, teleport, gun requirement, or forced
camera or movement. Full-size landmarks need grounded movement; visiting
the right coordinates while flying or in a realm does not count.

- **The Long Signal:** find the old aerial at Windwatch Ridge, aim at its
  cabinet and press **Interact** (E or B/Circle by default). Tune the second
  station near the water, then read the warning board beside Base Camp.
  Interact to raise the warning pennant and light the beacon. The beacon
  lights the ground around camp at night and remains raised after a reload.
  The board is visible before the mission and can be read again afterward.
  All three stations are in the world without tracking. Looking away,
  flying, and being blocked by terrain don't activate a station. No tools
  or resources are required. Old completed journals start with the
  beacon already lit. If the wallet is full, the earned reward waits for space.
- **Where the Tide Keeps It:** find the wreck of a survey skiff, dive and
  aim at the lit brass tide recorder. Interact while actually underwater
  to recover it, surface at the Shore Station, and file the crew’s last log
  by aiming at the Camp Chart Desk and pressing **Interact**. The salvaged
  recorder stays on the desk as visible evidence of the trip. You can read
  the crew's last note again without farming the reward. The recorder can
  only be taken once, even across a reload. Previously logged stages remain
  valid: earlier completed dives already show the recorder on the desk. The
  skiff and desk are scenery; the terrain keeps its existing collision.
- **The Small Road:** find Needle Glade's cairn and copper trail sign. Shrink
  once or more, follow five copper trail nails, then aim at the brass plate
  under the miniature Stone Notch and press **Interact**. Walking past it,
  reaching in from full size, flying, or aiming through terrain does not
  record it. Return to the glade at normal size to file the rubbing and get
  the usual reward. The landmark and nails are scenery, not additional terrain
  collision. Existing Small Road stages and paid receipts still count.

Each thread pays the same 18 Lifebloom credits on first completion. North
accepts those credits for cosmetics or ammunition. Existing weapon crafting,
scout movement, and scaling rules are unchanged. The three threads are the
first handcrafted objectives placed in seed-dependent terrain, not a
finished procedural quest generator. The coast search is bounded. If the
seed has no suitable coast in range the main route gets an inland station,
and the journal labels the dive thread unavailable.

The journal record is additive to FRONTIER 7 and stored in the same
world save transaction as the existing credits. Older saves start with
an empty journal. Bad records keep the original save intact.

## Review checks

```sh
c++ -std=c++20 -O2 -Wall -Wextra -Werror tests/world-threads-test.cpp -o /tmp/scale-world-threads
/tmp/scale-world-threads
./build.sh
./scale-frontier --campaign-swim-test
./scale-frontier --campaign-sub-test
SDL_VIDEODRIVER=offscreen ./scale-frontier --software --world /path/to/verified/world --verify-world-threads /tmp/scale-journal.ppm
```

Use the official baseline's verified terrain files for native tests.
Physical controllers, Windows packaging, installed update compatibility
of this branch, and a human tester's playthrough are separate gates.

### Coastal current

The campaign's actual water now carries an idle swimmer and a piloted scout.
Both read the same smooth seed-dependent horizontal flow in world units. Deep
water has weaker flow; the drift is limited at tiny body scales. Swimming or
piloting can overcome the current. Terrain still owns collision and wet/dry
transitions, idle drift cannot climb a bank, and a parked scout never wanders.
The HUD shows the ambient direction and speed while swimming or piloting.

This is a bounded campaign current, not moving wave collision, a current
simulation driven by global weather, or the Leviathan fluid solver. No save
fields or updater feeds change. Use `--campaign-sub-play-test` for the seeded
native drift, pilot, egress and reload test in addition to the commands above.

### The Field Workshop

From Survey Map, press Right to open the Field Journal, then Right again
for Field Workshop. Up/Down browses and Enter / A / Cross installs the
selected kit; Escape / B / Circle closes. You can browse from anywhere.
Installation needs one completed journal story, 18 Lifebloom, and being
on foot at full scale within 6 metres of Base Camp. No main-story lock:

- **Trail Cleats**: +18% full-scale grounded sprint speed.
- **Current Fins**: +25% horizontal swimming thrust at full scale;
  ascending, diving, current drift, and small-scale movement are unchanged.
- **Scout Impeller**: +20% horizontal thrust while piloting, without
  changing buoyancy, the current, or the protected exit speed.

Any story can pay for any one kit. Choose what to buy or keep the credits
for other Lifebloom purchases. Installed gear is always active where
applicable. A kit can be bought only once. Its receipt and the debit are
stored in the same existing world-save transaction. Older saves have no
installed kits; damaged or unknown kit records leave the original intact.

### Echo Wreck wildlife

Two coastal species live around the wreck: small blue glassfin and larger
amber fish that swim lower and scatter at a shorter distance. The schools
turn away from the swimmer or scout, follow the campaign’s ambient current,
and check actual water and terrain around each fish before moving. Tails,
fins, and body rings bend together on the swimming beat. Nothing spawns in
dry columns or edits terrain. The schools do not react to a player on dry
land. If a chunk unloads or a terrain change displaces part of a school,
missing fish look for safe wet habitat on staggered intervals; fish already
swimming keep their positions, and returning fish avoid appearing beside a
swimmer.

There is no tracking, reward, fishing requirement, or new save data. The
simulation runs in a bounded 42 metre neighbourhood with up to twenty fish
and a fixed 30 Hz update. One batched mesh is used for nearby submerged views.
Outside the area no fish update or draw is needed. These are local wildlife
schools, not a fish population for every ocean biome.

```sh
c++ -std=c++20 -O2 -Wall -Wextra -Werror tests/coastal-shoal-test.cpp -o /tmp/scale-shoal
/tmp/scale-shoal
```
