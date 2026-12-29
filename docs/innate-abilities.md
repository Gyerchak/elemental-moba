# Passive abilities and historical outfits

## Playing a kit

Hover the **P tile** for its status and interaction. For a passive that takes an action, click the tile and then the destination. The weapon queue reports its order immediately. You can also hold **Ctrl** and press the stance key while pointing at the destination. The default stance key is **Space**. Other kits retain the ordinary stance command.

Ground markers for groves, ruins and weapon marks are scoped to their owner. A player sees them only for units that reached that player's snapshot. The shared team visibility list is unchanged. The owner's copy is stored in their acknowledgement history so an expired marker clears on the next change.

## Defining a passive

Use a passive in the P slot and select a named behavior. An omitted key leaves existing profiles unchanged.

```ini
p.kind = Passive
p.innate = time_bank
p.range = 875
p.cd_ms = 120000
```

| Value | Interaction |
|---|---|
| `arsenal` | W swaps hands. Ammo, reserve order and Q timers follow the weapons. Q, W and E display the active, off-hand and next weapon. |
| `stardust` | Stack on beam bursts, repeated field contacts, field kills and champion hits with the ultimate. Flight can carry the beam. |
| `sun_disc` | Activate a vacant turret ruin within the configured range. The guard loses defenses when its owner dies or leaves tether range. |
| `effigy` | Place a decoy with P or the special slot. Stand idle to mimic the decoy. |
| `grove` | Attack a non-epic jungle camp to plant a grove. Return after it matures or use the jungle strike. |
| `martial_poise` | Issue a move during an attack or Q to hop after release. Roots and grounding block the hop. |
| `dual_path` | Damage and takedowns charge two paths. At base, aim left for melee or right for ranged. The choice persists through death. |
| `ice_thrall` | Nearby champion deaths spawn a spirit that seeks a visible opponent and shatters. |
| `scalemail` | Large-unit and champion takedowns increase permanent resistances. |
| `rock_surf` | Staying near blocked terrain builds speed. Leaving starts a grace period before decay. |
| `possession` | Target a spirit in attack reach. A one-second takeover borrows the victim's basic skills. R exits the form. |
| `time_bank` | Store XP in half-point increments. Aim at an ally to fund the exact gap to their next level. |

These behaviors use local timing and balance rules. They require a matching engine and content profile on both sides. Protocol 47 retains its record sizes. The owner panel uses previously reserved bytes and a unit marker distinguishes conditional effects.

## Fitted alternate outfits

For a model called `hero.glb`, a pack can provide `hero.era.glb`, `hero.era.paint.uv` and `hero.era.surface.png` next to it. The outfit should have a single skinned primitive and material. Use the same joint names, hierarchy, bind transforms and animations. The original model's `.gait.txt`, `.clips.txt` and `.takes` still control motion. A player-provided `hero.override.png` keeps the standard body. If the alternate file fails to load or its fitted chart is invalid, the renderer retries the standard body.

Use `earlier-adapted` in the appearance column of the game's editions table for an original interpretation of earlier equipment. Reserve `earlier-supplied` for the supplied earlier model. The [surface format](champion-surfaces.md) describes the 2K map and chart.

## Check in a live match

1. Place an allied caster and a second observer on one team. Mark a camp, let it mature, and compare the two clients. Only the planter should see the personal marker.
2. With two mutually hostile weapon users, alternate marks and weapon swaps. Compare the next Q guide, cooldown and hit footprint. Use a spell shield against the root and fan.
3. Try a takeover during a dash, then try it from rest. Check turret targeting, a copied beam, expiry and death. Compare original ranks before and after the form.
4. Trigger a terrain-speed transition and a post-attack hop beside a wall. Compare the accepted movement with the on-screen feedback.
5. Turn each outfit in champion select and inspect its run, recall and attacks. Check hand clearance, silhouette and player overrides.

The compile-time checks cover rank progression, equipped weapon order, time thresholds, growth formulas and status gates. The steps above require live clients.
