# W05 masked staggered-face hull loads

## Contract

`applyFaceHullLoads` is a force-stage adapter for the existing `PilotedSub`.
It preserves the eight motor locations, six-axis control mixing, per-motor
power allocation, six passive-drag stations, buoyancy and hydrostatics. The
only changed interface is fluid exchange: every thrust and drag impulse uses
W10's `FaceCoupling::point` over W10's outgoing-face `FaceMask`.

Inputs and outputs use SI units. The hull and water field are staged together;
a missing submerged motor/drag stencil or any invalid exchange rejects the
whole force phase without publishing earlier motor changes. No body pose,
clock, pressure, transport, occupancy mask, remap, rendering or scheduler is
owned here.

## Accounting

- `actuator`: impulse, torque impulse and positive work from the eight
  commanded motors.
- `passiveImpulse`, `passiveTorqueImpulse`, `passiveDissipation`: accepted
  distributed passive-drag stations. They use zero positive-work budget.
- `skippedPassiveStations`: stations whose full staggered interpolation
  stencil is blocked or outside the admitted field. They apply no impulse;
  no artificial drag is applied across a solid or sealed boundary.
- `externalImpulse`, `externalAngularImpulse`: gravity/buoyancy contribution
  from the inherited hydrostatic model, explicitly separated from fluid
  exchange so the caller can close the body + free-face momentum ledger.
- `accepted`: both the hull and every touched outgoing-face component were
  committed. The caller still owns the outer force + pressure + transport +
  body-advance transaction.

The test composes the adapter with W10's `SolidWater::setStationaryMask` and
`advanceStationaryWater`, which themselves reuse W07's masked transport.
Constrained face slots remain exactly zero. The synthetic 400-cell flat
canonical-water fixture verifies a full eight-motor force stage, measured
energy exchange, linear/angular momentum balance, pressure/transport
acceptance, passive drag dissipation and all-or-nothing masked-stencil refusal.

## Explicit limitations

This is a bounded sealed reference domain, not an open ocean, cut-cell or
free-surface solver. A bounded placement search on the unmodified seeded pool found no full-size
OBB plus eight-free-motor placement at the .75 m W10 field resolution (100
wet cells). A second search tested 72 candidate .5 m field origins; the
largest contained 288 wet cells, but none produced a valid closed stationary
mask. This is evidence that the present seeded wet-domain representation is
not yet ready for this full hull proxy, not proof that no possible field
placement/resolution can fit. It does not authorize enlarging the water
footprint or shrinking the hull to force a fit. It does not certify
dynamic terrain remapping, physical hull displacement, native Quest adoption,
passenger/joint contact or measured vessel hydrodynamics. Never combine this
adapter with the legacy collocated `PilotedSub::applyForces` on the same field;
select one fluid representation per tick.
