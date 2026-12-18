#include "AOCharacterCombatManagerComponent.h"
#include "CoreMinimal.h"
#include "AegisOdyssey/AOAbilityTypes.h"
#include "AegisOdyssey/AOCombatEventTags.h"
#include "AegisOdyssey/AOCombatCueTags.h"
#include "AegisOdyssey/AOCombatMessageSubsystem.h"
#include "AegisOdyssey/AOCombatResultMessage.h"
#include "AegisOdyssey/AOStateTags.h"
#include "AegisOdyssey/AOGameplayTags.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Attack/Combat/AOMeleeWeaponTrace.h"
#include "AegisOdyssey/AbilitySystem/Abilities/Combat/GA_HitReact.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Combat/AOCombatAttributeSet.h"
#include "AegisOdyssey/AbilitySystem/Attributes/Core/AOHealthAttributeSet.h"
#include "CombatInterface.h"
#include "Components/CapsuleComponent.h"
#include "AbilitySystemComponent.h"
#include "AOCharacter.h"
#include "AOAllyWork.h"
#include "AOInputBufferComponent.h"
#include "AegisOdyssey/Character/Enemies/AOEnemy.h"
#include "AegisOdyssey/Player/AAOAIPlayerBotController.h"
#include "AOPersistentStateTagComponent.h"
#include "GameplayEffect.h"
#include "AegisOdyssey/Equipment/AOWeaponManagerComponent.h"
#include "AegisOdyssey/Equipment/Weapons/AOWeaponInstance.h"
#include "AegisOdyssey/Harvest/Items/AOHarvestToolInstance.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AbilitySystemBlueprintLibrary.h"
#include "AegisOdyssey/Combat/Effects/AOAttackEffectProfile.h"
#include "DrawDebugHelpers.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "Kismet/KismetSystemLibrary.h"
#include "MotionWarpingComponent.h"
#include "Animation/AnimMontage.h"
#include "TimerManager.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOCharacterCombatManagerComponent)

namespace AOCharacterCombatManagerComponentPrivate
{
	constexpr float CombatMagnetDebugDuration = 1.0f;
	// 杩欎袱涓?SourceId 鏄寔涔呯姸鎬佹爣绛剧粍浠堕噷鐨勬潵婧愭爣璇嗐€?
	// 杩欐牱鍋氱殑鎰忎箟鏄細鐮撮煣鍜岃寮瑰弽閮借兘鍚勮嚜鐙珛鍔犵姸鎬併€佺嫭绔嬫竻鐘舵€侊紝閬垮厤浜掔浉璇激銆?
	const FName ParriedSourceId(TEXT("Combat.Parried"));
	const FName BrokenSourceId(TEXT("Combat.Broken"));
	const FName HitReactSourceId(TEXT("Combat.HitReact"));

	// 缁熶竴鐢熸垚鈥滄帶鍒堕攣鈥濇爣绛鹃泦鍚堛€?
	// 杩欓噷闄や簡鍏蜂綋鐘舵€佹爣绛惧锛岃繕浼氶澶栧姞涓婅緭鍏ュ皝閿佹爣绛撅紝淇濊瘉瑙掕壊鍦ㄦ帶鍒舵€佷笅鏃笉鑳界Щ鍔ㄤ篃涓嶈兘缁х画鎺ユ敹鑳藉姏杈撳叆銆?
	FGameplayTagContainer MakeControlLockTags(const FGameplayTag& StateTag)
	{
		FGameplayTagContainer Tags;
		if (StateTag.IsValid())
		{
			Tags.AddTag(StateTag);
		}

		Tags.AddTag(FGameplayTag::RequestGameplayTag(TEXT("Gameplay.AbilityInputBlocked")));
		return Tags;
	}

	FGameplayTagContainer MakeHitReactTags(const FGameplayTag& StateTag)
	{
		FGameplayTagContainer Tags;
		if (StateTag.IsValid())
		{
			Tags.AddTag(StateTag);
		}
		return Tags;
	}
}

UAOCharacterCombatManagerComponent::UAOCharacterCombatManagerComponent(const FObjectInitializer& OI)
	:Super(OI)
{
}

void UAOCharacterCombatManagerComponent::BeginPlay()
{
	Super::BeginPlay();
}

// 先停止仍可能回调本组件的反应计时，再逐项释放来源；最后一次释放归还输入锁，随后交给父类销毁。
void UAOCharacterCombatManagerComponent::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BrokenStateTimerHandle);
	}
	for (FName SourceId : ControlLockSources.Array())
	{
		SetOwnerControlLocked(SourceId, false);
	}
	Super::EndPlay(EndPlayReason);
}

void UAOCharacterCombatManagerComponent::SetPerfectDodgeWindow(bool bOpen)
{
	ACharacter* Character = Cast<ACharacter>(GetOwner());
	if (!Character || !Character->HasAuthority() || !GetWorld()->IsGameWorld())
	{
		return;
	}
	if (!bOpen)
	{
		if (PerfectDodgeOrigin)
		{
			PerfectDodgeOrigin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		}
		return;
	}

	// The regular melee sweep can still find the body position the roll just vacated.
	// Only this query channel sees the stationary capsule. It never moves or blocks the character.
	const UCapsuleComponent* Body = Character->GetCapsuleComponent();
	if (!PerfectDodgeOrigin)
	{
		PerfectDodgeOrigin = NewObject<UCapsuleComponent>(Character);
		PerfectDodgeOrigin->SetCollisionEnabled(ECollisionEnabled::NoCollision);
		PerfectDodgeOrigin->SetCollisionObjectType(PerfectDodgeOriginChannel);
		PerfectDodgeOrigin->SetCollisionResponseToAllChannels(ECR_Ignore);
		PerfectDodgeOrigin->SetGenerateOverlapEvents(false);
		PerfectDodgeOrigin->SetCanEverAffectNavigation(false);
		PerfectDodgeOrigin->SetHiddenInGame(true);
		PerfectDodgeOrigin->RegisterComponent();
	}
	PerfectDodgeOrigin->SetCapsuleSize(Body->GetScaledCapsuleRadius(), Body->GetScaledCapsuleHalfHeight());
	PerfectDodgeOrigin->SetWorldLocationAndRotation(Body->GetComponentLocation(), Body->GetComponentQuat());
	bReportedPerfectDodge = false;
	PerfectDodgeOrigin->SetCollisionEnabled(ECollisionEnabled::QueryOnly);
}

void UAOCharacterCombatManagerComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                                      FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);
}

