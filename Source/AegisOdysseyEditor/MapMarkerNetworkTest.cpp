#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Editor.h"
#include "PlayInEditorDataTypes.h"
#include "Settings/LevelEditorPlaySettings.h"
#include "GameFramework/PlayerController.h"
#include "AegisOdyssey/Player/AOMapMarkerComponent.h"

namespace
{
// 远端玩家经正式 RPC 操作，服务端通知接收者与所属客户端分别读回同一个编号。
class FCheckMapMarkers : public IAutomationLatentCommand
{
public:
	// 本轮断言写入启动它的自动化用例，不修改玩家的编辑器联机设置。
	explicit FCheckMapMarkers(FAutomationTestBase* InTest) : Test(InTest) {}

	// 等两端均就绪才发请求。每步等回读结果后再推进，超时明确报告卡在哪一阶段。
	bool Update() override
	{
		if (Stage == EStage::Start)
		{
			FRequestPlaySessionParams Params;
			Params.EditorPlaySettings = DuplicateObject(GetDefault<ULevelEditorPlaySettings>(), GetTransientPackage());
			Params.EditorPlaySettings->SetPlayNetMode(PIE_ListenServer);
			Params.EditorPlaySettings->SetRunUnderOneProcess(true);
			Params.EditorPlaySettings->SetPlayNumberOfClients(2);
			GEditor->RequestPlaySession(Params);
			Deadline = FPlatformTime::Seconds() + 90.;
			Stage = EStage::Ready;
			return false;
		}
		if (FPlatformTime::Seconds() > Deadline)
		{
			Test->AddError(FString::Printf(TEXT("标点联机回读超时，阶段 %d"), int32(Stage)));
			return true;
		}

		// 分开识别房主、服务器上的远端控制器和真正发起请求的客户端，不能用房主本地操作替代。
		UAOMapMarkerComponent *Host = nullptr, *Server = nullptr, *Client = nullptr;
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			UWorld* World = Context.World();
			if (!World || Context.WorldType != EWorldType::PIE) continue;
			for (auto It = World->GetPlayerControllerIterator(); It; ++It)
			{
				APlayerController* PC = It->Get();
				if (!PC || !PC->GetPawn()) continue;
				auto* Book = PC->FindComponentByClass<UAOMapMarkerComponent>();
				if (World->GetNetMode() == NM_ListenServer) (PC->IsLocalController() ? Host : Server) = Book;
				if (World->GetNetMode() == NM_Client && PC->IsLocalController()) Client = Book;
			}
		}
		if (!Host || !Server || !Client) return false;
		FAOMapMarker Point;
		const FVector2D First(900, -400), Second(-1600, -1100);
		if (Stage == EStage::Ready)
		{
			if (!Test->TestTrue(TEXT("本局初始标点为空"), Client->GetMarkers().IsEmpty() && Server->GetMarkers().IsEmpty())) return true;
			// 直接在通知发生的时刻重查。删除时应立即查不到，重复删除和过期编辑不应触发第二次通知。
			Server->OnMarkerChanged.AddLambda([Server, Log=Changes](int32 Id)
			{
				FAOMapMarker Value;
				Log->Add(Server->TryGetMarker(Id, Value) ? Value.Location : FVector::ZeroVector);
			});
			Client->ServerSaveMarker(0, First, TEXT("林地"), FColor::Cyan);
			Stage = EStage::Created;
		}
		else if (Stage == EStage::Created && Client->TryGetMarker(1, Point))
		{
			Test->TestTrue(TEXT("初次落点和名称"), FVector2D(Point.Location).Equals(First, .1) && Point.Label.ToString() == TEXT("林地"));
			Client->ServerSaveMarker(1, Second, TEXT("林地North"), FColor::Green);
			Stage = EStage::Moved;
		}
		else if (Stage == EStage::Moved && Client->TryGetMarker(1, Point) && Point.Label.ToString() == TEXT("林地North"))
		{
			Test->TestTrue(TEXT("移动、改名和改色不换号"), FVector2D(Point.Location).Equals(Second, .1) && Point.Color == FColor::Green);
			// 只改字母大小写，没有任何其他字段变化也应触发客户端更新。
			Client->ServerSaveMarker(1, Second, TEXT("林地NORTH"), FColor::Green);
			Stage = EStage::Renamed;
		}
		else if (Stage == EStage::Renamed && Client->TryGetMarker(1, Point) &&
			Point.Label.ToString().Equals(TEXT("林地NORTH"), ESearchCase::CaseSensitive))
		{
			Client->ServerDeleteMarker(1);
			Stage = EStage::Deleted;
		}
		else if (Stage == EStage::Deleted && !Client->TryGetMarker(1, Point))
		{
			// 可靠请求按发送顺序到达，旧编号不得复活或占用下一次创建的编号。
			Client->ServerDeleteMarker(1);
			Client->ServerSaveMarker(1, First, TEXT("失效"), FColor::Red);
			Client->ServerSaveMarker(0, Second, TEXT("林地北"), FColor::Green);
			Stage = EStage::Recreated;
		}
		else if (Stage == EStage::Recreated && Client->TryGetMarker(2, Point))
		{
			Test->TestTrue(TEXT("两端均只保留新点"), Client->GetMarkers().Num() == 1 && Server->GetMarkers().Num() == 1 &&
				!Server->TryGetMarker(1, Point) && !Client->TryGetMarker(1, Point) && !Point.Id && Server->TryGetMarker(2, Point));
			Test->TestTrue(TEXT("房主标点簿未被写入"), Host->GetMarkers().IsEmpty());
			Test->TestTrue(TEXT("通知中读到初始点、新位置、原地改名、失效和重建点"), Changes->Num() == 5 &&
				FVector2D((*Changes)[0]).Equals(First,.1) && FVector2D((*Changes)[1]).Equals(Second,.1) &&
				FVector2D((*Changes)[2]).Equals(Second,.1) && (*Changes)[3].IsZero() && FVector2D((*Changes)[4]).Equals(Second,.1));
			return true;
		}
		return false;
	}

private:
	enum class EStage { Start, Ready, Created, Moved, Renamed, Deleted, Recreated };
	// 当前等待的复制结果。每次只发送该阶段对应的一批请求。
	EStage Stage = EStage::Start;
	// 启动本次联机检查的测试实例，收集各阶段断言与超时。
	FAutomationTestBase* Test;
	// 两端同步的最迟完成时刻。异常时结束本次测试并交给清理命令退出 PIE。
	double Deadline = 0.;
	// 服务端通知当场取得的位置，失效用零向量表示。本例两个测试坐标都不在原点。
	TSharedRef<TArray<FVector>> Changes = MakeShared<TArray<FVector>>();
};
}

// 在 TestMap 实测标点从远端提交、服务端通知到客户端回读的完整生命周期。
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FAOMapMarkerNetworkTest, "AegisOdyssey.Map.MarkerLifecycle",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FAOMapMarkerNetworkTest::RunTest(const FString& Parameters)
{
	// 显式加载真实地表，联机检查完成或超时后都结束本次 PIE。
	ADD_LATENT_AUTOMATION_COMMAND(FEditorLoadMap(TEXT("/Game/Levels/TestMap")));
	ADD_LATENT_AUTOMATION_COMMAND(FCheckMapMarkers(this));
	ADD_LATENT_AUTOMATION_COMMAND(FEndPlayMapCommand());
	return true;
}

#endif
