// 表面差异测试地板：临时生成三块不同物理材质的地板，用于验证脚步表面切换。

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "SurfaceTestActor.generated.h"

class UStaticMeshComponent;

UCLASS()
class FARBOUND_API ASurfaceTestActor : public AActor
{
	GENERATED_BODY()

public:

	ASurfaceTestActor();

protected:

	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere, Category = "Test")
	TArray<TObjectPtr<UStaticMeshComponent>> FloorMeshes;
};
