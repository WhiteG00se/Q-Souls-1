# Q-Souls-1

1. Download and extract this repository's GitHub ZIP, or clone the repo.
2. Open `_launch-Q-Souls-1.exe`, the rest is self-explanatory.
3. The launcher can keep the mod up to date.

# Features
- Language support: English, French, German, Italian, Spanish (Spain & Latin America), Portuguese, Polish, Russian, Japanese, Korean, Chinese (Simplified & Traditional)
- Startup intro is skipped
- King’s Field IV Title Theme at reduced volume
- Mod name and version on the title screen
- Optional controller detection helper
- Elden Ring Inputs+ in Q Souls (off by default), for XInput controllers:
  - Tap Y: Interact (A only confirms in menus)
  - Hold Y + RB / LB: Two-hand the right / left weapon, again to go back
  - D-pad left / right: Switch between overlapping prompts
- Optional Q Scaling for NG+ 3 Player (launcher toggle, requires Seamless Co-op). Per extra player: enemies +40% HP; bosses +100% HP, +20% posture; no extra damage or enemy posture
- Disable Invasions (launcher toggle, on by default, requires Seamless Co-op)
- Custom save extensions, even without Seamless Co-op
- Save backups: every start through the launcher zips your save into `Q-backup` next to it, keeping the newest 10 per save extension
- All starting classes: SL 1, Vitality 12, every other stat 10
- Level Up & Respec at every bonfire in the level up screen
- Heal, Great Heal and Great Heal Excerpt also heal allies within 40 m for the same amount; Soothing & Bountiful Sunlight reach 60 m
- Ripostes (not backstabs) restore 10% of each attuned spell's combined maximum uses (rounded down) plus 1 use
- Reworked blocking (physical block, stability from +0 to max upgrade):
  - 70%, 50–55: Catalysts, talismans, pyromancy flames, whips, Skull Lantern
  - 85%, 60–66: Daggers, straight swords, curved swords, katanas, axes, small shields
  - 88%, 70–77: Greatswords, curved greatswords, thrusting swords, hammers, scythes, Dark Hand, medium shields
  - 91%, 80–88: Ultra greatswords, greataxes, great hammers, spears, halberds, greatshields
- Upgrade Equipment at every bonfire: after a confirmation, brings every carried weapon, shield and armor piece to the highest upgrade level among carried equipment using the same upgrade materials (each infusion path stays separate; Pyromancy Flames and the Bottomless Box are skipped; no materials or souls spent)
- Sell Items at every bonfire, with the native sell menu
- Sell Duplicates at every bonfire: after a confirmation, sells extra copies of armor and shields, and weapons beyond two of each. The most upgraded copies and equipped items are kept
- Optimize Armor: press SELECT on the Equipment screen to equip the best carried armor into empty slots without exceeding your target equip weight % (default 50%). Bonuses to equip load, max HP and stamina recovery count too. Configure target weight % and stat multipliers relative to Physical Defense (1.0x) at any bonfire under Optimize Armor (D-pad: 1% / 0.1x; LB / RB or Page Down / Up: 10% / 1.0x)
- Burn Boss Souls at every bonfire: cycle held boss souls with Left / Right and confirm with A to consume one for its souls plus all items and spells obtainable from it
- All shop prices reduced to 10%. Items sold more than 10 times by one merchant never resell for more than they cost
- Elemental and special weapon path ascensions at blacksmiths (Crystal, Lightning, Raw, Magic, Enchanted, Divine, Occult, Fire, Chaos) cost no souls and do not consume the material, though you still need to hold it. Normal upgrades and boss weapons keep their costs
- Every enemy and boss appears twice; a boss fight is won once both copies are dead, and dying brings both back at full HP
- Harmful falls (5 m and higher) always deal the minimum of about 6% of max HP; bottomless pits still kill
- Start menu opens with Equipment selected
- Travel to Cursed Arena from Firelink Shrine
- Durability Rework in Q Souls (off by default) removes normal hit and block wear. Acid stops at 1. Special attacks and sacrifice rings keep their costs. Includes Crystal weapons.
- Hide Aura Effects in Q Souls (on by default) hides the glow of rings, gear and buffs around your own character. HUD icons, weapon buffs and ailments stay visible
- Arrows & Bolts aren't consumed in Q Souls (on by default) keeps arrows, greatarrows and bolts when firing; you still need at least 1 equipped
- Bonfire Q Souls menu to change: FPS Cap, FOV (Y axis), Camera Distance, Level Cap and New Game cycle (NG to NG+6; keeps world progress, reload the area to fully apply)
- Level Cap in Q Souls (default 100): steps of 5, or 100 with LB / RB or Page Down / Up, up to "None" (the game ends at SL 713). Press A or Enter to apply. If your level is above it, you are asked first, then lowered and refunded the souls
- FPS timing fixes: [DS1 FPS Unlock by zofrea1](https://github.com/zofrea1/DS1-FPS-Unlock-PTDE-Remastered), [MIT license](third_party/ds1-fps-unlock/LICENSE)
