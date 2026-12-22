# A conversation at goblin scale

At the smallest tier, holster your weapon and look at a nearby resident.
The sentinel greets with a guarded nod, the forager nods twice without moving
either hand off their crossbow, and the merchant lifts their free palm. The
reticle switches from Greet to Trade and the reply includes the actual price.
Greet alone never spends materials. After a successful trade, residents in
that faction offer a more familiar line. A rejected deal gets a head shake;
raising a weapon, leaving range, or a fight ends the interaction.

The brief pose uses the existing player interaction, pose cache and skeleton.
It never moves the feet, the weapon arm, or the guard's collision shape.
Injury, attack, collapse, and defense take precedence over the gesture. No
gesture data is saved and no trader price or inventory rule has changed.

The native gameplay test uses keyboard and controller dispatch, checks
cancellation and trade receipts, and tests the returned greeting. The rig
test compares individually skinned body regions in both LODs and checks
that the social layer cannot overwrite a committed attack.
