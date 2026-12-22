# Hero RTS for Xbox: build handoff

Status as of 2026-12-14. Working title: "Hero RTS". Owner: JR.

This file captures every design decision made so far, what is still open, and the first milestone to build. Sections marked **Decided** are settled. Sections marked **Suggested** are recommendations that have not been confirmed and can be changed. Sections marked **Open** need a decision from JR before they are built.

## 1. Concept

A hero-based real-time strategy game. The player controls a single hero in third person, and also builds a base, gathers resources, builds defenses and raises an army. Environments and buildings can be destroyed in a physically accurate way. The game supports single-player and multiplayer, in both cases against other heroes and their factions.

## 2. Decided

### Platform and engine
- Target platform: Xbox (console and PC through the Xbox ecosystem).
- Engine: **Unreal Engine 5**. Chosen for built-in Chaos destruction and strong third-person tooling. Unity was considered and rejected because the destruction layer would have to be built or bought.

### Camera and control
- The hero is played in **third person**.
- The player can **leave third person and enter a command view** to give army orders, place buildings and manage the base.
- The two views are modes of the same match, switched at will.

### Hero
- Fighting style (melee, ranged, abilities) is **determined by the hero's class and chosen weapons**, not fixed globally.
- The hero has a **level progression** earned by fighting.

### First hero class: Warlord (decided 2026-12-14)
A melee hero who fights beside the army. Milestone 1 builds Age 1 and Age 2 only.

| Age | Weapon | Play | Ability |
|---|---|---|---|
| 1 | Iron sword and round shield | Light combo, block | Shield Bash: short-range stun |
| 2 | Steel war axe and kite shield | Wider swings that cleave several enemies | War Cry: nearby friendly units deal more damage for a short time |
| 3 | Two-handed warhammer | Slow heavy blows, bonus damage to buildings | (later) |

Why: melee with Gameplay Ability System montages on the third-person template is the best-trodden path in UE5, the Age 2 upgrade is obvious on screen, and War Cry ties the hero to the army. Ranger (bows) and Breaker (building destruction) were considered; Breaker may suit a later class.

### Economy
- Starting resources are **wood and stone**, in the style of Age of Empires 2.
- The economy is tied to **faction technology progression** (ages). More resources may arrive with later ages; only wood and stone exist initially.

### Progression: two tracks that feed each other
| Track | How it advances | What it gives |
|---|---|---|
| Hero level | Earned by fighting | Level 1: class and weapons set the fighting style. Mid levels: new class abilities. Top levels: strongest abilities and a bigger army. |
| Faction age | Bought with wood and stone | Age 1: wood and stone, basic buildings, one unit type. Age 2: new buildings, units and defenses. Age 3: top units, siege, strongest defenses. |

Cross-links between the tracks:
- **Advancing a faction age unlocks better weapons for the hero.**
- **A higher hero level raises the army size the player can field.**

The intent is that neither track can be ignored: a pure fighter stalls on gear, and a pure builder cannot field a large army.

### Hero gear
- **Decided 2026-12-21:** a small set of gear for V1 (six pieces, half for battle and half for command), found at random in guarded chests on the map and kept for one match. No rarities or inventory screen in V1. The pieces and numbers are guesses; see docs/gear.md.

### Win condition
- The hero **respawns at the base while the faction's town hall stands**.
- To win: **raze the enemy town hall, then kill the enemy hero**.
- Expected match arc: early skirmishes where deaths cost time, a siege on the town hall, then a final hunt for a hero with no respawn left.

### Build order
1. **Core loop in single-player**: one hero, wood and stone, one defense, one unit type.
2. **One AI hero and faction** to play against.
3. **Networked destruction**: decide the plan, then prototype it with two players. This is the riskiest part of the project and was deliberately deferred until the core loop works.
4. **Playtest** with friends on PC and console through the Xbox CLI.

## 3. Open

These were raised and left for later. Do not build an answer to them without asking.

- ~~Respawn cost.~~ **Decided 2026-12-17:** a respawn timer that grows with hero level (8 s at level 1, +5 s per level, capped at 60 s; numbers in Project Settings > Game > Hero RTS Progression). No resource cost.
- ~~Multiplayer sides.~~ **Decided 2026-12-17:** people play against each other; each human gets their own team and base, and the AI faction keeps its own.
- ~~Town hall rebuilding.~~ **Decided 2026-12-17:** a town hall that is fully destroyed can't be rebuilt (placing one is refused with "town hall lost"). Any damaged building, the town hall included, can be repaired by workers: right-click it with workers selected. A full repair costs half the building's price, paid as the repair goes (guess; RepairCostShare and RepairPerSecond in DefaultGame.ini).
- **Networked destruction design.** One idea on the table, not decided: a server-authoritative model where the server (PlayFab Multiplayer Servers) decides fracture events and gameplay-relevant collapse, and each client simulates cosmetic debris locally.
- **How command view looks and controls on a gamepad.**
- **Number of hero levels, cost of each age, army size numbers.**
- **Game name, art style, factions and their differences.**

