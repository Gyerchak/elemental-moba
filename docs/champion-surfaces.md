# Champion surfaces and skill indicators

A fitted model can carry an external high-resolution colour texture. The model keeps its joints, animation clips and original UVs. The renderer uses the matching alternate UVs for the fitted image only.

## Model files

For a single-image rig named `hero.glb`, put the new art beside the model as `hero.surface.png`. Use the same `hero.paint.uv` chart as `hero.paint.png`. Each image dimension must be twice the chart dimension and at most 4096 pixels. For example, a 1024 × 1024 chart accepts a 2048 × 2048 high-resolution atlas. The chart’s vertex count and position tag must match the one primitive in the model.

The load order starts with the player's `.override.png`, then `.surface.png`, `.paint.png`, `.albedo.png`, `.packed.png`, `.detail.png` and the embedded image. A failed image decode or a mismatched chart leaves the next choice available. The painted texture supplies full base colour. Only the detail image modulates the original vertex colour. A form-specific image remains independent.

## Cast and flight

The client draws the aiming shape before release and uses visible server effect positions after release. Explicit effect styles take precedence over a pack’s default. Projected shot edges and the wave crest use geometry, so turning off emitted particles keeps those cues visible. An uncertain origin can suppress the early preview. A moving target may change direction between updates.

Two dash settings opt into different collision rules. Use them separately.

| Champ file setting | When to use it | Client indication |
|---|---|---|
| `q.dash_target_only = 1` | A targeted dash can strike only the chosen unit. Physical collisions can still stop movement. | Target highlight and contact indicator |
| `q.dash_landing = 1` | An untargeted leap with a positive radius bursts at the endpoint. Terrain can stop the leap. | Destination circle, then a confirmed impact |

Change the slot prefix for another ability. A pending landing can have a separate delay. Marks and their expiry belong to a specific caster, target and originating slot. Damage, cost and timing rules stay with the simulation. A local texture has no effect on collision.

## Match checks

1. Compare a visually distinct outfit under identical lighting at close range and at the default camera distance. Also check a player override and a rig with its embedded art.
2. With particle density at zero, aim a straight shot, curved wave and landing skill. Check the first and last contact at both edges, including against a wall.
3. Put a second enemy between the caster and the selected unit. Compare a targeted dash with a free dash. Repeat after changing champion or form.
4. Trigger an attack, first cast, follow-up, passive and a spell with no matching speech. Listen for a single impact and check which sound bus controls it.
5. Apply marks from two sources, consume one set, then let the other expire. Compare rank one and last rank. Recheck a delayed stealth cast followed by death.

These are checks to perform in a running client. Static coverage, a build and offline material studies cannot establish gameplay timing or audio quality.
