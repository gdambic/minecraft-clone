// Kompostiste i tegle (Docs/PLAN_AllBlocks.md, korak 7, dio 7d): ComposterBlock (razine 0-8, COMPOSTABLES iz
// Generated/Compostables.json, kostano brasno na vrhu) i FlowerPotBlock (prazna tegla prima biljku, puna je vraca,
// oko-cvijet u tegli se otvara po dobu dana). Prepisano iz bytecodea 1.21.11. Lijevak i komparator (WorldlyContainer,
// getAnalogOutputSignal) cekaju redstone. Dio AVoxelWorld-a izdvojen u zasebnu datoteku; test je u Tests/CompostTest.cpp.

#include "VoxelWorld.h"
#include "ContainerBlock.h"
#include "BlockRegistry.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace BSP = BlockStateProperties;

namespace
{
	/** ComposterBlock.LEVEL: 0-7 puni se, 8 = spremno (READY) */
	constexpr int32 GComposterFullLevel = 7;

	/** RandomSource.nextGaussian (Marsaglia, kao java.util.Random) */
	double ComposterGaussian(FRandomStream& Random)
	{
		double V1, V2, S;
		do
		{
			V1 = 2.0 * Random.FRand() - 1.0;
			V2 = 2.0 * Random.FRand() - 1.0;
			S = V1 * V1 + V2 * V2;
		}
		while (S >= 1.0 || S == 0.0);
		return V1 * FMath::Sqrt(-2.0 * FMath::Loge(S) / S);
	}

	int32 ComposterLevel(const FBlockDefinition& Def, uint16 State)
	{
		return Def.GetOptionalValue(State, BSP::Level).Get(0);
	}
}

bool AVoxelWorld::UseBlockWithItem(FIntVector Pos, EItemType Held, int32& OutConsumed, EItemType& OutReturned)
{
	FInventorySlot Slot;
	Slot.ItemType = Held;
	Slot.Quantity = Held != EItemType::None ? 1 : 0;
	LastGivenItem = EItemType::None;
	const bool bUsed = UseBlock(Pos, Slot, FBlockUseContext());
	OutConsumed = Held != EItemType::None ? 1 - Slot.Quantity : 0;
	OutReturned = LastGivenItem;
	return bUsed;
}

void AVoxelWorld::GiveItemToPlayer(AActor* Player, EItemType Item, const FIntVector& Pos)
{
	UInventoryComponent* Inventory = Player ? Player->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (!Inventory)
	{
		LastGivenItem = Item;
		AItemDrop::SpawnItemDrop(this, Item, GridToWorld(Pos.X, Pos.Y, Pos.Z));
		return;
	}
	// Player.drop: predmet koji ne stane u inventar ispadne ispred igraca
	if (Inventory->AddItem(Item, 1) > 0)
	{
		AItemDrop::SpawnItemDrop(this, Item, Player->GetActorLocation() + Player->GetActorForwardVector() * 50.f);
	}
}

void AVoxelWorld::PlayComposterFill(const FIntVector& Pos, bool bSuccess)
{
	PlayEventSoundAt(Pos, bSuccess ? TEXT("block.composter.fill_success") : TEXT("block.composter.fill"));

	// Visina sadrzaja: SHAPES[razina] u sredini celije je dno do clamp(1 + razina * 2, 2, 16) piksela (spremno kao 7),
	// plus 1/32. Cestice COMPOSTER (HappyVillagerProvider s trajanjem 3 + nextInt(5)) od kuta celije + 0.1875 do
	// + 0.8125 vodoravno i od sadrzaja do vrha bloka; brzina nextGaussian * 0.02 po osi
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(Pos)) : nullptr;
	const int32 Level = Def ? FMath::Min(ComposterLevel(*Def, GetBlockStateAt(Pos)), GComposterFullLevel) : 0;
	const double Height = FMath::Clamp(1 + Level * 2, 2, 16) / 16.0 + 0.03125;
	for (int32 Index = 0; Index < 10; Index++)
	{
		const double VX = ComposterGaussian(ParticleRandom) * 0.02;
		const double VUp = ComposterGaussian(ParticleRandom) * 0.02;
		const double VZ = ComposterGaussian(ParticleRandom) * 0.02;
		// Redom kao u Minecraftu: x, y (nas Z), z (nas Y); Minecraftov kut celije je nase srediste - 0.5
		const double X = Pos.X - 0.5 + 0.1875 + 0.625 * ParticleRandom.FRand();
		const double Z = Pos.Z - 0.5 + Height + ParticleRandom.FRand() * (1.0 - Height);
		const double Y = Pos.Y - 0.5 + 0.1875 + 0.625 * ParticleRandom.FRand();
		AddParticle(2, FVector(X, Y, Z), FVector(VX, VZ, VUp));
		BlockParticles[2].Last().Lifetime = 3 + ParticleRandom.RandRange(0, 4);
	}
}


