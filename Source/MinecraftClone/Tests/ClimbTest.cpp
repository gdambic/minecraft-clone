// voxel.climbtest: ljestve i penjanje ([CLIMB] u logu, Docs/PLAN_AllBlocks.md, korak 4e) - postavljanje uz zid, penjanje,
// spustanje, Shift i otpadanje bez zida. Pocinje 4 s nakon starta, kad igrac stoji na tlu. Headless run se nakon testa
// sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "VoxelCharacterMovement.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FClimbTest : public FVoxelTest
{
public:
	FClimbTest() : FVoxelTest(TEXT("[CLIMB]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Pocetak testa kad igrac stoji na tlu */
	void Begin();

	/** Pomak lika na ljestvama (nullptr ako igraca nema) */
	UVoxelCharacterMovement* Movement() const;

	// Izmjerene vrijednosti za presudu
	float UpSpeed = 0.f;
	bool bClimbingUp = false;
	float DownSpeed = 0.f;
	float SneakSpeed = 1.f;
	bool bLanded = false;
};

static TVoxelTestCommand<FClimbTest> GClimbTestCommand(
	TEXT("voxel.climbtest"),
	TEXT("Provjeri ljestve: postavljanje uz zid, penjanje, spustanje, Shift i otpadanje bez zida."));

float FClimbTest::Run(const TArray<FString>& Args)
{
	// Pricekaj da chunkovi oko igraca dobiju koliziju i da igrac stane na tlo
	Schedule(4.0f, [this]() { Begin(); });
	return 11.0f;
}

UVoxelCharacterMovement* FClimbTest::Movement() const
{
	return Player.IsValid() ? Cast<UVoxelCharacterMovement>(Player->GetCharacterMovement()) : nullptr;
}

void FClimbTest::Begin()
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	if (!P || !Registry.IsValid() || !Movement())
	{
		Warn(TEXT("test: nema igraca"));
		return;
	}

	// Stup ljestava visok 6 blokova istocno od igraca, uz kameni zid jos jedan blok istocnije
	const FIntVector Feet = World->WorldToGridPublic(P->GetActorLocation() - FVector(0.f, 0.f, P->GetDefaultHalfHeight() - 5.f));
	const FIntVector LadderBase = Feet + FIntVector(1, 0, 0);
	const FIntVector East(1, 0, 0), Up(0, 0, 1);
	const FVector LookEast(1.0, 0.0, 0.0);
	for (int32 Z = 0; Z < 7; Z++)
	{
		World->SetBlockType(LadderBase.X, LadderBase.Y, LadderBase.Z + Z, EBlockType::Air);
		World->SetBlockType(Feet.X, Feet.Y, Feet.Z + Z, EBlockType::Air);
		World->PlaceBlockAt(LadderBase + East + Up * Z, EBlockType::Stone);
	}

	// 1. Postavljanje: uz zid ljestve gledaju od njega; u zraku bez zida se ne mogu postaviti
	const bool bAir = World->PlaceItemAt(LadderBase + Up * 8 + East * 3, EItemType::Ladder, Up, LookEast);
	for (int32 Z = 0; Z < 6; Z++)
	{
		World->PlaceItemAt(LadderBase + Up * Z, EItemType::Ladder, East * -1, LookEast);
	}
	const FBlockDefinition* LadderDef = Registry->GetBlockDefinition(EBlockType::Ladder);
	const FString Facing = LadderDef ? BSP::GetValueName(BSP::Facing, LadderDef->GetValue(World->GetBlockStateAt(LadderBase), BSP::Facing)) : FString();
	int32 Placed = 0;
	for (int32 Z = 0; Z < 6; Z++)
	{
		Placed += World->GetBlockTypeAt(LadderBase + Up * Z) == EBlockType::Ladder ? 1 : 0;
	}
	FIntVector ClimbFacing;
	const bool bClimbable = World->IsClimbableAt(LadderBase, &ClimbFacing);
	Check(!bAir && Placed == 6 && Facing == TEXT("west") && bClimbable && ClimbFacing == FIntVector(-1, 0, 0),
		FString::Printf(TEXT("postavljanje: u zraku %s, uz zid %d od 6, facing %s (west), penjalica %s"),
			bAir ? TEXT("POSTAVLJENE") : TEXT("nisu"), Placed, *Facing, bClimbable ? TEXT("da") : TEXT("NE")));

	// Igrac u donjoj celiji ljestava, gleda u zid
	P->SetActorLocation(World->GridToWorld(LadderBase.X, LadderBase.Y, LadderBase.Z)
		+ FVector(0.f, 0.f, P->GetDefaultHalfHeight() - VoxelConstants::BlockSize * 0.5f + 2.f));
	if (AController* Controller = P->GetController())
	{
		Controller->SetControlRotation(FRotator::ZeroRotator);
	}

	// 2. Guranje u zid: dizanje 235 UU/s; pustanje: pad do 300 UU/s; Shift: stoji
	Schedule(0.3f, [this]() { if (Player.IsValid()) { Player->SimulateInput(ESimulatedInput::MoveForward, true); } });
	Schedule(1.5f, [this]()
	{
		if (Player.IsValid() && Movement())
		{
			UpSpeed = Player->GetVelocity().Z;
			bClimbingUp = Movement()->IsClimbing();
		}
	});
	Schedule(2.0f, [this]() { if (Player.IsValid()) { Player->SimulateInput(ESimulatedInput::MoveForward, false); } });
	Schedule(2.8f, [this]() { if (Player.IsValid()) { DownSpeed = Player->GetVelocity().Z; } });
	Schedule(2.85f, [this]() { if (Player.IsValid()) { Player->SimulateInput(ESimulatedInput::Descend, true); } });
	Schedule(3.3f, [this]() { if (Player.IsValid()) { SneakSpeed = Player->GetVelocity().Z; } });
	Schedule(3.35f, [this]() { if (Player.IsValid()) { Player->SimulateInput(ESimulatedInput::Descend, false); } });
	Schedule(6.0f, [this, LadderBase, East, Up]()
	{
		AVoxelWorld* W = VoxelWorld.Get();
		if (Player.IsValid() && Movement())
		{
			bLanded = Movement()->IsMovingOnGround() && !Movement()->IsClimbing();
		}
		Check(bClimbingUp && FMath::IsNearlyEqual(UpSpeed, 235.2f, 2.f),
			FString::Printf(TEXT("guranje u zid: penje se %s, brzina %.1f UU/s (235.2)"), bClimbingUp ? TEXT("da") : TEXT("NE"), UpSpeed));
		Check(FMath::IsNearlyEqual(DownSpeed, -300.f, 2.f), FString::Printf(TEXT("bez unosa: spusta se %.1f UU/s (-300)"), DownSpeed));
		Check(FMath::Abs(SneakSpeed) < 1.f, FString::Printf(TEXT("Shift: %.1f UU/s (0)"), SneakSpeed));
		Check(bLanded, FString::Printf(TEXT("na dnu hoda po tlu: %s"), bLanded ? TEXT("da") : TEXT("NE")));

		// 3. Bez zida ljestve otpadnu i ispadnu
		TSet<AItemDrop*> Seen;
		for (TActorIterator<AItemDrop> It(W->GetWorld()); It; ++It)
		{
			Seen.Add(*It);
		}
		W->DestroyBlockAt(LadderBase + East + Up * 5, false);
		int32 Dropped = 0;
		for (TActorIterator<AItemDrop> It(W->GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Dropped += It->ItemType == EItemType::Ladder ? 1 : 0;
				It->Destroy();
			}
		}
		Check(W->GetBlockTypeAt(LadderBase + Up * 5) == EBlockType::Air && Dropped == 1,
			FString::Printf(TEXT("bez zida: ljestve %s, ispalo %d (1)"),
				W->GetBlockTypeAt(LadderBase + Up * 5) == EBlockType::Air ? TEXT("otpale") : TEXT("OSTALE"), Dropped));

		for (int32 Z = 0; Z < 7; Z++)
		{
			W->SetBlockType(LadderBase.X, LadderBase.Y, LadderBase.Z + Z, EBlockType::Air);
			W->SetBlockType(LadderBase.X + 1, LadderBase.Y, LadderBase.Z + Z, EBlockType::Air);
		}
		Finish();
	});
}

#endif