// 在服务器解析实际来袭与防御，格挡接触和普通命中各回报一次；只有这一击即时造成的生命损失计入受击强度。
void UAOCharacterCombatManagerComponent::ApplyDamageToTarget(const FAttackedInfo& AttackedInfo)
{
	// 绗竴闃舵寮€濮嬶紝鎵€鏈夋敾鍑诲懡涓兘搴斿湪杩欓噷姝ｅ紡鏀跺彛杩涚粺涓€鎴樻枟鍏ュ彛銆?
	// 鍛戒腑閲囬泦灞傚彧璐熻矗鍛婅瘔鎴戜滑鈥滆皝鎵撳埌浜嗚皝鈥濓紱鐪熸鐨勬潵婧愯В閲婂拰涓婁笅鏂囨瀯寤轰粠杩欓噷寮€濮嬨€?
	// 鐮撮煣鍙唬琛ㄢ€滃綋鍓嶅浜庡け琛″彈鎺ф€佲€濓紝涓嶄唬琛ㄥ悗缁懡涓笉鍐嶆垚绔嬨€?
	// 鍥犳杩欓噷涓嶈兘鎶?bIsBroken 褰撴垚鎴樻枟缁撶畻鎬诲紑鍏筹紝鍚﹀垯浼氭妸鐮撮煣鍚庣殑杩藉嚮浼ゅ鏁翠綋鍚炴帀銆?
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		UE_LOG(
			LogAegisOdysseyCombatTrace,
			Warning,
			TEXT("[CombatTrace][Manager] Early return: invalid owner/authority. Owner=%s HasAuthority=%s"),
			*GetNameSafe(GetOwner()),
			(GetOwner() != nullptr && GetOwner()->HasAuthority()) ? TEXT("true") : TEXT("false"));
		return;
	}

	if (!AttackedInfo.SourceASC.IsValid() || !AttackedInfo.TargetASC.IsValid())
	{
		UE_LOG(
			LogAegisOdysseyCombatTrace,
			Warning,
			TEXT("[CombatTrace][Manager] Early return: invalid ASC weak ptr. SourceASC=%s TargetASC=%s"),
			AttackedInfo.SourceASC.IsValid() ? TEXT("valid") : TEXT("invalid"),
			AttackedInfo.TargetASC.IsValid() ? TEXT("valid") : TEXT("invalid"));
		return;
	}

	UAbilitySystemComponent* SourceASC = AttackedInfo.SourceASC.Get();
	UAbilitySystemComponent* TargetASC = AttackedInfo.TargetASC.Get();
	if (!SourceASC || !TargetASC)
	{
		UE_LOG(
			LogAegisOdysseyCombatTrace,
			Warning,
			TEXT("[CombatTrace][Manager] Early return: null ASC. SourceASC=%s TargetASC=%s"),
			*GetNameSafe(SourceASC),
			*GetNameSafe(TargetASC));
		return;
	}

	AActor* SourceAvatarActor = SourceASC->GetAvatarActor();
	AActor* TargetAvatarActor = TargetASC->GetAvatarActor();
	if (!SourceAvatarActor || !TargetAvatarActor)
	{
		UE_LOG(
			LogAegisOdysseyCombatTrace,
			Warning,
			TEXT("[CombatTrace][Manager] Early return: null avatars. SourceAvatar=%s TargetAvatar=%s"),
			*GetNameSafe(SourceAvatarActor),
			*GetNameSafe(TargetAvatarActor));
		return;
	}

	// 征召时双方的旧攻击都可能还在途中。只复核涉及队员的角色间命中，保留自伤和环境伤害的原有规则。
	if (SourceAvatarActor != TargetAvatarActor && SourceAvatarActor->IsA<APawn>() && TargetAvatarActor->IsA<APawn>() &&
		(SourceAvatarActor->FindComponentByClass<UAOAllyWork>() || TargetAvatarActor->FindComponentByClass<UAOAllyWork>()) &&
		!IsCombatMagnetOpponent(SourceAvatarActor, TargetAvatarActor))
		return;

	UE_LOG(
		LogAegisOdysseyCombatTrace,
		Warning,
		TEXT("[CombatTrace][Manager] Resolve start. Source=%s Target=%s AttackTag=%s SkillTag=%s WeaponTag=%s"),
		*GetNameSafe(SourceAvatarActor),
		*GetNameSafe(TargetAvatarActor),
		*AttackedInfo.AttackTag.ToString(),
		*AttackedInfo.SkillTag.ToString(),
		*AttackedInfo.WeaponTag.ToString());

	// 绗竴闃舵鍏堟妸鏁屾垜鍏崇郴鏀跺彛鐐圭珛鍦ㄧ粺涓€鎴樻枟鍏ュ彛銆?
	// 褰撳墠鍗曚汉 PVE 榛樿鍙厑璁糕€滅帺瀹?<-> 鏁屼汉鈥濅簰鐩告垚绔嬶紝鍚庣画鍙嬩激/闃佃惀绯荤粺缁х画浠庤繖閲屾墿灞曘€?

	// 鍏堢粺涓€璁＄畻鏉ヨ鏂瑰悜涓庨槻寰℃墖鍖哄叧绯汇€?
	// 鍚庣画鏍兼尅鍜屽脊鍙嶉兘渚濊禆杩欓噷鐨勭粨鏋滐紝閬垮厤姣忕闃插尽璇箟鍚勮嚜鍗曠嫭绠椾竴閬嶈搴︺€?
	const FVector TargetLocation = TargetAvatarActor->GetActorLocation();
	const FVector TargetForward = TargetAvatarActor->GetActorForwardVector().GetSafeNormal2D();
	const FVector SourceLocation =
		AttackedInfo.EffectCauser.IsValid()
			? AttackedInfo.EffectCauser->GetActorLocation()
			: SourceAvatarActor->GetActorLocation();
	const FVector IncomingDirection = (SourceLocation - TargetLocation).GetSafeNormal2D();
	const bool bHasValidIncomingDirection = !IncomingDirection.IsNearlyZero();
	const bool bWithinBlockAngle =
		bHasValidIncomingDirection && IsWithinDefenseAngle(TargetForward, IncomingDirection, DefenseConfig.BlockHalfAngleDegrees);
	const bool bWithinParryAngle =
		bHasValidIncomingDirection && IsWithinDefenseAngle(TargetForward, IncomingDirection, DefenseConfig.ParryHalfAngleDegrees);

	const FGameplayTag DamageImmunityTag = TAG_Gameplay_DamageImmunity;
	const FGameplayTag BlockingWindowTag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Block.Blocking"));
	const FGameplayTag ParryWindowTag = FGameplayTag::RequestGameplayTag(TEXT("Ability.Block.Parry"));

	const bool bHitInvulnerability = TargetASC->HasMatchingGameplayTag(DamageImmunityTag);
	// 动画提供窗口，主动选择的防御方式限制窗口可结算的结果。默认玩家输入沿用原有动画规则。
	const bool bParryAttempt = TargetASC->HasMatchingGameplayTag(AOStateTags::Defense_ParryAttempt);
	const bool bHasParryWindow = !TargetASC->HasMatchingGameplayTag(AOStateTags::Defense_GuardOnly) && TargetASC->HasMatchingGameplayTag(ParryWindowTag);
	const bool bHasBlockWindow = !bParryAttempt && TargetASC->HasMatchingGameplayTag(BlockingWindowTag);
	const bool bHasBlockState = !bParryAttempt && TargetASC->HasMatchingGameplayTag(AOStateTags::State_Combat_Block);

	const bool bWasBlocked = bWithinBlockAngle && (bHasBlockWindow || bHasBlockState);
	const UObject* SourceObject = AttackedInfo.SourceObject.IsValid() ? AttackedInfo.SourceObject.Get() : static_cast<UObject*>(SourceASC);
	AActor* EffectCauserActor = AttackedInfo.EffectCauser.IsValid() ? AttackedInfo.EffectCauser.Get() : SourceAvatarActor;
	const auto SendCombatEvent = [SourceObject](
		AActor* Receiver,
		const FGameplayTag& EventTag,
		AActor* InstigatorActor,
		AActor* TargetActor,
		AActor* EffectCauserActorParam,
		float EventMagnitude)
	{
		if (Receiver == nullptr || !EventTag.IsValid())
		{
			return;
		}

		FGameplayEventData Payload;
		Payload.EventTag = EventTag;
		Payload.Instigator = InstigatorActor;
		Payload.Target = TargetActor;
		Payload.OptionalObject = const_cast<UObject*>(SourceObject);
		Payload.EventMagnitude = EventMagnitude;
		Payload.ContextHandle.AddInstigator(InstigatorActor, EffectCauserActorParam);
		if (SourceObject != nullptr)
		{
			Payload.ContextHandle.AddSourceObject(const_cast<UObject*>(SourceObject));
		}

		UAbilitySystemBlueprintLibrary::SendGameplayEventToActor(Receiver, EventTag, Payload);
	};

	const bool bRollOriginOnly = AttackedInfo.HitResult.GetComponent() && AttackedInfo.HitResult.GetComponent() == PerfectDodgeOrigin;
	// 手持装备发起的近战共用翻滚判定，采集工具与常规武器都以实际装备实例作为伤害来源。
	if (AttackedInfo.SourceObject.IsValid() &&
		(AttackedInfo.SourceObject->IsA<UAOWeaponInstance>() || AttackedInfo.SourceObject->IsA<UAOHarvestToolInstance>()) &&
		TargetASC->HasMatchingGameplayTag(AOStateTags::Ability_Roll_PerfectDodge) &&
		IsCombatMagnetOpponent(SourceAvatarActor, TargetAvatarActor))
	{
		if (!bReportedPerfectDodge)
		{
			bReportedPerfectDodge = true;
			SendCombatEvent(TargetAvatarActor, AOCombatEventTags::GameplayEvent_Combat_Roll_PerfectDodgeSuccess,
				TargetAvatarActor, SourceAvatarActor, EffectCauserActor, 0.f);
			FAOCombatResultMessage Result;
			Result.ResultType = EAOCombatResultType::PerfectDodge;
			Result.bHitInvulnerability = true;
			Result.Instigator = SourceAvatarActor;
			Result.Target = TargetAvatarActor;
			Result.EffectCauser = EffectCauserActor;
			Result.AttackTag = AttackedInfo.AttackTag;
			Result.WeaponTag = AttackedInfo.WeaponTag;
			Result.SkillTag = AttackedInfo.SkillTag;
			Result.DamageTypeTags = AttackedInfo.DamageTypeTags;
			Result.HitResult = AttackedInfo.HitResult;
			UE_LOG(LogAegisOdysseyCombatTrace, Log, TEXT("[CombatTrace][Manager] Result=PerfectDodge Source=%s Target=%s"),
				*GetNameSafe(SourceAvatarActor), *GetNameSafe(TargetAvatarActor));
			BroadcastCombatResult(Result);
		}
		return;
	}

	// A query against the vacated position alone must never turn into damage.
	if (bRollOriginOnly)
	{
		return;
	}
	if (bHitInvulnerability)
	{
		UE_LOG(LogAegisOdysseyCombatTrace, Warning, TEXT("[CombatTrace][Manager] Result=Invulnerable Target=%s"), *GetNameSafe(TargetAvatarActor));
		// 鏃犳晫鍛戒腑鍦ㄥ綋鍓嶆柟妗堥噷鐩存帴瑙嗕负鈥滄病鏈夎繘鍏ユ寮忓彈鍑婚摼鈥濄€?
		// 杩欓噷浠嶇劧骞挎挱缁熶竴缁撴灉锛屼繚璇?UI / 璋冭瘯灞傜煡閬撹繖娆″懡涓濡備綍瑙ｉ噴銆?
		FAOCombatResultMessage ResultMessage;
		ResultMessage.ResultType = EAOCombatResultType::Invulnerable;
		ResultMessage.FloatingTextType = EAOCombatFloatingTextType::None;
		ResultMessage.bShouldDisplayFloatingText = false;
		ResultMessage.bHitInvulnerability = true;
		ResultMessage.Instigator = SourceAvatarActor;
		ResultMessage.Target = TargetAvatarActor;
		ResultMessage.EffectCauser = AttackedInfo.EffectCauser.IsValid() ? AttackedInfo.EffectCauser.Get() : SourceAvatarActor;
		ResultMessage.AttackTag = AttackedInfo.AttackTag;
		ResultMessage.SkillTag = AttackedInfo.SkillTag;
		ResultMessage.WeaponTag = AttackedInfo.WeaponTag;
		ResultMessage.DamageTypeTags = AttackedInfo.DamageTypeTags;
		ResultMessage.HitResult = AttackedInfo.HitResult;
		BroadcastCombatResult(ResultMessage);
		return;
	}

	if (bHasParryWindow && bWithinParryAngle)
	{
		// 弹反在伤害效果发出之前结算。只扣双方现有资源，避免余额不足时透支到下次恢复。
		const float ParryCost = FMath::Max(DefenseConfig.ParryVigorCost, 0.0f);
		const float DefenderVigorSpent = UAOCombatAttributeSet::SpendAvailable(*TargetASC, UAOCombatAttributeSet::GetVigorAttribute(), ParryCost);
		const float AttackerVigorSpent = UAOCombatAttributeSet::SpendAvailable(*SourceASC, UAOCombatAttributeSet::GetVigorAttribute(),
			ParryCost + FMath::Max(DefenseConfig.ParryAttackerExtraVigorCost, 0.0f));
		const FGameplayAttribute Stamina = UAOCombatAttributeSet::GetStaminaAttribute();
		const float AttackerStaminaSpent = UAOCombatAttributeSet::SpendAvailable(*SourceASC, Stamina, DefenseConfig.ParryAttackerStaminaDamage);
		UE_LOG(LogAegisOdysseyCombatTrace, Log,
			TEXT("[CombatTrace][Manager] Result=Parry Target=%s DefenderVigorSpent=%.2f AttackerVigorSpent=%.2f AttackerStaminaSpent=%.2f"),
			*GetNameSafe(TargetAvatarActor), DefenderVigorSpent, AttackerVigorSpent, AttackerStaminaSpent);
		SendCombatEvent(
			TargetAvatarActor,
			AOCombatEventTags::GameplayEvent_Combat_Block_ParrySuccess,
			SourceAvatarActor,
			TargetAvatarActor,
			EffectCauserActor,
			DefenderVigorSpent);

		bool bAttackerBrokenByParry = false;
		if (UAOCharacterCombatManagerComponent* SourceCombatManager = SourceAvatarActor->FindComponentByClass<UAOCharacterCombatManagerComponent>())
		{
			// 直接扣属性不会触发伤害效果的回调。本击打空韧性时交给既有破韧与恢复流程。
			if (AttackerStaminaSpent > 0.0f && SourceASC->GetNumericAttribute(Stamina) <= 0.0f)
			{
				SourceCombatManager->HandleBrokenState(TargetAvatarActor, TargetAvatarActor, SourceObject);
			}
			else
			{
				SourceCombatManager->HandleParriedReaction(AttackerStaminaSpent);
			}
			bAttackerBrokenByParry = SourceASC->HasMatchingGameplayTag(AOStateTags::State_Combat_Broken);
		}
		else
		{
			InterruptCombatActions(SourceASC);
		}

		FAOCombatResultMessage ResultMessage;
		ResultMessage.ResultType = EAOCombatResultType::Parry;
		ResultMessage.FloatingTextType = EAOCombatFloatingTextType::Parry;
		ResultMessage.bShouldDisplayFloatingText = true;
		ResultMessage.bWasParried = true;
		ResultMessage.bTargetBroken = bAttackerBrokenByParry;
		ResultMessage.Instigator = TargetAvatarActor;
		ResultMessage.Target = SourceAvatarActor;
		ResultMessage.EffectCauser = AttackedInfo.EffectCauser.IsValid() ? AttackedInfo.EffectCauser.Get() : SourceAvatarActor;
		ResultMessage.CueTag = AOCombatCueTags::GameplayCue_Combat_Parry;
		ResultMessage.AttackTag = AttackedInfo.AttackTag;
		ResultMessage.SkillTag = AttackedInfo.SkillTag;
		ResultMessage.WeaponTag = AttackedInfo.WeaponTag;
		ResultMessage.DamageTypeTags = AttackedInfo.DamageTypeTags;
		ResultMessage.StaminaDamage = AttackerStaminaSpent;
		ResultMessage.VigorCost = DefenderVigorSpent;
		ResultMessage.HitResult = AttackedInfo.HitResult;
		BroadcastCombatResult(ResultMessage);
		const FGameplayEffectContextHandle CueEffectContext = BuildCombatCueEffectContext(
			TargetAvatarActor,
			ResultMessage.EffectCauser,
			const_cast<UObject*>(SourceObject),
			&AttackedInfo.HitResult,
			ResultMessage.AttackTag,
			ResultMessage.SkillTag,
			ResultMessage.WeaponTag,
			ResultMessage.DamageTypeTags,
			false,
			false,
			true,
			false,
			bAttackerBrokenByParry);
		ExecuteCombatCue(
			SourceASC,
			ResultMessage.CueTag,
			&CueEffectContext,
			&AttackedInfo.HitResult,
			TargetAvatarActor,
			ResultMessage.EffectCauser,
			const_cast<UObject*>(SourceObject),
			ResultMessage.StaminaDamage);

		return;
	}

	if (bWasBlocked)
	{
		// 能力仍能区分动画窗口与持续举防；两者都让这次接触进入下方的减伤命中链。
		SendCombatEvent(TargetAvatarActor,
			bHasBlockWindow ? AOCombatEventTags::GameplayEvent_Combat_Block_FullBlockSuccess : AOCombatEventTags::GameplayEvent_Combat_Block_PartialBlockSuccess,
			SourceAvatarActor, TargetAvatarActor, EffectCauserActor,
			bHasBlockWindow ? DefenseConfig.FullBlockVigorCost : DefenseConfig.PartialBlockVigorCost);
	}

	FGameplayEffectContextHandle ContextHandle = SourceASC->MakeEffectContext();
	ContextHandle.AddInstigator(
		SourceAvatarActor,
		AttackedInfo.EffectCauser.IsValid() ? AttackedInfo.EffectCauser.Get() : SourceAvatarActor);

	// SourceObject / HitResult 閮藉湪杩欓噷鍥炲～杩涚粺涓€涓婁笅鏂囷紝
	// 淇濊瘉鍚庣画 AttributeSet銆丆ue銆乁I 閮借兘鍩轰簬鍚屼竴浠界粨绠椾笂涓嬫枃宸ヤ綔銆?
	if (AttackedInfo.SourceObject.IsValid())
	{
		ContextHandle.AddSourceObject(AttackedInfo.SourceObject.Get());
	}
	else
	{
		ContextHandle.AddSourceObject(SourceASC);
	}

	if (AttackedInfo.HitResult.bBlockingHit || AttackedInfo.HitResult.GetActor() != nullptr)
	{
		ContextHandle.AddHitResult(AttackedInfo.HitResult, true);
	}

	if (FAOGameplayEffectContext* AOContext = static_cast<FAOGameplayEffectContext*>(ContextHandle.Get()))
	{
		// 杩欓噷寮€濮嬶紝鎶婂凡缁忚В閲婂畬鎴愮殑闃插尽鐪熺浉鍐欏洖缁熶竴涓婁笅鏂囥€?
		// 鍚庣画 ExecCal銆丄ttributeSet銆乁I銆丆ue 閮藉彧璇昏繖浜涘瓧娈碉紝涓嶅啀鑷繁閲嶅垽銆?
		UAOAttackEffectProfile* AttackEffectProfile = nullptr;
		if (const UAOAttackEffectProfile* ResolvedAttackEffectProfile =
			FAOAttackEffectProfileRuntime::ResolveProfileFromSourceObject(AttackedInfo.SourceObject.Get()))
		{
			AttackEffectProfile = const_cast<UAOAttackEffectProfile*>(ResolvedAttackEffectProfile);
		}
		else if (const UAOAttackEffectProfile* FallbackAttackEffectProfile =
			FAOAttackEffectProfileRuntime::ResolveProfileFromActor(SourceAvatarActor))
		{
			AttackEffectProfile = const_cast<UAOAttackEffectProfile*>(FallbackAttackEffectProfile);
		}

		AOContext->SetAttackTag(AttackedInfo.AttackTag);
		AOContext->SetSkillTag(AttackedInfo.SkillTag);
		AOContext->SetWeaponTag(AttackedInfo.WeaponTag);
		AOContext->SetDamageTypeTags(AttackedInfo.DamageTypeTags);
		AOContext->SetAttackEffectProfile(AttackEffectProfile);
		AOContext->SetWasBlocked(bWasBlocked);
		AOContext->SetHitInvulnerability(bHitInvulnerability);
	}

	float DirectHealthLoss = 0.0f;
	for (const TSubclassOf<UGameplayEffect>& EffectClass : AttackedInfo.MetaGameplayEffects)
	{
		// CombatManager 涓嶇洿鎺ュ湪杩欓噷鏀圭敓鍛藉€硷紝
		// 鑰屾槸鎶婂凡缁忚В閲婂ソ鐨勬垬鏂楃湡鐩稿啓鍏?GE 涓婁笅鏂囷紝鍐嶈鍚庣画浼ゅ閾炬甯歌惤鍒?AttributeSet銆?
		FGameplayEffectSpecHandle SpecHandle = SourceASC->MakeOutgoingSpec(EffectClass, 1.0f, ContextHandle);
		if (SpecHandle.IsValid())
		{
			UE_LOG(
				LogAegisOdysseyCombatTrace,
				Warning,
				TEXT("[CombatTrace][Manager] Apply meta effect. Source=%s Target=%s Effect=%s bWasBlocked=%s"),
				*GetNameSafe(SourceAvatarActor),
				*GetNameSafe(TargetAvatarActor),
				*GetNameSafe(EffectClass.Get()),
				bWasBlocked ? TEXT("true") : TEXT("false"));
			// 周期效果即使施加时立即跳伤，也只是这次接触附带的状态。读取即时效果前后的实际生命值，避免把它或溢出伤害算成重创。
			const bool bInstant = SpecHandle.Data->Def->DurationPolicy == EGameplayEffectDurationType::Instant;
			const float Before = bInstant ? TargetASC->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()) : 0.0f;
			SourceASC->ApplyGameplayEffectSpecToTarget(*SpecHandle.Data.Get(), TargetASC);
			if (bInstant)
			{
				DirectHealthLoss += FMath::Max(0.0f, Before - TargetASC->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()));
			}
		}
	}
	// 同一接触可附带多种效果。格挡反馈只播一次，以本次直接命中实际损失的生命为强度。
	if (bWasBlocked)
	{
		ExecuteCombatCue(TargetASC, AOCombatCueTags::GameplayCue_Combat_Block, &ContextHandle,
			&AttackedInfo.HitResult, SourceAvatarActor, EffectCauserActor, const_cast<UObject*>(SourceObject), DirectHealthLoss);
	}
	if (auto* Messages = UAOCombatMessageSubsystem::Get(this))
	{
		Messages->OnAttackImpact.Broadcast(SourceAvatarActor, TargetAvatarActor, DirectHealthLoss, bWasBlocked);
	}
}

