#include "Abilities/WarlordGameplayTags.h"

namespace WarlordTags
{
	UE_DEFINE_GAMEPLAY_TAG(Ability_Attack, "Ability.Warlord.Attack");
	UE_DEFINE_GAMEPLAY_TAG(Ability_Block, "Ability.Warlord.Block");
	UE_DEFINE_GAMEPLAY_TAG(Ability_ShieldBash, "Ability.Warlord.ShieldBash");
	UE_DEFINE_GAMEPLAY_TAG(Ability_WarCry, "Ability.Warlord.WarCry");

	UE_DEFINE_GAMEPLAY_TAG(State_Blocking, "State.Blocking");
	UE_DEFINE_GAMEPLAY_TAG(State_Stunned, "State.Stunned");
	UE_DEFINE_GAMEPLAY_TAG(State_Dead, "State.Dead");

	UE_DEFINE_GAMEPLAY_TAG(Cooldown_ShieldBash, "Cooldown.Warlord.ShieldBash");
	UE_DEFINE_GAMEPLAY_TAG(Cooldown_WarCry, "Cooldown.Warlord.WarCry");

	UE_DEFINE_GAMEPLAY_TAG(SetByCaller_Duration, "SetByCaller.Duration");
}