## 4. Suggested technical approach

None of this is confirmed. It is a reasonable starting point for Unreal Engine 5.

- **Keep game rules server-side from day one**, even though milestone 1 is single-player. Use Unreal's server-authoritative gameplay framework (GameMode for rules, GameState and PlayerState for replicated state) so milestone 3 does not require a rewrite. Single-player then runs as a listen server with one player.
- **Hero abilities and levels**: Gameplay Ability System, with classes and weapons granting ability sets and attributes.
- **Destruction**: Chaos Destruction with Geometry Collections for buildings. In milestone 1 it runs locally with no networking concerns. Keep "building health and destroyed state" (gameplay) separate from "how the pieces fly" (cosmetic), because that split is what the networked design will rely on.
- **Units**: start with simple AI-controlled characters and behavior trees for one unit type. Revisit a mass-simulation approach only if unit counts require it.
- **Command view**: a second camera and input mode on the same player controller, with selection, move and attack orders, and building placement with a ghost preview.
- **Data-driven definitions**: units, buildings, ages, costs and hero levels in data assets or tables so balance changes need no code.

## 5. Milestone 1 scope: core loop in single-player

Goal: one playable loop on one small map, without AI opponents or networking.

Must have:
- The Warlord hero in third person: sword-and-shield combo and block, Shield Bash, and War Cry after Age 2.
- Toggle between third person and command view.
- Wood and stone: resource nodes on the map, workers that gather and deliver to the town hall, and a HUD showing both counts.
- A town hall, one production building that trains one unit type, and one defensive structure, all placed from command view and paid for in wood and stone.
- Army orders from command view: select, move, attack.
- Hero XP and levels from fighting, with army size rising with hero level.
- Faction Age 1 to Age 2, bought with wood and stone, unlocking the Warlord's war axe and kite shield.
- A static enemy town hall and target dummies or passive enemy units to fight.
- Destructible buildings using Chaos, local only.
- Hero respawn at the town hall while it stands; win when the enemy town hall is razed and the enemy hero stand-in is killed.

Out of scope for milestone 1:
- AI opponent behavior (milestone 2).
- Any multiplayer or replication testing (milestone 3).
- Xbox packaging and playtests (milestone 4).
- Age 3, more unit types, more resources, multiple hero classes.

Suggested first tasks for the build agent:
1. Create the Unreal Engine 5 project from the third-person template, with C++ enabled and Chaos destruction plugins on.
2. Build combat for the Warlord (see section 2, First hero class).
3. Build the hero controller and the third person to command view toggle.
4. Add resources, workers and the town hall drop-off loop.
5. Add building placement and the three starting buildings.
6. Add the unit type, selection and orders.
7. Add hero levels, the age upgrade and the two cross-links.
8. Add the respawn rule and win condition.
9. Make buildings destructible with Chaos.

## 6. Xbox CLI notes

The Xbox CLI does not build the game. It handles the publishing and operations side, and it is what milestone 4 uses. Details below come from coverage of Microsoft's December 2, 2026 announcement and should be verified against `xbox --help` and the repository before relying on them.

- Official open-source tool, MIT licensed, at github.com/xbox/cli. In public preview. The command is `xbox`.
- Works alongside the Xbox Game Development Kit (GDK); it does not replace it.
- Covers Partner Center, Xbox services and PlayFab with one sign-in: creating a game or a development sandbox, test accounts, package inspection, playtests for selected audiences, and PlayFab multiplayer servers, player data and inventories.
- Built for scripts and agents: commands can return JSON, and `xbox --skill` provides a guide for AI agents.
- Commands seen in coverage: `xbox auth login`, `xbox context set title-id`, `xbox game list`, `xbox playtest create`, `xbox upgrade`, with `--output json` and `--no-input` flags.
- Announced alongside it: no up-front concept approval for new titles, and retail Xbox consoles usable as development kits for ID@Xbox studios.

## 7. Reference material

- Whiteboard with the core loop, progression tracks, milestones and the deferred destruction-sync idea: https://claude.ai/artifact/3qUFMBHrMBDrHejQqYzKiQ
- Concept animatic, 32 seconds, showing one match from third person through command view, march, siege and victory: `Hero RTS concept.mp4`