// 权威端先按实际受击强度与当前反应判定是否接收；清理旧反应并打断旧能力后，取得受击来源的锁。
// 向共享 GA 传入方向与等级，找不到可激活能力时立即退还该来源，破韧等其他来源不受影响。
void UAOCharacterCombatManagerComponent::HandleConfirmedHitReact(const FAOGameplayEffectContext& EffectContext, const float FinalDamage)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || bIsParriedReacting)
	{
		return;
	}

	AAOCharacter* OwnerCharacter = Cast<AAOCharacter>(GetOwner());
	if (OwnerCharacter == nullptr)
	{
		return;
	}

	UAbilitySystemComponent* TargetASC = OwnerCharacter->GetAbilitySystemComponent();
	if (TargetASC == nullptr)
	{
		return;
	}

	const EAOHitReactLevel NewLevel = ResolveHitReactLevel(TargetASC, EffectContext.GetResolvedHitReactStrength());
	if (NewLevel == EAOHitReactLevel::Ignore)
	{
		return;
	}

	if (ShouldRejectHitReactLevel(TargetASC, NewLevel))
	{
		return;
	}

	const FGameplayTag StateTag = ResolveHitReactStateTag(NewLevel);
	if (!StateTag.IsValid())
	{
		return;
	}

	EndHitReactState();
	InterruptCombatActions(TargetASC);
	ApplyHitReactState(StateTag, true);
	SetOwnerControlLocked(AOCharacterCombatManagerComponentPrivate::HitReactSourceId, true);

	FGameplayEventData Payload;
	Payload.EventTag = AOCombatEventTags::GameplayEvent_Combat_HitReact_Activate;
	Payload.Instigator = EffectContext.GetOriginalInstigator();
	Payload.Target = OwnerCharacter;
	Payload.OptionalObject = EffectContext.GetSourceObject();
	Payload.EventMagnitude = FinalDamage;

	FHitReactTargetData* HitReactData = new FHitReactTargetData();
	HitReactData->StateTag = StateTag;
	HitReactData->SourceDirection = ResolveHitReactSourceDirection(EffectContext);

	FGameplayAbilityTargetDataHandle TargetDataHandle;
	TargetDataHandle.Data.Add(TSharedPtr<FGameplayAbilityTargetData>(HitReactData));
	Payload.TargetData = TargetDataHandle;

	if (TargetASC->HandleGameplayEvent(Payload.EventTag, &Payload) == 0)
	{
		EndHitReactState();
	}
}

