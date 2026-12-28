// voxel.scaffoldtest: skela (Docs/PLAN_AllBlocks.md, dio 4e2) - udaljenost do oslonca, postavljanje skelom na skelu, rusenje
// bez oslonca i pad, pod pod nogama i igrac koji stoji na tornju i uz Shift se spusta ([SCAFFOLD] u logu). Headless run se nakon
// testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "FallingBlock.h"
#include "FirstPersonCharacter.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "VoxelCharacterMovement.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"

using namespace VoxelGrid;

class FScaffoldTest : public FVoxelTest
{
public:
	FScaffoldTest() : FVoxelTest(TEXT("[SCAFFOLD]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** 6. Kretanje igraca po tornju skele (od 2.5 s) */
	void RunMovement();

	/** Stopala i tlo igraca nakon 1 s na vrhu tornja */
	float StandFeet = 0.f;
	bool bStandGround = false;
};

static TVoxelTestCommand<FScaffoldTest> GScaffoldTestCommand(
	TEXT("voxel.scaffoldtest"),
	TEXT("Provjeri skelu: udaljenost, postavljanje skelom na skelu, lom bez oslonca, pad i pod pod nogama."));

float FScaffoldTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	if (!Player.IsValid() || !Registry.IsValid())
	{
		Warn(TEXT("test: nema igraca ili registryja"));
		return 0.f;
	}

	const FBlockDefinition* Def = Registry->GetBlockDefinition(EBlockType::Scaffolding);
	const auto Describe = [World, Def](const FIntVector& Pos)
	{
		if (World->GetBlockTypeAt(Pos) != EBlockType::Scaffolding || !Def)
		{
			return FString(TEXT("nema"));
		}
		return FString::Printf(TEXT("%s%s"), *Def->GetStatePropertyValue(World->GetBlockStateAt(Pos), TEXT("distance")),
			Def->GetStatePropertyValue(World->GetBlockStateAt(Pos), TEXT("bottom")) == TEXT("true") ? TEXT("b") : TEXT(""));
	};

	const FIntVector PlayerGrid = World->WorldToGridPublic(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), East(1, 0, 0);
	const FVector LookEast(0.95, 0.05, -0.3);
	World->PlaceBlockAt(Base, EBlockType::Stone);

	// 1. Postavljanje: na kamenu 0; skelom na skelu (klik sa strane) toranj raste prema gore; klik na vrh
	//    produzuje vodoravno u smjeru pogleda (udaljenost raste za 1, bottom bez skele ispod). Sedmi
	//    korak jos postavi skelu s udaljenoscu 7 (u Minecraftu ona u sljedecem ticku padne), osmi nista
	World->PlaceItemAt(Base + Up, EItemType::Scaffolding, Up, LookEast);
	World->PlaceItemAt(Base + Up + East, EItemType::Scaffolding, East, LookEast);
	World->PlaceItemAt(Base + Up + East, EItemType::Scaffolding, East, LookEast);
	const FIntVector Top = Base + Up * 3;
	TArray<FString> Row;
	for (int32 Index = 0; Index < 8; Index++)
	{
		World->PlaceItemAt(Top + Up, EItemType::Scaffolding, Up, LookEast);
	}
	for (int32 Index = 0; Index <= 7; Index++)
	{
		Row.Add(Describe(Top + East * Index));
	}
	Row.Add(Describe(Top + East * 8));
	const FString Tower = Describe(Base + Up) + TEXT(" ") + Describe(Base + Up * 2) + TEXT(" ") + Describe(Base + Up * 3);
	Check(Tower == TEXT("0 0 0") && FString::Join(Row, TEXT(" ")) == TEXT("0 1b 2b 3b 4b 5b 6b 7b nema"),
		FString::Printf(TEXT("postavljanje: toranj %s (0 0 0), vodoravno od vrha %s (0 1b 2b 3b 4b 5b 6b 7b nema)"),
			*Tower, *FString::Join(Row, TEXT(" "))));
	// Skela na 7 bi u sljedecem ticku pala; makne se da pad ne smeta ostatku testa
	World->DestroyBlockAt(Top + East * 7, false);

	// 2. Pod pod nogama: na vrhu tornja stoji, uz Shift propada; unutar tornja stoji na vrhu skele
	//    ispod; u skeli bez oslonca (bottom) i uz Shift donja ploca
	{
		const FVector TopCenter = World->GridToWorld(Top.X, Top.Y, Top.Z);
		const float TopZ = (float)TopCenter.Z + VoxelConstants::BlockSize * 0.5f;
		const float BottomZ = (float)TopCenter.Z - VoxelConstants::BlockSize * 0.5f;
		const FVector OnTop(TopCenter.X, TopCenter.Y, TopZ + 2.f);
		const float Stand = World->FindScaffoldingFloorZ(OnTop, 30.f, false, TopZ - 10.f);
		const float Sneak = World->FindScaffoldingFloorZ(OnTop, 30.f, true, TopZ - 10.f);
		const float Inside = World->FindScaffoldingFloorZ(FVector(TopCenter.X, TopCenter.Y, BottomZ + 40.f), 30.f, false, BottomZ - 10.f);
		const FVector Arm = World->GridToWorld(Top.X + 3, Top.Y, Top.Z);
		const float Plate = World->FindScaffoldingFloorZ(FVector(Arm.X, Arm.Y, BottomZ + 20.f), 30.f, true, BottomZ - 10.f);
		Check(FMath::IsNearlyEqual(Stand, TopZ) && Sneak < -1e30f && FMath::IsNearlyEqual(Inside, BottomZ) && FMath::IsNearlyEqual(Plate, BottomZ + VoxelConstants::BlockSize / 8.f),
			FString::Printf(TEXT("pod: na vrhu %.1f (%.1f), uz Shift %s, unutar tornja %.1f (%.1f), u skeli bez oslonca ploca %.1f (%.1f)"),
				Stand, TopZ, Sneak < -1e30f ? TEXT("nema") : TEXT("IMA"), Inside, BottomZ, Plate, BottomZ + VoxelConstants::BlockSize / 8.f));
	}

	// 3. Klik skelom na skelu uz Shift ide u smjeru kliknute stranice (sa strane tornja vodoravno)
	{
		const FIntVector Side = Base + Up * 2;
		World->PlaceItemAt(Side + FIntVector(0, 1, 0), EItemType::Scaffolding, FIntVector(0, 1, 0), FVector(0.05, 0.95, -0.3), nullptr, true);
		Check(Describe(Side + FIntVector(0, 1, 0)) == TEXT("1b"),
			FString::Printf(TEXT("uz Shift sa strane: %s (1b)"), *Describe(Side + FIntVector(0, 1, 0))));
	}

	// 4. Lom oslonca: kad nestane kamena, toranj (0) postane bez oslonca. Skela koja nije bila na 7 se
	//    razbije i ispusti skelu, tick po tick odozdo prema gore i dalje vodoravno
	World->DestroyBlockAt(Base, false);
	Schedule(2.0f, [this, World, Base, Top, Up, East]()
	{
		int32 Left = 0;
		for (int32 Index = 0; Index <= 7; Index++)
		{
			Left += World->GetBlockTypeAt(Top + East * Index) == EBlockType::Scaffolding ? 1 : 0;
		}
		for (int32 Index = 1; Index <= 3; Index++)
		{
			Left += World->GetBlockTypeAt(Base + Up * Index) == EBlockType::Scaffolding ? 1 : 0;
		}
		int32 Drops = 0;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			if (It->ItemType == EItemType::Scaffolding)
			{
				Drops++;
				It->Destroy();
			}
		}
		int32 Falling = 0;
		for (TActorIterator<AFallingBlock> It(World->GetWorld()); It; ++It)
		{
			Falling++;
		}
		Check(Left == 0 && Drops == 10 && Falling == 0,
			FString::Printf(TEXT("bez oslonca nakon 2 s: skela ostalo %d (0), ispalo %d (10), blokova koji padaju %d (0)"), Left, Drops, Falling));

		// 5. Skela koja je vec na 7 (npr. postavljena u nacrtu bez oslonca) pada kao blok
		const FIntVector Lone = Base + FIntVector(0, 4, 4);
		World->SetBlockType(Lone.X, Lone.Y, Lone.Z, EBlockType::Scaffolding);
		World->ScheduleBlockTick(Lone, 1);
		Schedule(0.5f, [this, World, Lone]()
		{
			int32 FallingNow = 0;
			for (TActorIterator<AFallingBlock> It(World->GetWorld()); It; ++It)
			{
				FallingNow += It->GetBlockType() == EBlockType::Scaffolding ? 1 : 0;
			}
			Check(World->GetBlockTypeAt(Lone) != EBlockType::Scaffolding && FallingNow == 1,
				FString::Printf(TEXT("skela na 7: mjesto %s, padajucih skela %d (1)"),
					World->GetBlockTypeAt(Lone) == EBlockType::Scaffolding ? TEXT("ZAUZETO") : TEXT("prazno"), FallingNow));
			RunMovement();
		});
	});
	return 6.0f;
}

