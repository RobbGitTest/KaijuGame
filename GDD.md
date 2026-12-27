# KaijuGame: Game Design Document

> Status: v0.6 (shared fuel for running, jumping, thrusting and dashing; run burst and turn-around; back-step turn and hop). Items marked **[TUNE]** are starting values to adjust by feel.
> Items marked **[OPEN]** are undecided. Claude should ask before assuming.

## 1. Vision

A colorful, anime-inspired third-person action game where you pilot **Heavy**, a blue hovering
mech armed with lightning weaponry, as part of an elite squad of mech riders defending humanity
from kaiju. You rush through city and forest landscapes fighting swarms of small kaiju while
trying to stop a massive kaiju from destroying city blocks.

**Project goal:** this is also an experiment in how much Claude Code can accomplish in
Unreal Engine 5.7. The focus is on **game feel**: the character controller, hovering,
sprinting, jet jumping and thrusting, dashing, shooting and particle effects.

**Success criteria**
1. A character controller the developer is personally satisfied with.
2. A hectic boss fight: the player rushes in to defend the city from small kaiju while stopping
   a massive kaiju that is destroying city blocks.

## 2. Design Pillars

1. **Feel first.** Movement and shooting must feel responsive, weighty and satisfying before anything else is built.
2. **Scale contrast.** A nimble mech against both small swarms and building-sized kaiju.
3. **Readable chaos.** Lightning, impacts and destruction look spectacular but never hide threats or the crosshair. Kaiju telegraph attacks by lighting up before they strike.
4. **Punishing but fair.** Damage hurts, but every dangerous attack is telegraphed and dodgeable.
5. **Iterate fast.** Gameplay values live in data (UPROPERTY / data assets), not hard-coded, so tuning needs no recompile.

## 3. Setting and Story

- Humanity faces recurring kaiju attacks.
- The player belongs to an elite squad of mech riders. Heavy is the first playable mech.
- Story is a light framing for now. Details **[OPEN]**.

## 4. Art Direction

- **Colorful, anime-inspired** look: strong colors, bold readable silhouettes, stylized lightning and impact effects.
- **Movement inspiration:** the Armored Core series (fast, weighty, boost-driven mech movement).
- **Kaiju inspiration:** Godzilla-style monsters whose bodies **light up before attacks** as the telegraph.
- Reference material for the look: **[OPEN]**.

## 5. Player Character: Heavy

| Attribute | Value |
|---|---|
| Role | Frontline mech |
| Look | Blue armored mech, anime-inspired |
| Theme | Lightning / electricity |
| Movement | Grounded hover, sprint, liftoff jump with fuel thrust, dash evade |
| Weapons | Lightning machine gun, charged shot, lightning sword special |
| Defense | Health bar only, 100 hit points (no shield or armor) |

Existing assets: a `_Dev` folder contains the Heavy character with a material and some particles.
Only one playable character for now.

## 6. Camera

- **Third-person chase camera**, set further back to show the mech's size and kaiju scale.
- Spring arm with light camera lag; clear FOV increase while running at speed (not while dashing).
- Aim reticle at screen center when free-aiming; shot direction is derived from the camera.
- In lock-on, the camera frames both Heavy and the target. **[OPEN]**: exact framing.

## 7. Controls

Gamepad and keyboard/mouse are supported equally via **Enhanced Input**
(Input Actions + Mapping Contexts, no hard-coded keys).

| Action | Gamepad | Keyboard / Mouse |
|---|---|---|
| Move | Left stick | WASD |
| Look / aim | Right stick | Mouse |
| Liftoff jump (press) / fuel thrust (hold in air) | A / Cross | Space |
| Sprint (hold) | B / Circle | Left Shift (hold) |
| Dash evade | Tap B / Circle | Tap Left Shift |
| Fire (machine gun) | Right trigger | Left mouse |
| Charged shot | Hold right trigger | Hold left mouse |
| Lightning sword special | **[OPEN]** | **[OPEN]** |
| Lock-on toggle | Right stick click | Middle mouse |

Bindings are placeholders and can change.

## 8. Movement

### 8.1 Two movement schemes

**Free movement (no lock-on):** Heavy turns to face the direction of the movement input,
relative to the camera.

