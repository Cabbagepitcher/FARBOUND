// 表面差异测试地板实现。

#include "Debug/SurfaceTestActor.h"

#include "Components/StaticMeshComponent.h"
#include "PhysicalMaterials/PhysicalMaterial.h"
#include "UObject/ConstructorHelpers.h"

ASurfaceTestActor::ASurfaceTestActor()
{
	PrimaryActorTick.bCanEverTick = false;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> PlaneMesh(TEXT("/Engine/BasicShapes/Plane.Plane"));
	static ConstructorHelpers::FObjectFinder<UPhysicalMaterial> ConcreteMaterial(TEXT("/Game/PhysicsMaterials/PM_Concrete.PM_Concrete"));
	static ConstructorHelpers::FObjectFinder<UPhysicalMaterial> GlassMaterial(TEXT("/Game/PhysicsMaterials/PM_Glass.PM_Glass"));
	static ConstructorHelpers::FObjectFinder<UPhysicalMaterial> CharacterMaterial(TEXT("/Game/PhysicsMaterials/PM_Character.PM_Character"));

	UPhysicalMaterial* Materials[] = { ConcreteMaterial.Object, GlassMaterial.Object, CharacterMaterial.Object };

	for (int32 Index = 0; Index < 3; ++Index)
	{
		const FName ComponentName = *FString::Printf(TEXT("Floor_%d"), Index);
		UStaticMeshComponent* FloorMesh = CreateDefaultSubobject<UStaticMeshComponent>(ComponentName);
		if (PlaneMesh.Succeeded())
		{
			FloorMesh->SetStaticMesh(PlaneMesh.Object);
		}
		FloorMesh->SetRelativeScale3D(FVector(4.0f, 4.0f, 1.0f));
		FloorMesh->SetCollisionEnabled(ECollisionEnabled::QueryAndPhysics);
		FloorMesh->SetCollisionResponseToAllChannels(ECR_Block);
		FloorMesh->SetMobility(EComponentMobility::Movable);

		if (Materials[Index])
		{
			FloorMesh->SetPhysMaterialOverride(Materials[Index]);
		}

		if (Index == 0)
		{
			RootComponent = FloorMesh;
		}
		else
		{
			FloorMesh->SetupAttachment(RootComponent);
		}

		FloorMeshes.Add(FloorMesh);
	}
}

void ASurfaceTestActor::BeginPlay()
{
	Super::BeginPlay();

	// 沿 Actor 前向依次排开，保证角色向前走能依次经过三块地板。
	const FVector BaseLocation = GetActorLocation();
	const FVector Forward = GetActorForwardVector();

	for (int32 Index = 0; Index < FloorMeshes.Num(); ++Index)
	{
		if (UStaticMeshComponent* Mesh = FloorMeshes[Index])
		{
			Mesh->SetWorldLocation(BaseLocation + Forward * (Index * 400.0f));

			UE_LOG(LogTemp, Log, TEXT("[SurfaceTest] Floor_%d 物理材质=%s 位置=%s"),
				Index,
				*GetNameSafe(Mesh->GetBodyInstance() ? Mesh->GetBodyInstance()->GetSimplePhysicalMaterial() : nullptr),
				*Mesh->GetComponentLocation().ToString());
		}
	}
}
