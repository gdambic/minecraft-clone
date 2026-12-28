// voxel.stairtest: stepenice (Docs/PLAN_AllBlocks.md, korak 4b) - postavljanje, oblik po susjedima, kolizija i visina
// koraka ([STAIRS] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "Engine/StaticMesh.h"
#include "FirstPersonCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "MinecraftClone.h"
#include "PhysicsEngine/BodySetup.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"

using namespace VoxelGrid;

class FStairTest : public FVoxelTest
{
public:
	FStairTest() : FVoxelTest(TEXT("[STAIRS]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FStairTest> GStairTestCommand(
	TEXT("voxel.stairtest"),
	TEXT("Provjeri stepenice: postavljanje, oblik po susjedima, koliziju i visinu koraka."));

float FStairTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const FBlockDefinition* StairDef = Registry.IsValid() ? Registry->GetBlockDefinition(EBlockType::OakStairs) : nullptr;
	if (!Player.IsValid() || !StairDef)
	{
		Warn(TEXT("test: nema igraca ili hrastovih stepenica"));
		return 0.f;
	}

	const auto Property = [World, this](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos));
		return Def ? Def->GetStatePropertyValue(World->GetBlockStateAt(Pos), Name) : FString();
	};
	const auto StairState = [StairDef](const TCHAR* Facing, const TCHAR* Half)
	{
		return StairDef->WithStatePropertyValue(StairDef->WithStatePropertyValue(0, TEXT("facing"), Facing), TEXT("half"), Half);
	};

	const FIntVector PlayerGrid = World->WorldToGridPublic(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector Up(0, 0, 1);
	const FIntVector East(1, 0, 0);
	TArray<FIntVector> Built;
	const auto Place = [World, &Built](const FIntVector& Pos, EBlockType Type, uint16 State)
	{
		World->PlaceBlockAt(Pos, Type, State);
		Built.AddUnique(Pos);
	};

	// 1. Postavljanje: facing je smjer pogleda, half po kliknutoj stranici
	{
		const FIntVector Floor = Base;
		Place(Floor, EBlockType::Stone, 0);
		const FIntVector Pos = Floor + Up;
		World->PlaceItemAt(Pos, EItemType::OakStairs, Up, FVector(0.9, 0.1, -0.3));
		const FString Facing = Property(Pos, TEXT("facing"));
		const FString BottomHalf = Property(Pos, TEXT("half"));
		World->DestroyBlockAt(Pos, false);
		Place(Pos + Up, EBlockType::Stone, 0);
		World->PlaceItemAt(Pos, EItemType::OakStairs, FIntVector(0, 0, -1), FVector(0.1, -0.9, 0.3));
		const FString TopFacing = Property(Pos, TEXT("facing"));
		const FString TopHalf = Property(Pos, TEXT("half"));
		World->DestroyBlockAt(Pos, false);
		Check(Facing == TEXT("east") && BottomHalf == TEXT("bottom") && TopFacing == TEXT("north") && TopHalf == TEXT("top"),
			FString::Printf(TEXT("postavljanje: pogled na istok, klik na pod -> %s %s (east bottom); pogled na sjever, klik na strop -> %s %s (north top)"),
				*Facing, *BottomHalf, *TopFacing, *TopHalf));
	}

	// 2. Oblik: okomita stepenica ispred daje vanjski kut, iza unutarnji; druga polovica se ne spaja
	{
		const FIntVector A = Base + FIntVector(3, 0, 1);
		Place(A, EBlockType::OakStairs, StairState(TEXT("east"), TEXT("bottom")));
		const FString Alone = Property(A, TEXT("shape"));
		Place(A + East, EBlockType::OakStairs, StairState(TEXT("north"), TEXT("bottom")));
		const FString Outer = Property(A, TEXT("shape"));

		const FIntVector C = Base + FIntVector(3, 4, 1);
		Place(C, EBlockType::OakStairs, StairState(TEXT("east"), TEXT("bottom")));
		Place(C - East, EBlockType::OakStairs, StairState(TEXT("south"), TEXT("bottom")));
		const FString Inner = Property(C, TEXT("shape"));

		const FIntVector E = Base + FIntVector(3, 8, 1);
		Place(E, EBlockType::OakStairs, StairState(TEXT("east"), TEXT("bottom")));
		Place(E + East, EBlockType::OakStairs, StairState(TEXT("north"), TEXT("top")));
		const FString OtherHalf = Property(E, TEXT("shape"));
		Check(Alone == TEXT("straight") && Outer == TEXT("outer_left") && Inner == TEXT("inner_right") && OtherHalf == TEXT("straight"),
			FString::Printf(TEXT("oblik: sama %s (straight), ispred okrenuta na sjever %s (outer_left), iza okrenuta na jug %s (inner_right), druga polovica %s (straight)"),
				*Alone, *Outer, *Inner, *OtherHalf));
	}

	// 3. Kolizija od kutija elemenata; uvlock model zakrenut za stanje okrece i kutije
	{
		const auto BoxesOf = [World, &StairState, StairDef](const TCHAR* Facing)
		{
			UStaticMesh* Mesh = World->GetModelMesh(EBlockType::OakStairs, StairDef->GetStateModel(StairState(Facing, TEXT("bottom"))));
			return Mesh && Mesh->GetBodySetup() ? Mesh->GetBodySetup()->AggGeom.BoxElems : TArray<FKBoxElem>();
		};
		const auto TopCenter = [](const TArray<FKBoxElem>& Boxes)
		{
			FVector Best(0, 0, -1e9);
			for (const FKBoxElem& Box : Boxes)
			{
				Best = Box.Center.Z > Best.Z ? Box.Center : Best;
			}
			return Best;
		};
		const TArray<FKBoxElem> EastBoxes = BoxesOf(TEXT("east"));
		const TArray<FKBoxElem> NorthBoxes = BoxesOf(TEXT("north"));
		const FVector EastTop = TopCenter(EastBoxes);
		const FVector NorthTop = TopCenter(NorthBoxes);
		Check(EastBoxes.Num() == 2 && NorthBoxes.Num() == 2 && EastTop.X > 1.f && FMath::Abs(EastTop.Y) < 1.f && NorthTop.Y < -1.f,
			FString::Printf(TEXT("kolizija: kutija %d i %d (2 i 2), gornji dio istocne %s (X>0), sjeverne %s (Y<0)"),
				EastBoxes.Num(), NorthBoxes.Num(), *EastTop.ToCompactString(), *NorthTop.ToCompactString()));
	}

	// 4. Visina koraka igraca: Minecraftov step_height 0.6 bloka
	{
		const float Step = Player->GetCharacterMovement()->MaxStepHeight;
		Check(FMath::IsNearlyEqual(Step, VoxelConstants::BlockSize * 0.6f, 0.01f), FString::Printf(TEXT("visina koraka %.0f (%.0f)"), Step, VoxelConstants::BlockSize * 0.6f));
	}

	for (const FIntVector& Pos : Built)
	{
		World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
	}

	Finish();
	return 1.0f;
}

#endif