**Lock-on movement:** when locked to a target, Heavy faces the target and **strafes
around it**. Movement input moves Heavy relative to the target (left/right orbits, forward/back
closes and opens distance). Two actions break the facing while the lock and camera stay on the target:
- **Running (hold sprint with a direction, on the ground):** Heavy turns to face the movement input and
  runs that way. Releasing sprint or leaving the ground turns it back to the target.
- **Dashing with a direction:** Heavy quickly turns to the dash direction, lunges, then turns back to the
  target when the dash animation ends (or goes straight into a run if sprint is held). A dash with no
  direction, or pointing away from the target, is a back-step that keeps facing the target.

Switching between schemes should be smooth. The mech rotates, not snaps.

### 8.2 Grounded hover
- Heavy floats a fixed height above terrain, following slopes smoothly.
- Hover height is found by downward trace; the mech eases toward the target height with a spring/damping feel. **[TUNE]**
- Responsive acceleration with a little inertia and drift on direction changes (Armored Core-style).
- Visual banking into turns and pitching with acceleration.

### 8.3 Sprint (running)
- **Hold** Left Shift / B to run: a higher top speed and acceleration while held. Running **burns fuel**.
- **Burst start:** a run begins with a sudden surge above run speed and a quick turn toward the input, then
  settles to run speed.
- **Sharp turns:** while running, Heavy grips and swings quickly into a new direction instead of sliding.
- **Turn-around:** reversing direction at run speed makes Heavy skid to a stop while whipping around to its
  left, then burst off the other way (inspired by *Super Mario Sunshine*). Gentler turns just steer. Jumping,
  dashing or steering back during the skid interrupts it.
- **Only on the ground:** Heavy can't start or continue running in the air. If sprint is held on landing, the
  run starts then.
- **Momentum:** jumping or dropping out of a run keeps its speed until landing. It can be lost but not gained,
  and an air dash ends it.
- The camera FOV widens clearly once Heavy is actually running at speed.

### 8.4 Liftoff jump and fuel thrust
- **Liftoff (press Space / A while hovering):** a jet launch that propels Heavy upward and along the
  current movement input (a horizontal push on top of the existing momentum). It costs a little **fuel**.
- **Thrust (hold Space / A in the air):** once Heavy stops rising, the thrusters engage and carry it in
  a **gentle climb**, burning **fuel**. Releasing drops Heavy; pressing again in the air resumes thrust
  while fuel remains. Thrust also arrests a fall (e.g. after running off a ledge).
- Air control is limited while falling and somewhat better while thrusting.
- Landing: the hover spring catches Heavy as it nears the ground and returns it to hover height.
  A dust/shockwave effect on landing is planned (movement events already exist for it).

### 8.5 Fuel
- One shared resource that works like a **stamina bar** (Dark Souls, Breath of the Wild). **Running, dashing,
  liftoff and thrust** all use it, which also limits dash spam.
- **Blue flame = burning fuel.** The thrusters are blue exactly while a move uses fuel, and red otherwise.
- **Recharges quickly** a short moment after the last use: very fast on the ground, slower in the air.
- Any fuel left is enough for one more dash or jump. **Emptying the tank exhausts Heavy:** no running,
  dashing or thrusting until part of the bar is back, and the recharge starts later.
- After exhaustion a held run doesn't restart by itself; sprint must be pressed again.
- Heavy can **always jump**, even exhausted. That jump is free and keeps the red flame.
- Shown on the HUD as a bar (red when low; the bar and its background pulse red while exhausted).

### 8.6 Dash evade
- Triggered by a **quick tap** of Left Shift / B (holding sprints instead). The dash fires on release
  of the tap, so the tap window is kept short.
- A short, locked lunge at high speed in the **movement input direction**. Heavy snaps to face it as the
  dash starts. Used to get out of telegraphed attacks.
- **Back-step (no input):** Heavy quickly turns to face where the camera looks (or the lock-on target), then
  jumps backward with a flip and a **small hop**. In the air it holds altitude instead of hopping.
- The extra speed bleeds off into normal movement afterwards, so the dash flows into a slide.
- **Dash into run:** with sprint held, Heavy finishes the dash first, then turns quickly toward the input and
  runs, with a burst if it changes direction.
