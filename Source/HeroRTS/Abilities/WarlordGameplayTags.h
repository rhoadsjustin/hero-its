#pragma once

#include "NativeGameplayTags.h"

/** Native gameplay tags for the Warlord. Defined in C++ so no tag table asset is needed. */
namespace WarlordTags
{
	HERORTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Attack);
	HERORTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_Block);
	HERORTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_ShieldBash);
	HERORTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Ability_WarCry);

	/** On the hero while the block is held. Incoming frontal damage is reduced. */
	HERORTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Blocking);
	/** On anything with an ability system that a Shield Bash hit. Blocks all hero abilities. */
	HERORTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Stunned);
	HERORTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(State_Dead);

	HERORTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_ShieldBash);
	HERORTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(Cooldown_WarCry);

	/** SetByCaller key for effect durations (stun length, cooldown length). */
	HERORTS_API UE_DECLARE_GAMEPLAY_TAG_EXTERN(SetByCaller_Duration);
}
