#include "AOStateTags.h"

namespace AOStateTags
{
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Equip_Normal, "State.Equip.Normal", "Unarmed equip state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Equip_Sword, "State.Equip.Sword", "Sword equip state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Equip_Shield, "State.Equip.Shield", "Shield equip state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Equip_Spear, "State.Equip.Spear", "Spear equip state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Equip_Axe, "State.Equip.Axe", "装备斧头");


	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_LightAttack, "State.Combat.LightAttack", "Light attack state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_HeavyAttack, "State.Combat.HeavyAttack", "Heavy attack state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_CombatWindow, "State.Combat.CombatWindow", "Combat window state");
	// 轻击蒙太奇的通知写入这个标签，轻击能力据此开启武器命中检测。
	UE_DEFINE_GAMEPLAY_TAG_STATIC(State_Combat_TriggerWindow, "State.Combat.TriggerWindow");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_Combating, "State.Combat.Combating", "Combat chain state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_Recovery, "State.Combat.Recovery", "Recovery state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_Preparation, "State.Combat.Preparation", "Preparation state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Ability_Roll_PerfectDodge, "Ability.Roll.PerfectDodge", "Roll animation perfect dodge window");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_Roll, "State.Combat.Roll", "Roll state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_Sprint, "State.Combat.Sprint", "Sprint state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_Jump, "State.Combat.Jump", "Jump state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_Block, "State.Combat.Block", "Block state");
	// 只承诺格挡的防御动作，结算时仅允许格挡收益。
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Defense_GuardOnly, "Defense.GuardOnly", "Only guarding can mitigate hits during this action");
	// 主动尝试弹反的防御动作，错过窗口时承受正常命中。
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(Defense_ParryAttempt, "Defense.ParryAttempt", "Only a timed parry can mitigate hits during this action");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_Parried, "State.Combat.Parried", "Parried reaction state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_Broken, "State.Combat.Broken", "Guard broken state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_HitReact_Light, "State.Combat.HitReact.Light", "Light hit react state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_HitReact_Heavy, "State.Combat.HitReact.Heavy", "Heavy hit react state");
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Combat_Engaging, "State.Combat.Engaging", "Engaging state");
	// 格挡和慢速导航各持有自己的计数，结束时独立释放。
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Movement_Walk, "State.Movement.Walk", "Ability requests the shared walking gait");

	
	UE_DEFINE_GAMEPLAY_TAG_COMMENT(State_Harvest_HitWindow, "State.Harvest.HitWindow", "Harvest hit window state");
}