- **Air dash:** holds altitude during the lunge. There is no limit per airtime; fuel and a slightly
  longer cooldown limit it.
  Thrust pauses during a dash.
- **Costs fuel** (see 8.5), with a short **cooldown** between dashes.
- Invulnerability: a short window at the start of the dash is tracked, but nothing uses it until the
  health/damage system exists. **[OPEN]**: whether it should grant full invulnerability.

### 8.7 Starting values **[TUNE]**
| Parameter | Start |
|---|---|
| Max hover speed | 1200 cm/s |
| Acceleration | 2400 cm/s² |
| Sprint speed / acceleration | 2000 cm/s / 3000 cm/s² |
| Run burst | 2600 cm/s for 0.2 s, turning at 900 °/s |
| Run turning | 12000 cm/s² toward new input, body turns at 720 °/s |
| Run turn-around | 0.467 s (skid 55%), from 120° of direction change at 1300 cm/s or more |
| Sprint FOV increase | +16° |
| Hover height | 120 cm |
| Liftoff vertical speed | 1400 cm/s (≈ 650 cm peak) |
| Liftoff horizontal push | 600 cm/s (max 2400 cm/s horizontal) |
| Air control (falling / thrusting) | 0.4 / 0.6 |
| Thrust climb speed | 250 cm/s |
| Fuel tank | 100 units |
| Fuel cost: run / thrust | 12/s (≈ 8 s) / 25/s (≈ 4 s) |
| Fuel cost: jump / dash | 10 / 25 |
| Fuel recharge | 80/s on the ground (0.4 s after the last use), 15/s in the air (after 0.5 s) |
| Exhaustion | recharge starts after 0.8 s, ends at 30% fuel |
| Dash | 3500 cm/s for 0.2 s (≈ 700 cm + slide), bleeds off at 7000 cm/s² |
| Dash cooldown | 0.6 s from dash start (0.8 s between air dashes) |
| Back-step turn | 0.083 s for 180° (5 frames at 60 fps) |
| Back-step hop | 450 cm/s upward (≈ 70 cm peak) |
| Dash tap window | released within 0.15 s |
| Air dashes per airtime | unlimited (fuel only) |
| Heavy health | 100 hit points |
| Dash invulnerability window (unused yet) | 0.15 s |
| Lock-on turn rate (strafing / running / dashing) | 540 / 900 / 1800 °/s |
| Firing resumes after a run or dash (see 9.6) | 0.3 s |

## 9. Combat

### 9.1 Lightning machine gun (primary)
- Rapid-fire **projectile** lightning bolts (travel time, not hitscan).
- High fire rate, light damage per shot, small spread. **[TUNE]**
- Impact: electric burst VFX, hit marker, subtle camera shake.

### 9.2 Charged shot
- Hold fire to charge; release for a larger, high-damage bolt with an area impact.
- Charge time and damage **[TUNE]**. Piercing or not: **[OPEN]**.

### 9.3 Lightning sword (special)
- A melee special that manifests a glowing blade of lightning, **lightsaber-like**.
- Strong close-range slashes that deal heavy damage; good against small swarms and massive kaiju weak points.
- Activation, duration, cooldown or energy cost **[OPEN]**.
- Needs a mesh/VFX blade and a short attack animation. This is a prime test for Claude's animation work.

### 9.4 Targeting and aim
- **Free aim** with the reticle when not locked on.
- **Lock-on** to a target (see 8.1). Aim assist on gamepad **[OPEN]**.

### 9.5 Damage model
- Player: **health bar only**, 100 hit points **[TUNE]**, shown on the HUD. Damage should feel **punishing**: a few big hits are dangerous, with clear hit feedback (screen flash, shake, sound).
- Enemies: health values, with optional weak points on massive kaiju **[OPEN]**.

### 9.6 Firing restrictions
Moving fast and attacking are a trade-off. These rules apply with or without lock-on:
- Heavy **cannot fire while running**, or **during a dash and its animation**.
- Holding sprint only blocks firing while Heavy is really running. In the air, standing still or exhausted
  (see 8.5), where sprint does nothing, Heavy can fire.
