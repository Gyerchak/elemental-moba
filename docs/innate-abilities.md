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
| `dual_path` | Damage and takedowns charge two paths. At base, aim P and check the preview. The camera can reverse the on-screen directions. The choice persists through death. |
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

## Regression checks

The three additional suites in `check_own_games` check form transitions, movement and control helpers at compile time. To check interactions in a match, use these scenarios.

1. Begin a 500 ms exit with 200 ms of possession left. The original R must retain its rank and cooldown. No pending copied cast should fire.
2. Stun a beam owner 20 ms after a pulse for 50 ms. The next pulse must be absent. Compare immunity, an immediate cleanse and a borrowed beam.
3. Queue a direction during an attack, then start Q without further movement. No old direction should survive. Try charm during windup and during the hop as well.
4. With finish-swing enabled, tap and release before the hit on keyboard, touch and controller. Verify one hop in the requested direction and no continued walk. Compare an explicit Stop.
5. Use the empty special slot from the shortcut and HUD, then repeat with a real item. Only the empty slot on the effigy kit should place a decoy.
6. Pin an enemy loadout, then let its owner become a stationary mimic. Check the original and the copy. Neither should disclose health or equipment through inspection or target lock. Both remain attackable.
7. Overlap an ice spirit and a legal target. Try a mouse click and a controller lock. Only the legal unit should be picked.
8. Compare all four wall faces at 149, 150 and 151 units. The first two distances qualify.
9. Buy five then six upgrades on each weapon key, including at the smallest HUD size. The free rank must not add a pip.
10. Reach a tie in both hit orders. After the notification disappears, the HUD should still identify the first path until the other opens.
11. Select a host at and just beyond the attachment allowance, then try a host already attached elsewhere. Confirm the same eligibility for a direct choice and a point cast.
12. Send a targeted bouncing bolt into a group. Move the second target and remove the first just after impact. The next leg should track and hit the new target. Kill the second target in flight near another eligible target. The bolt can redirect within the same time and bounce budget. A barrier that blocks the shot must end it. Repeat with an untargeted bolt to check that it stays free.
13. Target a low-health enemy next to another enemy with a unit-centered burst. Remove the target before release. Its neighbor should take no hit. A ground cast at the same spot still works.

The movement release marker uses an existing Stop command field. A previous client sends no marker and a previous server handles it as a regular stop. The owner's path uses a former padding byte. Zero keeps the earlier generic countdown. Use matching builds to check both changes.