// 破韧期间不接收被弹反反应；先清掉旧反应和旧能力，避免旧 GA 的结束回调撤销新反应。
// 随后登记标签及移动锁并触发共享 GA；能力未接收时回收自己的状态，不能留下无执行者的锁。
// 先释放先前的反应，再打断攻击并上锁；将实际韧性损失转给反应能力，无法播放时立即解锁。
void UAOCharacterCombatManagerComponent::HandleParriedReaction(float StaminaSpent)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority() || bIsBroken)
	{
		return;
	}


	EndParriedReaction();
	AAOCharacter* OwnerCharacter = Cast<AAOCharacter>(GetOwner());
	UAbilitySystemComponent* AbilitySystemComponent = OwnerCharacter ? OwnerCharacter->GetAbilitySystemComponent() : nullptr;
	if (!AbilitySystemComponent)
	{
		return;
	}
	InterruptCombatActions(AbilitySystemComponent);
	bIsParriedReacting = true;
	ApplyPersistentControlState(
		AOCharacterCombatManagerComponentPrivate::ParriedSourceId,
		AOCharacterCombatManagerComponentPrivate::MakeControlLockTags(AOStateTags::State_Combat_Parried),
		true);
	SetOwnerControlLocked(AOCharacterCombatManagerComponentPrivate::ParriedSourceId, true);

	if (OwnerCharacter)
	{
		FGameplayEventData Payload;
		Payload.EventTag = AOCombatEventTags::GameplayEvent_Combat_ParriedReact_Activate;
		Payload.Instigator = OwnerCharacter;
		Payload.Target = OwnerCharacter;
		Payload.EventMagnitude = StaminaSpent;
		if (AbilitySystemComponent->HandleGameplayEvent(Payload.EventTag, &Payload) == 0)
		{
			EndParriedReaction();
		}
	}
}

