// voxel.cracktest: kopanje i pukotine ([CRACK] u logu, Docs/PLAN_BlockDamage.md). Headless run nema inputa, pa se
// kopanje simulira: za svaki zadani item iskopa se blok ispod igraca koracima od 1/60 s i za svaku fazu ispise
// "[CRACK] blok=... faza=N", a na kraju "[CRACK] lom t=... (ocekivano ...)". Headless run se nakon testa sam ugasi.
// Primjer: UnrealEditor-Cmd.exe ... -ExecCmds="voxel.cracktest None WoodenPickaxe"

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockMiningComponent.h"
#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"

class FCrackTest : public FVoxelTest
{
public:
	FCrackTest() : FVoxelTest(TEXT("[CRACK]"), LogMinecraftClone) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Iskopaj blok ispod igraca zadanim itemom */
	void MineBelowPlayer(EItemType Item);
};

static TVoxelTestCommand<FCrackTest> GCrackTestCommand(
	TEXT("voxel.cracktest"),
	TEXT("Simuliraj kopanje bloka ispod igraca zadanim itemima i ispisi faze pukotina. Default: None WoodenPickaxe"));

float FCrackTest::Run(const TArray<FString>& Args)
{
	TArray<EItemType> Items;
	const UEnum* Enum = StaticEnum<EItemType>();
	for (const FString& Arg : Args)
	{
		const int64 Value = Enum->GetValueByNameString(Arg);
		if (Value == INDEX_NONE)
		{
			Warn(FString::Printf(TEXT("test: nepoznat item '%s'"), *Arg));
			continue;
		}
		Items.Add(static_cast<EItemType>(Value));
	}
	if (Items.Num() == 0)
	{
		Items = { EItemType::None, EItemType::WoodenPickaxe };
	}

	// Svijet treba vremena za generaciju, a igrac nakon loma pada na
	// sljedeci blok - testovi idu 3 s razmaka
	float Delay = 5.0f;
	for (EItemType Item : Items)
	{
		Schedule(Delay, [this, Item]() { MineBelowPlayer(Item); });
		Delay += 3.0f;
	}
	return Delay;
}

void FCrackTest::MineBelowPlayer(EItemType Item)
{
	AVoxelWorld* World = VoxelWorld.Get();
	AFirstPersonCharacter* P = Player.Get();
	UBlockMiningComponent* Mining = P ? P->FindComponentByClass<UBlockMiningComponent>() : nullptr;
	if (!Mining || !World)
	{
		Warn(TEXT("test: nema igraca, mining komponente ili svijeta"));
		return;
	}

	// Prvi cvrsti blok ispod igraca (blok je centriran na GridToWorld).
	// Ne GetTerrainHeightAt: prethodni test je vrh stupca vec iskopao.
	const FVector Rel = (P->GetActorLocation() - World->GetActorLocation()) / VoxelConstants::BlockSize;
	FIntVector Pos(FMath::RoundToInt(Rel.X), FMath::RoundToInt(Rel.Y), FMath::RoundToInt(Rel.Z));
	EBlockType Type = EBlockType::Air;
	for (int32 Down = 0; Down < 8 && Type == EBlockType::Air; ++Down)
	{
		--Pos.Z;
		Type = World->GetBlockTypeAt(Pos);
	}
	if (Type == EBlockType::Air)
	{
		Warn(FString::Printf(TEXT("test: ispod igraca nema bloka (%s)"), *Pos.ToString()));
		return;
	}

	Log(FString::Printf(TEXT("test: %s na %s, item %s"),
		*UEnum::GetValueAsString(Type), *Pos.ToString(), *UEnum::GetValueAsString(Item)));

	// Kopanje ide sinkrono unutar jednog poziva, pa ga Pick komponente interakcije
	// characterovog Ticka ne moze prekinuti promjenom cilja
	Mining->bLogStages = true;
	Mining->StopMining();
	Mining->SetTarget(Pos);
	Mining->StartMining();

	constexpr float Step = 1.0f / 60.0f;
	bool bBroken = false;
	for (int32 Frame = 0; Frame < 60 * 60 && !bBroken; ++Frame)
	{
		bBroken = Mining->TickMining(Step, Item);
	}

	Mining->StopMining();
	Mining->bLogStages = false;

	if (!bBroken)
	{
		Warn(TEXT("test: blok nije puknuo u 60 s"));
	}
}

#endif