- Firing becomes available again a short moment after the run or dash ends, so Heavy can turn back to the target.
- **Machine gun:** if fire is still held at that point, it **resumes by itself**, with no new press.
- **Charged shot:** running or dashing **cancels the charge**. The charge is lost, not fired or saved.
- **[OPEN]**: the machine gun and the charged shot are both bound to holding the same button (see 7), so
  they need separate inputs or a rule for telling them apart.

## 10. Enemies

| Type | Role | Prototype behavior |
|---|---|---|
| Small kaiju | Swarming melee threats | Rush at Heavy, attack when close, light up briefly before striking |
| Massive kaiju | Boss-scale threat | Large health pool, stomps, tail sweeps and a ranged blast, each telegraphed by lighting up. Destroys city blocks as it advances |

- The **light-up telegraph** is the central readability mechanic: body glow (emissive) before every attack.
- Placeholders first (simple shapes or a basic mesh). The developer has kaiju models to integrate later.

## 11. Boss Fight Goal

The target experience: Heavy rushes through the city, fighting small kaiju that distract
and swarm, while a massive kaiju stomps through city blocks. The player must balance
protecting the city, killing small kaiju, and dealing enough damage to the big one.
Details such as phases, city-health or timer **[OPEN]**.

## 12. Environments and Destruction

- **City** and **forest** landscapes built from developer-supplied environment assets.
- **Buildings and trees should be destructible** (at a later milestone). Approach **[OPEN]**: Chaos destruction vs. swapping to a broken mesh vs. simple scripted collapse. Start with the simplest approach that looks good.
- Claude should not modify imported environment assets without being asked.

## 13. VFX, Animation and Audio

- **Niagara** for lightning bolts, impact bursts, hover thrusters, boost trails, dash streaks, landing dust and the lightning sword.
- Existing Heavy particles in `_Dev` should be reused where possible.
- **Animation experiment:** the developer wants to test what Claude can do for animation. Likely strong areas: procedural motion (banking, hover bob, recoil in code), Animation Blueprint and state setup, montage triggers. Hand-keyed animation is a harder area, so expect to iterate and check results in the editor.
- Audio: placeholder sounds first. **[OPEN]**

## 14. Technical Approach

- Engine: **Unreal Engine 5.7**. Language: **C++ first**, Blueprints for tuning, visuals and UI.
- Suggested structure (subject to change):
  - `AHeavyCharacter` (pawn, camera, input, lock-on)
  - Custom movement component for hover, boost and dash
  - `ULockOnComponent` (target selection and strafe logic)
  - `AProjectile` (lightning bolt) and a weapon component
  - `UHealthComponent`
  - Kaiju base class with an attack telegraph system (emissive glow + timed attack)
  - Data assets for movement and weapon tuning
- Use Enhanced Input. No direct key bindings in code.
- Single-player only.

## 15. Milestones

1. **Controller prototype:** hover movement, free-movement scheme, camera, input for both devices, on a flat test map using the Heavy asset.
2. **Sprint, jump and dash:** sprint, liftoff, fuel thrust with HUD bar, landing, tap dash (done except landing/dash VFX).
3. **Shooting:** machine gun projectiles, crosshair aiming, impact VFX, then the charged shot.
4. **Lock-on:** target selection and the strafing movement scheme.
5. **Targets and enemies:** dummy target, then a small kaiju with chase, telegraph and attack.
6. **Lightning sword:** blade VFX, attack, animation.
7. **Feel pass:** tune everything, camera shake, FOV, hit feedback, placeholder audio.
8. **Massive kaiju and city:** boss placeholder with telegraphed attacks, environment and destruction.
9. **Boss fight:** put it together into the target experience.

## 16. Out of Scope (for now)

Multiplayer, additional playable characters, story cutscenes, save system, menus, localization.

## 17. Working Agreement for Claude Code

- Read this file and `CLAUDE.md` before large tasks.
- Ask about **[OPEN]** items instead of guessing.
- Put tunable gameplay values in `UPROPERTY(EditAnywhere)` fields or data assets.
- Build with the command in `CLAUDE.md` after each C++ change and fix compile errors.
- Do not touch `Binaries/`, `Intermediate/`, `Saved/` or imported environment assets.
- Treat the Heavy asset in `_Dev` as the source of truth for the character mesh, material and particles.
- Make small, reviewable changes and describe what changed so they can be committed.
