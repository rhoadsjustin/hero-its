# Warlord combat

Milestone 1, piece 1. Code in `Source/HeroRTS/Hero/` and `Source/HeroRTS/Abilities/`.
Compiled on UE 5.8.4 Linux; the `HeroRTS.Warlord.*` automation tests pass. Not yet played in the editor.

## What's in

| Part | How |
|---|---|
| Gameplay Ability System | `AHeroCharacter` owns an ability system component and `UWarlordAttributeSet` (Health, MaxHealth). Abilities are predicted locally; hits, damage, stuns and buffs happen only on the server. |
| Light combo | `UWarlordAbility_Attack`. One swing per press; presses inside the combo window chain hit 1, 2, 3, then wrap. Damage per hit, reach, arc and max targets come from the weapon for the current age. |
| Block | `UWarlordAbility_Block`. Held. Adds `State.Blocking`; damage from the front is cut to 20% and the hero walks at half speed. |
| Shield Bash | `UWarlordAbility_ShieldBash`. Short-range hit that damages and stuns for 1.5 s, 8 s cooldown. Bashing out of a block is allowed. |
| War Cry | `UWarlordAbility_WarCry`. Granted when the faction reaches Age 2 (removed if it ever goes back). Friendly pawns within 12 m deal 25% more damage for 10 s, 30 s cooldown. |
| Weapon swap | The hero listens to `AHeroRTSPlayerState::OnFactionAgeChanged`. Age 1: iron sword and round shield, single target. Age 2: steel war axe and kite shield, 150 degree swings that cleave up to 4 enemies. Age 3: two-handed warhammer, no shield, slow heavy blows (up to 3 enemies) and 1.5x damage to buildings where the sword and axe do 0.3x. |
| Health and death | Damage arrives through `TakeDamage` (the shared damage rule). At zero health the hero is dead, `AHeroCharacter::OnHeroDied(Hero, Killer)` fires once on the server, and the hero calls `AHeroRTSGameMode::ReportKill`, which awards XP, respawns it at the town hall and checks for a winner. The hero never destroys itself. |

All numbers are in Project Settings > Game > Warlord Combat (`UWarlordCombatSettings`, saved to
`Config/DefaultGame.ini`).

## Controls (guesses)

| Action | Keyboard and mouse | Xbox pad |
|---|---|---|
| Attack | Left click | X |
| Block (hold) | Right click | LT |
| Shield Bash | Q | RB |
| War Cry | F | Y |

They are ignored while in command view, and the combat input context sits below the command view
context, so the shared keys (left click, Q, X) go to command view there.

## Hooks for other pieces

- **Team**: `UWarlordCombatLibrary::GetTeamId` reads `IGenericTeamAgentInterface` first, then the
  `AHeroRTSPlayerState` of the actor, its owner or its instigator. Actors with no team (dummies) can be hit but are never friends.
- **War Cry on units**: units and towers should multiply their damage by
  `UWarlordCombatLibrary::GetOutgoingDamageMultiplier(Self)`; otherwise War Cry does nothing for them.
- **Stun on units**: characters without an ability system get their movement switched off for the stun.
  `UWarlordCombatLibrary::IsStunned(Actor)` tells AI to hold off attacking.
- **Kills**: hero hits use `UGameplayStatics::ApplyDamage` with the hero's controller as instigator, so
  victims can report their own kills.

## Placeholders

- No animations: the weapon and shield are basic shapes on the capsule that sweep and punch in code.
  Each weapon has optional mesh and per-hit montage slots in the settings for real art.
- War Cry has no sound or effect yet.

## Guesses to confirm

- All numbers above.
- Whether War Cry also buffs the Warlord (`bWarCryBuffsHero`, off).
- Controller layout above.
- Age 3 warhammer numbers (95/95/160 damage, 0.9 s swings, 1.5x vs buildings) and Age 3 price (800 wood, 600 stone) are guesses. Blocking still works without a shield. Age 3 has no new ability yet.