// 权威端刷新破韧恢复时间并结束被弹反状态；广播破韧结果、取得来源锁后再打断其他能力。
// 重入只刷新同一来源和定时器，不增加控制器计数；角色有效时同步广播战斗表现。
void UAOCharacterCombatManagerComponent::HandleBrokenState(
	AActor* InstigatorActor,
	AActor* EffectCauserActor,
	const UObject* SourceObject)
{
	if (GetOwner() == nullptr || !GetOwner()->HasAuthority())
	{
		return;
	}

	if (UWorld* World = GetWorld())
	{
		World->GetTimerManager().ClearTimer(BrokenStateTimerHandle);
	}

	EndParriedReaction();
	bIsBroken = true;

	// 破韧的状态消息先于能力打断发出，让监听方看到的是正式战斗结果。
	FAOCombatResultMessage ResultMessage;
	ResultMessage.ResultType = EAOCombatResultType::Broken;
	ResultMessage.FloatingTextType = EAOCombatFloatingTextType::Broken;
	ResultMessage.bShouldDisplayFloatingText = true;
	ResultMessage.bTargetBroken = true;
	ResultMessage.Instigator = InstigatorActor;
	ResultMessage.Target = Cast<AActor>(GetOwner());
	ResultMessage.EffectCauser = EffectCauserActor != nullptr ? EffectCauserActor : InstigatorActor;
	ResultMessage.CueTag = AOCombatCueTags::GameplayCue_Combat_Broken;
	BroadcastCombatResult(ResultMessage);

	ApplyPersistentControlState(
		AOCharacterCombatManagerComponentPrivate::BrokenSourceId,
		AOCharacterCombatManagerComponentPrivate::MakeControlLockTags(AOStateTags::State_Combat_Broken),
		true);
	SetOwnerControlLocked(AOCharacterCombatManagerComponentPrivate::BrokenSourceId, true);

	if (UAbilitySystemComponent* AbilitySystemComponent = Cast<AAOCharacter>(GetOwner()) != nullptr
		? Cast<AAOCharacter>(GetOwner())->GetAbilitySystemComponent()
		: nullptr)
	{
		InterruptCombatActions(AbilitySystemComponent);
	}

	if (UWorld* World = GetWorld())
	{
		// 破韧到期统一清理来源并补满韧性；重复破韧刷新同一个定时器。
		World->GetTimerManager().SetTimer(
			BrokenStateTimerHandle,
			this,
			&ThisClass::EndBrokenState,
			DefenseConfig.BrokenDurationSeconds,
			false);
	}

	if (AAOCharacter* OwnerCharacter = Cast<AAOCharacter>(GetOwner()))
	{
		if (UAbilitySystemComponent* AbilitySystemComponent = OwnerCharacter->GetAbilitySystemComponent())
		{
			const FGameplayEffectContextHandle CueEffectContext = BuildCombatCueEffectContext(
				InstigatorActor != nullptr ? InstigatorActor : Cast<AActor>(OwnerCharacter),
				EffectCauserActor != nullptr ? EffectCauserActor : Cast<AActor>(OwnerCharacter),
				const_cast<UObject*>(SourceObject != nullptr ? SourceObject : static_cast<const UObject*>(OwnerCharacter)),
				nullptr,
				ResultMessage.AttackTag,
				ResultMessage.SkillTag,
				ResultMessage.WeaponTag,
				ResultMessage.DamageTypeTags,
				false,
				false,
				false,
				false,
				true);
			ExecuteCombatCue(
				AbilitySystemComponent,
				AOCombatCueTags::GameplayCue_Combat_Broken,
				&CueEffectContext,
				nullptr,
				InstigatorActor != nullptr ? InstigatorActor : Cast<AActor>(OwnerCharacter),
				EffectCauserActor != nullptr ? EffectCauserActor : Cast<AActor>(OwnerCharacter),
				const_cast<UObject*>(SourceObject != nullptr ? SourceObject : static_cast<const UObject*>(OwnerCharacter)),
				0.0f);
		}
	}
}

// 没有被弹反反应时不改变任何状态；否则清掉自己的标签与锁，其他来源由各自结束路径负责。
void UAOCharacterCombatManagerComponent::EndParriedReaction()
{
	if (!bIsParriedReacting)
	{
		return;
	}

	bIsParriedReacting = false;
	ApplyPersistentControlState(
		AOCharacterCombatManagerComponentPrivate::ParriedSourceId,
		FGameplayTagContainer(),
		false);

	SetOwnerControlLocked(AOCharacterCombatManagerComponentPrivate::ParriedSourceId, false);
}

// 定时器只收尾仍在运行的破韧：移除破韧标签及其锁，再通过属性效果补回韧性；受击锁仍独立保留。
void UAOCharacterCombatManagerComponent::EndBrokenState()
{
	if (!bIsBroken)
	{
		return;
	}

	bIsBroken = false;
	ApplyPersistentControlState(
		AOCharacterCombatManagerComponentPrivate::BrokenSourceId,
		FGameplayTagContainer(),
		false);
	SetOwnerControlLocked(AOCharacterCombatManagerComponentPrivate::BrokenSourceId, false);

	if (const AAOCharacter* OwnerCharacter = Cast<AAOCharacter>(GetOwner()))
	{
		if (UAbilitySystemComponent* AbilitySystemComponent = OwnerCharacter->GetAbilitySystemComponent())
		{
			const float CurrentStamina = AbilitySystemComponent->GetNumericAttribute(UAOCombatAttributeSet::GetStaminaAttribute());
			const float MaxStamina = AbilitySystemComponent->GetNumericAttribute(UAOCombatAttributeSet::GetMaxStaminaAttribute());
			const float MissingStamina = MaxStamina - CurrentStamina;
			if (!FMath::IsNearlyZero(MissingStamina))
			{
				AbilitySystemComponent->ApplyModToAttribute(UAOCombatAttributeSet::GetStaminaAttribute(), EGameplayModOp::Additive, MissingStamina);
			}
		}
	}
}

// 清理本次受击的标签和来源锁；重复结束是幂等操作，不向控制器重复归还或侵占别人的计数。
void UAOCharacterCombatManagerComponent::EndHitReactState()
{
	ApplyHitReactState(FGameplayTag(), false);
	ReleaseHitReactMoveLock();
}

// 动画只放开受击来源的移动限制，受击标签继续由能力的结束路径管理。
void UAOCharacterCombatManagerComponent::ReleaseHitReactMoveLock()
{
	SetOwnerControlLocked(AOCharacterCombatManagerComponentPrivate::HitReactSourceId, false);
}

// 动画只放开被弹反来源的移动限制，不提前结束反应或解除仍存在的破韧锁。
void UAOCharacterCombatManagerComponent::ReleaseParriedMoveLock()
{
	SetOwnerControlLocked(AOCharacterCombatManagerComponentPrivate::ParriedSourceId, false);
}

