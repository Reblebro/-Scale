# W03 masked debris acceptance fixture

The reference fixture uses a flat terrain bed at world Y = -2 m and a horizontal water surface at world Y = 0 m. The detached fragment is a one-metre Stone cube rotated 45 degrees about Z.

The local water field uses 0.2 m cells with origin (-1.7, -2.01, -2.2) m. The fragment COM is at (0, -0.31, -0.5) m. This aligns the COM with a fully admitted cell while the highest face-interpolation neighbor remains strictly below the free surface. The 45-degree cube therefore has substantial partial immersion (the test requires wet volume below 0.9 m³) without asking the conservative fluid mask to admit a partial fluid cell.

Acceptance conditions:

- The clipped rotated cube has a wet volume strictly between 0 and 1 m³.
- The projected wet silhouette, wetted solid area, and waterplane area are positive.
- Form drag exchanges one paired impulse between the fragment and the same canonical water field.
- Passive exchange has no positive kinetic-energy gain.
- Body plus field momentum closes after subtracting the external hydrostatic impulse.
- Body plus field energy closes after adding hydrostatic work and the measured passive exchange.
- The force stage leaves position and orientation unchanged.
- A bed-intersecting or dry fragment rejects without mutation.
- A terrain-generation change rejects the outer domain transaction, so the caller discards both staged copies.

The fixture is not a claim that partial fluid cells are admitted. It intentionally tests partial body immersion with a fully supported conservative fluid stencil.
