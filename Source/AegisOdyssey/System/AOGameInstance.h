// Fill out your copyright notice in the Description page of Project Settings.

#pragma once

#include "CoreMinimal.h"
#include "CommonGameInstance.h"
#include "AOGameInstance.generated.h"

class IPerformanceDataConsumer;

/** 对局的宿主，负责配对跨地图服务的启动和停止。 */
UCLASS()
class AEGISODYSSEY_API UAOGameInstance : public UCommonGameInstance
{
	GENERATED_BODY()
#if !UE_BUILD_SHIPPING
public:
	/** 为有画面的本地对局注册一次进程帧时采样。 */
	virtual void Init() override;

	/** 在对局释放世界上下文之前结束采样并交付尾段数据。 */
	virtual void Shutdown() override;

private:
	/** 本局在引擎中登记的采样器。Init 保留注册对象，Shutdown 用同一对象退订，避免跨局重复记帧。 */
	TSharedPtr<IPerformanceDataConsumer> PerformanceMonitor;
#endif
};