void FScaffoldTest::RunMovement()
{
	// 6. Kretanje: igrac spusten iznad tornja od cetiri skele stoji na vrhu; uz Shift propadne u skelu
	//    i spusta se kroz nju (Shift u skeli ne drzi, za razliku od ljestava) brzinom penjalice 300 UU/s
	AVoxelWorld* World = VoxelWorld.Get();
	const FBlockDefinition* Def = Registry.IsValid() ? Registry->GetBlockDefinition(EBlockType::Scaffolding) : nullptr;
	if (!Player.IsValid() || !Def)
	{
		Check(false, TEXT("kretanje: nema igraca ili skele"));
		Finish();
		return;
	}
	const FIntVector PlayerGrid = World->WorldToGridPublic(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y + 6, FMath::Min(PlayerGrid.Z + 20, WorldMaxZ - 12));
	World->PlaceBlockAt(Base, EBlockType::Stone);
	uint16 Stable = Def->WithStatePropertyValue(0, TEXT("distance"), TEXT("0"));
	Stable = Def->WithStatePropertyValue(Stable, TEXT("bottom"), TEXT("false"));
	for (int32 Z = 1; Z <= 4; Z++)
	{
		World->PlaceBlockAt(Base + FIntVector(0, 0, Z), EBlockType::Scaffolding, Stable);
	}
	const FVector TopCenter = World->GridToWorld(Base.X, Base.Y, Base.Z + 4);
	const float TopZ = (float)TopCenter.Z + VoxelConstants::BlockSize * 0.5f;
	const float HalfHeight = Player->GetDefaultHalfHeight();
	Player->SetActorLocation(FVector(TopCenter.X, TopCenter.Y, TopZ + HalfHeight + 30.f), false, nullptr, ETeleportType::TeleportPhysics);
	Player->GetCharacterMovement()->Velocity = FVector::ZeroVector;
	Player->GetCharacterMovement()->SetMovementMode(MOVE_Falling);

	Schedule(1.0f, [this, HalfHeight]()
	{
		if (Player.IsValid())
		{
			StandFeet = (float)Player->GetActorLocation().Z - HalfHeight;
			bStandGround = Player->GetCharacterMovement()->IsMovingOnGround();
			Player->SimulateInput(ESimulatedInput::Descend, true);
		}
	});
	Schedule(1.8f, [this, TopZ, HalfHeight]()
	{
		if (!Player.IsValid())
		{
			return;
		}
		const float Feet = (float)Player->GetActorLocation().Z - HalfHeight;
		const float SpeedZ = (float)Player->GetVelocity().Z;
		const UVoxelCharacterMovement* Move = Cast<UVoxelCharacterMovement>(Player->GetCharacterMovement());
		const bool bClimbing = Move && Move->IsClimbing();
		Player->SimulateInput(ESimulatedInput::Descend, false);
		Check(bStandGround && FMath::Abs(StandFeet - TopZ) < 5.f,
			FString::Printf(TEXT("kretanje: na vrhu tornja stopala %.1f (vrh %.1f), na tlu %s"), StandFeet, TopZ, bStandGround ? TEXT("da") : TEXT("NE")));
		Check(Feet < TopZ - 20.f && bClimbing && FMath::IsNearlyEqual(SpeedZ, -300.f, 5.f),
			FString::Printf(TEXT("kretanje: uz Shift stopala %.1f (ispod %.1f), penjalica %s, brzina %.1f UU/s (-300)"),
				Feet, TopZ - 20.f, bClimbing ? TEXT("da") : TEXT("NE"), SpeedZ));
		Finish();
	});
}

#endif