// 已配置的吸附通知仍负责选择目标。将修正点放在武器区间内，贴脸时停在原地，不往目标胶囊中心挤。
bool UAOCharacterCombatManagerComponent::BeginCombatMagnetWindow(const FAOCombatMagnetWindowConfig& WindowConfig)
{
	if (WindowConfig.WarpTargetName.IsNone())
	{
		return false;
	}

	const AAOCharacter* OwnerCharacter = Cast<AAOCharacter>(GetOwner());
	if (OwnerCharacter == nullptr)
	{
		return false;
	}

	UMotionWarpingComponent* MotionWarpingComponent = OwnerCharacter->GetMotionWarpingComponent();
	if (MotionWarpingComponent == nullptr)
	{
		return false;
	}

	const FVector SearchForward = ResolveCombatMagnetSearchForward(*OwnerCharacter);
	AActor* SelectedTarget = FindBestCombatMagnetTarget(*OwnerCharacter, WindowConfig, SearchForward);

	if (WindowConfig.bDrawDebug)
	{
		DrawCombatMagnetDebug(*OwnerCharacter, WindowConfig, SearchForward, SelectedTarget);
	}

	const FVector2D Band = SelectedTarget ? FAOMeleeWeaponTrace::GetAttackDistanceBand(*OwnerCharacter, *SelectedTarget) : FVector2D::ZeroVector;
	if (Band.Y <= 0.0)
	{
		MotionWarpingComponent->RemoveWarpTarget(WindowConfig.WarpTargetName);
		return false;
	}

	const FVector Origin = OwnerCharacter->GetActorLocation();
	const FVector Offset = SelectedTarget->GetActorLocation() - Origin;
	const double Advance = FMath::Max(0.0, Offset.Size2D() - (Band.X + Band.Y) * 0.5);
	MotionWarpingComponent->AddOrUpdateWarpTargetFromLocationAndRotation(WindowConfig.WarpTargetName,
		Origin + Offset.GetSafeNormal2D() * Advance, Offset.GetSafeNormal2D().Rotation());
	return true;
}

float UAOCharacterCombatManagerComponent::ResolveLightAttackApproach(
	const UAnimMontage& Montage, float StartTime, FName StartSection, FRotator& InOutFacing) const
{
	// 只调整站在地面上、拥有根运动的攻击。已有美术修正窗口自行控制位移，保留其编排。
	const AAOCharacter* Character = Cast<AAOCharacter>(GetOwner());
	if (!Character || !Character->GetCharacterMovement()->IsMovingOnGround() || !Montage.HasRootMotion())
	{
		return 1.0f;
	}
	TArray<FMotionWarpingWindowData> AuthoredWindows;
	UMotionWarpingUtilities::GetMotionWarpingWindowsFromAnimation(&Montage, AuthoredWindows);
	if (!AuthoredWindows.IsEmpty())
	{
		return 1.0f;
	}
	float SectionEnd = Montage.GetPlayLength();
	const int32 Section = StartSection.IsNone() ? Montage.GetSectionIndexFromPosition(StartTime) : Montage.GetSectionIndex(StartSection);
	if (Section != INDEX_NONE)
	{
		float SectionStart = 0.0f;
		Montage.GetSectionStartAndEndTime(Section, SectionStart, SectionEnd);
		StartTime = StartSection.IsNone() ? FMath::Max(StartTime, SectionStart) : SectionStart;
	}
	if (SectionEnd <= StartTime)
	{
		return 1.0f;
	}

	// 本段动画的水平净位移决定辅助预算。目标超出范围、被遮挡或没有有效武器时保留自由挥击。
	const double Travel = Montage.ExtractRootMotionFromTrackRange(StartTime, SectionEnd, FAnimExtractContext(StartTime, true)).GetTranslation().Size2D();
	const FVector2D ReferenceBand = FAOMeleeWeaponTrace::GetAttackDistanceBand(*Character, *Character);
	if (ReferenceBand.Y <= 0.0 || Travel <= UE_KINDA_SMALL_NUMBER)
	{
		return 1.0f;
	}
	FAOCombatMagnetWindowConfig Query;
	Query.SearchRadius = ReferenceBand.Y + Travel;
	const AActor* Target = FindBestCombatMagnetTarget(*Character, Query, InOutFacing.Vector());
	if (!Target)
	{
		return 1.0f;
	}
	const FVector Origin = Character->GetActorLocation();
	const FVector Offset = Target->GetActorLocation() - Origin;
	const FVector Direction = Offset.GetSafeNormal2D();
	const FVector2D Band = FAOMeleeWeaponTrace::GetAttackDistanceBand(*Character, *Target);
	if (Band.Y <= 0.0 || Offset.Size() > Band.Y + Travel)
	{
		return 1.0f;
	}

	// 起手锁定本刀的朝向和位移比例。GAS 的蒙太奇任务把比例应用到整段根运动，收招时自动恢复。
	const double Advance = FMath::Clamp(Offset.Size2D() - (Band.X + Band.Y) * 0.5, 0.0, Travel);
	InOutFacing = Direction.Rotation();
	UE_LOG(LogAegisOdysseyCombatTrace, Log, TEXT("[MeleeSpacing] %s -> %s Montage=%s Distance=%.1f Band=%.1f..%.1f Forward=%.1f/%.1f"),
		*GetNameSafe(Character), *GetNameSafe(Target), *Montage.GetName(), Offset.Size(), Band.X, Band.Y, Advance, Travel);
	return Advance / Travel;
}

void UAOCharacterCombatManagerComponent::EndCombatMagnetWindow(const FName WarpTargetName)
{
	if (WarpTargetName.IsNone())
	{
		return;
	}

	const AAOCharacter* OwnerCharacter = Cast<AAOCharacter>(GetOwner());
	if (OwnerCharacter == nullptr)
	{
		return;
	}

	if (UMotionWarpingComponent* MotionWarpingComponent = OwnerCharacter->GetMotionWarpingComponent())
	{
		MotionWarpingComponent->RemoveWarpTarget(WarpTargetName);
	}
}

void UAOCharacterCombatManagerComponent::BroadcastCombatResult(const FAOCombatResultMessage& Message) const
{
	// CombatManager 鍙礋璐ｅ湪缁熶竴缁撶畻鍑哄彛骞挎挱缁撴灉銆?
	// 璋佹潵鏄剧ず銆佽皝鏉ユ挱鍔ㄧ敾銆佽皝鏉ヨ烦瀛楋紝閮藉簲鍦ㄨ闃呬晶瑙ｅ喅銆?
	if (UAOCombatMessageSubsystem* CombatMessageSubsystem = UAOCombatMessageSubsystem::Get(this))
	{
		CombatMessageSubsystem->BroadcastCombatResult(Message);
	}
}

void UAOCharacterCombatManagerComponent::ExecuteCombatCue(
	UAbilitySystemComponent* AbilitySystemComponent,
	const FGameplayTag& CueTag,
	const FGameplayEffectContextHandle* EffectContextHandle,
	const FHitResult* HitResult,
	AActor* InstigatorActor,
	AActor* EffectCauserActor,
	UObject* SourceObject,
	float RawMagnitude) const
{
	if (AbilitySystemComponent == nullptr || !CueTag.IsValid())
	{
		return;
	}

	// GameplayCue 鍦ㄨ繖閲屾槸绾〃鐜板叆鍙ｃ€?
	// 瀹冩秷璐瑰凡缁忕‘瀹氱殑鎴樻枟缁撴灉锛屼笉鍙備笌浠讳綍鍛戒腑/鏍兼尅/寮瑰弽鐪熺浉鍒ゆ柇銆?
	FGameplayCueParameters CueParameters;
	if (EffectContextHandle != nullptr)
	{
		CueParameters.EffectContext = *EffectContextHandle;
	}

	CueParameters.RawMagnitude = RawMagnitude;
	CueParameters.Instigator = InstigatorActor;
	CueParameters.EffectCauser = EffectCauserActor;
	CueParameters.SourceObject = SourceObject;

	if (HitResult != nullptr && HitResult->bBlockingHit)
	{
		CueParameters.Location = HitResult->ImpactPoint;
		CueParameters.Normal = HitResult->ImpactNormal.GetSafeNormal();
		CueParameters.PhysicalMaterial = HitResult->PhysMaterial.Get();
	}
	else if (AActor* AvatarActor = AbilitySystemComponent->GetAvatarActor())
	{
		CueParameters.Location = AvatarActor->GetActorLocation();
	}

	AbilitySystemComponent->ExecuteGameplayCue(CueTag, CueParameters);
}

