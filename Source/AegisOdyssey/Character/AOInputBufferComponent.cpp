// Fill out your copyright notice in the Description page of Project Settings.


#include "AOInputBufferComponent.h"
#include "AegisOdyssey/AOLogChannels.h"
#include "AOExtPawnComponent.h"
#include "AOHeroComponent.h"
#include "AegisOdyssey/AbilitySystem/AOAbilitySystem.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AOInputBufferComponent)


UAOInputBufferComponent::UAOInputBufferComponent(const FObjectInitializer& ObjectInitializer)
	:Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = true;
	SaveInputType = EInputType::None;
	SaveInputTag = FGameplayTag();
	InputTimestamp = 0.0f;
}

// 先保护有效期内新按下或松开的意图，避免长按重复通知或松开另一个键把它抹掉；其余输入替换缓存并重新计时。
// 同一按键的 Trigger 也不能把 Start 降为重复通知，否则下一帧另一按住的键仍会覆盖这次按下。
// 松开原先按住的格挡不应撤销已经排队的攻击；真实松键事件仍由 Hero 直接交给 ASC，缓存不承担按键持有状态。
void UAOInputBufferComponent::SetBufferedInput(const FGameplayTag& InputTag, const EInputType InputType)
{
	if (SaveInputTag.IsValid() && IsBufferedInputValid()
		&& (InputType == EInputType::Trigger || (InputType == EInputType::Release && InputTag != SaveInputTag))
		&& (SaveInputType == EInputType::Start || SaveInputType == EInputType::Release))
	{
		return;
	}
	SaveInputTag = InputTag;
	SaveInputType = InputType;
	InputTimestamp = GetWorld()->GetTimeSeconds();  //获取当前时间
	UE_LOG(LogAegisOdysseyPlayer,Warning, TEXT("储存了当前的预输入变量 "));

}

FGameplayTag UAOInputBufferComponent::GetBufferedInput() const
{
	return SaveInputTag;
}

EInputType UAOInputBufferComponent::GetBufferedInputType() const
{
	return SaveInputType;
}

//清除预输入记录
void UAOInputBufferComponent::ClearBufferedInput()
{
	SaveInputTag = FGameplayTag();
	SaveInputType = EInputType::None;
	InputTimestamp = 0.0f;
}

//计算过了多长时间，如果超出预输入限制记录时间则失效
inline bool UAOInputBufferComponent::IsBufferedInputValid() const
{
	const float CurrentTime = GetWorld()->GetTimeSeconds();
	const float ElapsedTime = CurrentTime - InputTimestamp;
    
	return ElapsedTime < BufferDuration;
}

bool UAOInputBufferComponent::TriggerBufferedInput()
{
	if (!SaveInputTag.IsValid() && SaveInputType == EInputType::None) return false;
	if (const APawn* Pawn = GetPawn<APawn>())
	{
		if (const UAOExtPawnComponent* PawnExtComp = UAOExtPawnComponent::FindAOExtPawnComponent(Pawn))
		{
			if (UAOAbilitySystem* AOASC = PawnExtComp->GetAOAbilitySystemComponent())
			{
				if (SaveInputType == EInputType::Trigger)
				{
					OnPressInputBuffer.Broadcast(SaveInputTag,SaveInputType);
				}
				else if (SaveInputType == EInputType::Start)
				{
					OnStartInputBuffer.Broadcast(SaveInputTag,SaveInputType);
				}
				else
				{
					OnReleaseInputBuffer.Broadcast(SaveInputTag,SaveInputType);
				}
			}
		}
	}
	return false;
}

// Called when the game starts
void UAOInputBufferComponent::BeginPlay()
{
	Super::BeginPlay();

	// ...
	
}


// Called every frame
void UAOInputBufferComponent::TickComponent(float DeltaTime, ELevelTick TickType,
                                            FActorComponentTickFunction* ThisTickFunction)
{
	Super::TickComponent(DeltaTime, TickType, ThisTickFunction);

	//  如果过了有效的预输入储存时间，则自动清除
	if (!IsBufferedInputValid())
	{
		ClearBufferedInput();
	}
}