FGameplayEffectContextHandle UAOCharacterCombatManagerComponent::BuildCombatCueEffectContext(
	AActor* InstigatorActor,
	AActor* EffectCauserActor,
	UObject* SourceObject,
	const FHitResult* HitResult,
	const FGameplayTag& AttackTag,
	const FGameplayTag& SkillTag,
	const FGameplayTag& WeaponTag,
	const FGameplayTagContainer& DamageTypeTags,
	const bool bIsCritical,
	const bool bWasBlocked,
	const bool bWasParried,
	const bool bHitInvulnerability,
	const bool bTargetBroken) const
{
	FGameplayEffectContextHandle ContextHandle = FGameplayEffectContextHandle(new FAOGameplayEffectContext());
	ContextHandle.AddInstigator(InstigatorActor, EffectCauserActor);
	if (SourceObject != nullptr)
	{
		ContextHandle.AddSourceObject(SourceObject);
	}

	if (HitResult != nullptr && (HitResult->bBlockingHit || HitResult->GetActor() != nullptr))
	{
		ContextHandle.AddHitResult(*HitResult, true);
	}

	if (FAOGameplayEffectContext* CombatContext = static_cast<FAOGameplayEffectContext*>(ContextHandle.Get()))
	{
		CombatContext->SetAttackTag(AttackTag);
		CombatContext->SetSkillTag(SkillTag);
		CombatContext->SetWeaponTag(WeaponTag);
		CombatContext->SetDamageTypeTags(DamageTypeTags);
		CombatContext->SetIsCritical(bIsCritical);
		CombatContext->SetWasBlocked(bWasBlocked);
		CombatContext->SetWasParried(bWasParried);
		CombatContext->SetHitInvulnerability(bHitInvulnerability);
		CombatContext->SetTargetBroken(bTargetBroken);
	}

	return ContextHandle;
}

bool UAOCharacterCombatManagerComponent::IsWithinDefenseAngle(
	const FVector& DefenderForward,
	const FVector& IncomingDirection,
	float HalfAngleDegrees) const
{
	const float CosThreshold = FMath::Cos(FMath::DegreesToRadians(FMath::Clamp(HalfAngleDegrees, 0.0f, 180.0f)));
	return FVector::DotProduct(DefenderForward.GetSafeNormal2D(), IncomingDirection.GetSafeNormal2D()) >= CosThreshold;
}

// 起手辅助使用控制器的敌我关系，同一 Pawn 蓝图切换控制器后仍能被正确识别。没有 AI 控制器时兼容原生敌人类。
bool UAOCharacterCombatManagerComponent::IsCombatMagnetOpponent(const AActor* SourceActor, const AActor* TargetActor)
{
	if (SourceActor == nullptr || TargetActor == nullptr || SourceActor == TargetActor)
	{
		return false;
	}

	const APawn* SourcePawn = Cast<APawn>(SourceActor);
	const APawn* TargetPawn = Cast<APawn>(TargetActor);
	const auto* SourceBot = SourcePawn ? Cast<AAOAIPlayerBotController>(SourcePawn->GetController()) : nullptr;
	const auto* TargetBot = TargetPawn ? Cast<AAOAIPlayerBotController>(TargetPawn->GetController()) : nullptr;
	if (SourceBot || TargetBot)
	{
		return SourceBot ? SourceBot->GetTeamAttitudeTowards(*TargetActor) == ETeamAttitude::Hostile
			: TargetBot->GetTeamAttitudeTowards(*SourceActor) == ETeamAttitude::Hostile;
	}

	const bool bSourceIsEnemy = SourceActor->IsA<AAOEnemy>();
	const bool bTargetIsEnemy = TargetActor->IsA<AAOEnemy>();

	// 褰撳墠榛樿瑙勫垯鍙厑璁糕€滅帺瀹舵墦鏁屼汉 / 鏁屼汉鎵撶帺瀹垛€濄€?
	// 杩欓噷灏辨槸鏈潵鎵╂垚瀹屾暣鏁屾垜/闃佃惀/鍙嬩激绯荤粺鐨勭粺涓€鏈€缁堝垽瀹氱偣銆?
	return bSourceIsEnemy != bTargetIsEnemy;
}

void UAOCharacterCombatManagerComponent::InterruptCombatActions(UAbilitySystemComponent* AbilitySystemComponent)
{
	// 先清预输入，防止中断通知开启下一段动作，再由 GAS 结束可中断能力并清掉剩余按键请求。
	if (AbilitySystemComponent == nullptr)
	{
		return;
	}

	const FGameplayTagContainer ActionTags(AOGameplayTags::Ability_Behavior_InterruptibleByCombat);
	if (UAOInputBufferComponent* InputBuffer = UAOInputBufferComponent::FindOInputBufferComponent(AbilitySystemComponent->GetAvatarActor()))
	{
		InputBuffer->ClearBufferedInput();
	}
	AbilitySystemComponent->CancelAbilities(&ActionTags);

	if (UAOAbilitySystem* AOAbilitySystem = Cast<UAOAbilitySystem>(AbilitySystemComponent))
	{
		AOAbilitySystem->ClearAbilityInput();
	}
}

// 同一来源重复取得或释放都不改变输入计数。集合从空变为非空时保存模式并取得一次控制权。
// 最后一个来源退出时向原控制器归还一次；存活且移动仍为 MOVE_None 时才恢复原模式，当前已切到其他模式时不覆盖。
void UAOCharacterCombatManagerComponent::SetOwnerControlLocked(FName SourceId, bool bLocked)
{
	AAOCharacter* OwnerCharacter = Cast<AAOCharacter>(GetOwner());
	if (!OwnerCharacter || SourceId.IsNone())
	{
		return;
	}
	if (bLocked)
	{
		const bool bAlreadyLocked = !ControlLockSources.IsEmpty();
		ControlLockSources.Add(SourceId);
		if (bAlreadyLocked)
		{
			return;
		}
		ControlLockedController = OwnerCharacter->GetController();
		if (AController* Controller = ControlLockedController.Get())
		{
			Controller->SetIgnoreMoveInput(true);
		}
		if (UCharacterMovementComponent* Movement = OwnerCharacter->GetCharacterMovement())
		{
			MovementModeBeforeControlLock = Movement->MovementMode;
			CustomMovementModeBeforeControlLock = Movement->CustomMovementMode;
			Movement->StopMovementImmediately();
			Movement->DisableMovement();
		}
		return;
	}
	if (ControlLockSources.Remove(SourceId) == 0 || !ControlLockSources.IsEmpty())
	{
		return;
	}
	if (AController* Controller = ControlLockedController.Get())
	{
		Controller->SetIgnoreMoveInput(false);
	}
	ControlLockedController.Reset();
	const UAbilitySystemComponent* ASC = OwnerCharacter->GetAbilitySystemComponent();
	const UAOHealthAttributeSet* Health = ASC ? ASC->GetSet<UAOHealthAttributeSet>() : nullptr;
	if (UCharacterMovementComponent* Movement = OwnerCharacter->GetCharacterMovement();
		Movement && Movement->MovementMode == MOVE_None && (!Health || Health->GetHealth() > 0.0f))
	{
		Movement->SetMovementMode(MovementModeBeforeControlLock, CustomMovementModeBeforeControlLock);
	}
}

void UAOCharacterCombatManagerComponent::ApplyPersistentControlState(
	FName SourceId,
	const FGameplayTagContainer& Tags,
	bool bApply) const
{
	AAOCharacter* OwnerCharacter = Cast<AAOCharacter>(GetOwner());
	if (OwnerCharacter == nullptr)
	{
		return;
	}

	if (UAOPersistentStateTagComponent* PersistentStateTagComponent =
		OwnerCharacter->FindComponentByClass<UAOPersistentStateTagComponent>())
	{
		if (bApply)
		{
			PersistentStateTagComponent->EnsureTagsGranted(SourceId, Tags);
		}
		else
		{
			PersistentStateTagComponent->ClearTagsBySource(SourceId);
		}
	}
}

void UAOCharacterCombatManagerComponent::ApplyHitReactState(const FGameplayTag& StateTag, const bool bApply)
{
	AAOCharacter* OwnerCharacter = Cast<AAOCharacter>(GetOwner());
	if (OwnerCharacter == nullptr)
	{
		return;
	}

	if (UAOPersistentStateTagComponent* PersistentStateTagComponent = OwnerCharacter->FindComponentByClass<UAOPersistentStateTagComponent>())
	{
		if (bApply)
		{
			PersistentStateTagComponent->EnsureTagsGranted(
				AOCharacterCombatManagerComponentPrivate::HitReactSourceId,
				AOCharacterCombatManagerComponentPrivate::MakeHitReactTags(StateTag));
		}
		else
		{
			PersistentStateTagComponent->ClearTagsBySource(AOCharacterCombatManagerComponentPrivate::HitReactSourceId);
		}
	}
}

FGameplayTag UAOCharacterCombatManagerComponent::ResolveHitReactStateTag(const EAOHitReactLevel HitReactLevel) const
{
	switch (HitReactLevel)
	{
	case EAOHitReactLevel::Light:
		return AOStateTags::State_Combat_HitReact_Light;

	case EAOHitReactLevel::Heavy:
		return AOStateTags::State_Combat_HitReact_Heavy;

	default:
		return FGameplayTag();
	}
}

bool UAOCharacterCombatManagerComponent::ShouldRejectHitReactLevel(
	UAbilitySystemComponent* TargetASC,
	const EAOHitReactLevel NewLevel) const
{
	if (TargetASC == nullptr)
	{
		return true;
	}

	if (NewLevel == EAOHitReactLevel::Light
		&& TargetASC->HasMatchingGameplayTag(AOStateTags::State_Combat_HitReact_Heavy))
	{
		return true;
	}

	return false;
}

FVector UAOCharacterCombatManagerComponent::ResolveHitReactSourceDirection(const FAOGameplayEffectContext& EffectContext) const
{
	const FHitResult* HitResult = EffectContext.GetHitResult();
	FVector AttackDirection = FVector::ZeroVector;

	if (EffectContext.GetEffectCauser() != nullptr)
	{
		AttackDirection = (EffectContext.GetEffectCauser()->GetActorForwardVector() * -1.0f).GetSafeNormal2D();
	}

	if (AttackDirection.IsNearlyZero() && HitResult != nullptr)
	{
		AttackDirection = HitResult->ImpactNormal.GetSafeNormal2D();
	}

	return AttackDirection;
}

EAOHitReactLevel UAOCharacterCombatManagerComponent::ResolveHitReactLevel(
	UAbilitySystemComponent* TargetASC,
	const float ResolvedHitReactStrength) const
{
	if (TargetASC == nullptr)
	{
		return EAOHitReactLevel::Ignore;
	}

	const UAOCombatAttributeSet* CombatAttributes = TargetASC->GetSet<UAOCombatAttributeSet>();
	const float HitReactThreshold = CombatAttributes->GetHitReactTotalThreshold();

	if (HitReactThreshold <= 0.0f)
	{
		return EAOHitReactLevel::Ignore;
	}

	if (ResolvedHitReactStrength >= HitReactThreshold * 2.0f)
	{
		return EAOHitReactLevel::Heavy;
	}
	if (ResolvedHitReactStrength >= HitReactThreshold)
	{
		return EAOHitReactLevel::Light;
	}
	return EAOHitReactLevel::Ignore;
}

// 玩家和 AI 共用控制器的水平瞄准方向。没有控制器或镜头竖直时，回到角色的实际朝向。
FVector UAOCharacterCombatManagerComponent::ResolveCombatMagnetSearchForward(const AAOCharacter& OwnerCharacter) const
{
	if (const AController* Controller = OwnerCharacter.GetController())
	{
		const FVector ControlForward = Controller->GetControlRotation().Vector().GetSafeNormal2D();
		if (!ControlForward.IsNearlyZero())
		{
			return ControlForward;
		}
	}

	return OwnerCharacter.GetActorForwardVector().GetSafeNormal2D();
}

// 先用重叠获取附近对象，再排除无效、背向和受遮挡目标。距离与瞄准偏差共同决定最合适的对象。
AActor* UAOCharacterCombatManagerComponent::FindBestCombatMagnetTarget(
	const AAOCharacter& OwnerCharacter,
	const FAOCombatMagnetWindowConfig& WindowConfig,
	const FVector& SearchForward) const
{
	TArray<TEnumAsByte<EObjectTypeQuery>> ObjectTypes;
	ObjectTypes.Add(EObjectTypeQuery::ObjectTypeQuery3);

	TArray<AActor*> IgnoreActors;
	IgnoreActors.Add(const_cast<AAOCharacter*>(&OwnerCharacter));

	TArray<AActor*> OverlappedActors;
	if (!UKismetSystemLibrary::SphereOverlapActors(
		OwnerCharacter.GetWorld(),
		OwnerCharacter.GetActorLocation(),
		WindowConfig.SearchRadius,
		ObjectTypes,
		AActor::StaticClass(),
		IgnoreActors,
		OverlappedActors))
	{
		return nullptr;
	}

	const float CosThreshold = FMath::Cos(
		FMath::DegreesToRadians(FMath::Clamp(WindowConfig.SearchHalfAngleDegrees, 0.0f, 180.0f)));

	AActor* BestTarget = nullptr;
	const double MaxDistanceSq = FMath::Square(WindowConfig.SearchRadius);
	double BestCost = TNumericLimits<double>::Max();

	for (AActor* CandidateActor : OverlappedActors)
	{
		if (CandidateActor == nullptr)
		{
			continue;
		}

		if (!IsCombatMagnetOpponent(&OwnerCharacter, CandidateActor))
		{
			continue;
		}

		if (!IsCombatMagnetTargetAlive(*CandidateActor))
		{
			continue;
		}

		FVector ToCandidate = CandidateActor->GetActorLocation() - OwnerCharacter.GetActorLocation();
		ToCandidate.Z = 0.0f;
		if (ToCandidate.IsNearlyZero())
		{
			continue;
		}

		const float DistSq = ToCandidate.SizeSquared();
		const double Alignment = FVector::DotProduct(SearchForward, ToCandidate.GetSafeNormal());
		if (DistSq > MaxDistanceSq || Alignment < CosThreshold)
		{
			continue;
		}

		const double Cost = DistSq * FMath::Square(2.0 - Alignment);
		FCollisionQueryParams Occlusion(SCENE_QUERY_STAT(MeleeApproachVisibility), false, &OwnerCharacter);
		Occlusion.AddIgnoredActor(CandidateActor);
		if (Cost < BestCost && !OwnerCharacter.GetWorld()->LineTraceTestByChannel(
			OwnerCharacter.GetActorLocation(), CandidateActor->GetActorLocation(), ECC_Visibility, Occlusion))
		{
			BestCost = Cost;
			BestTarget = CandidateActor;
		}
	}

	return BestTarget;
}

bool UAOCharacterCombatManagerComponent::IsCombatMagnetTargetAlive(const AActor& CandidateActor) const
{
	const AAOCharacter* CandidateCharacter = Cast<AAOCharacter>(&CandidateActor);
	if (CandidateCharacter == nullptr)
	{
		return true;
	}

	const UAbilitySystemComponent* AbilitySystemComponent = CandidateCharacter->GetAbilitySystemComponent();
	if (AbilitySystemComponent == nullptr)
	{
		return true;
	}

	return AbilitySystemComponent->GetNumericAttribute(UAOHealthAttributeSet::GetHealthAttribute()) > KINDA_SMALL_NUMBER;
}

void UAOCharacterCombatManagerComponent::DrawCombatMagnetDebug(
	const AAOCharacter& OwnerCharacter,
	const FAOCombatMagnetWindowConfig& WindowConfig,
	const FVector& SearchForward,
	const AActor* SelectedTarget) const
{
	UWorld* World = OwnerCharacter.GetWorld();
	if (World == nullptr)
	{
		return;
	}

	const FVector Origin = OwnerCharacter.GetActorLocation();
	DrawDebugSphere(
		World,
		Origin,
		WindowConfig.SearchRadius,
		24,
		FColor::Yellow,
		false,
		AOCharacterCombatManagerComponentPrivate::CombatMagnetDebugDuration);
	DrawDebugLine(
		World,
		Origin,
		Origin + SearchForward * WindowConfig.SearchRadius,
		FColor::Cyan,
		false,
		AOCharacterCombatManagerComponentPrivate::CombatMagnetDebugDuration,
		0,
		2.0f);

	if (SelectedTarget != nullptr)
	{
		DrawDebugLine(
			World,
			Origin,
			SelectedTarget->GetActorLocation(),
			FColor::Green,
			false,
			AOCharacterCombatManagerComponentPrivate::CombatMagnetDebugDuration,
			0,
			2.0f);
		DrawDebugSphere(
			World,
			SelectedTarget->GetActorLocation(),
			24.0f,
			12,
			FColor::Green,
			false,
			AOCharacterCombatManagerComponentPrivate::CombatMagnetDebugDuration);
	}
}


