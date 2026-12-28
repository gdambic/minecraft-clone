// Kompostiste i tegle (Docs/PLAN_AllBlocks.md, korak 7, dio 7d): ComposterBlock (razine 0-8, COMPOSTABLES iz
// Generated/Compostables.json, kostano brasno na vrhu) i FlowerPotBlock (prazna tegla prima biljku, puna je vraca,
// oko-cvijet u tegli se otvara po dobu dana). Prepisano iz bytecodea 1.21.11. Lijevak i komparator (WorldlyContainer,
// getAnalogOutputSignal) cekaju redstone. Dio AVoxelWorld-a izdvojen u zasebnu datoteku; test je u Tests/CompostTest.cpp.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** ComposterBlock.LEVEL: 0-7 puni se, 8 = spremno (READY) */
	constexpr int32 GComposterReadyLevel = 8;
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
		return FCString::Atoi(*Def.GetStatePropertyValue(State, TEXT("level")));
	}
}

bool AVoxelWorld::UseBlockWithItem(FIntVector Pos, EItemType Held, int32& OutConsumed, EItemType& OutReturned)
{
	OutConsumed = 0;
	OutReturned = EItemType::None;
	const EBlockType Type = GetBlockTypeAt(Pos);
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(Pos);

	if (Def->Behavior == EBlockBehavior::Composter)
	{
		// useItemOn: predmet iz COMPOSTABLES ide u kompostiste dok nije spremno; puno (7) klik potrosi bez predmeta
		const int32 Level = ComposterLevel(*Def, State);
		const float Chance = Held != EItemType::None ? Registry->GetCompostChance(Held) : -1.f;
		if (Level < GComposterReadyLevel && Chance >= 0.f)
		{
			if (Level < GComposterFullLevel)
			{
				PlayComposterFill(Pos, AddCompost(Pos, *Def, State, Chance));
				OutConsumed = 1;
			}
			return true;
		}
		// TRY_WITH_EMPTY_HAND -> useWithoutItem: spremno kompostiste daje kostano brasno, inace klik ide dalje
		if (Level == GComposterReadyLevel)
		{
			ExtractComposterProduce(Pos, *Def, State);
			return true;
		}
		return false;
	}

	if (Def->Behavior == EBlockBehavior::FlowerPot)
	{
		// useItemOn: blok predmeta koji ima teglu (POTTED_BY_CONTENT) ide u praznu teglu; puna tegla klik potrosi
		const EBlockType Plant = Held != EItemType::None ? UInventoryComponent::ItemTypeToBlockType(Held) : EBlockType::Air;
		const EBlockType Potted = Plant != EBlockType::Air ? Registry->GetPottedBlock(Plant) : EBlockType::Air;
		const bool bEmpty = Def->PottedPlant == EBlockType::Air;
		if (Potted != EBlockType::Air)
		{
			if (bEmpty)
			{
				SetBlockType(Pos.X, Pos.Y, Pos.Z, Potted);
				OutConsumed = 1;
			}
			return true;
		}
		// TRY_WITH_EMPTY_HAND -> useWithoutItem: biljka ide igracu, tegla ostane prazna; prazna tegla klik potrosi
		if (!bEmpty)
		{
			OutReturned = UInventoryComponent::BlockTypeToItemType(Def->PottedPlant);
			SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::FlowerPot);
		}
		return true;
	}
	return false;
}

bool AVoxelWorld::AddCompost(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State, float Chance)
{
	const int32 Level = ComposterLevel(Def, State);
	if (!((Level == 0 && Chance > 0.f) || ComposterRandom.FRand() < Chance))
	{
		return false;
	}
	const int32 NewLevel = Level + 1;
	SetBlockStateAt(Pos, Def.WithStatePropertyValue(State, TEXT("level"), FString::FromInt(NewLevel)));
	if (NewLevel == GComposterFullLevel)
	{
		ScheduleBlockTick(Pos, ComposterReadyTicks);
	}
	return true;
}

void AVoxelWorld::PlayComposterFill(const FIntVector& Pos, bool bSuccess)
{
	PlayEventSoundAt(Pos, bSuccess ? TEXT("block.composter.fill_success") : TEXT("block.composter.fill"));

	// Visina sadrzaja: SHAPES[razina] u sredini celije je dno do clamp(1 + razina * 2, 2, 16) piksela (spremno kao 7),
	// plus 1/32. Cestice COMPOSTER (HappyVillagerProvider s trajanjem 3 + nextInt(5)) od kuta celije + 0.1875 do
	// + 0.8125 vodoravno i od sadrzaja do vrha bloka; brzina nextGaussian * 0.02 po osi
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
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
		SpawnBlockParticle(2, FVector(X, Y, Z), FVector(VX, VZ, VUp));
		BlockParticles[2].Last().Lifetime = 3 + ParticleRandom.RandRange(0, 4);
	}
}

void AVoxelWorld::ExtractComposterProduce(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State)
{
	// ItemEntity na kutu celije + (0.5, 1.01, 0.5), pomaknut offsetRandomXZ(random, 0.7)
	const double OffsetX = (ComposterRandom.FRand() - 0.5) * 0.7;
	const double OffsetY = (ComposterRandom.FRand() - 0.5) * 0.7;
	AItemDrop::SpawnItemDrop(this, EItemType::BoneMeal, GridToWorld(Pos.X, Pos.Y, Pos.Z)
		+ FVector(OffsetX, OffsetY, 0.51) * BlockSize);
	SetBlockStateAt(Pos, Def.WithStatePropertyValue(State, TEXT("level"), TEXT("0")));
	PlayEventSoundAt(Pos, TEXT("block.composter.empty"));
}

void AVoxelWorld::TickComposter(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State)
{
	// ComposterBlock.tick: razina 7 prelazi u sljedecu (cycle), uz block.composter.ready
	if (ComposterLevel(Def, State) == GComposterFullLevel)
	{
		SetBlockStateAt(Pos, Def.WithStatePropertyValue(State, TEXT("level"), FString::FromInt(GComposterReadyLevel)));
		PlayEventSoundAt(Pos, TEXT("block.composter.ready"));
	}
}

void AVoxelWorld::TickPottedEyeblossom(const FIntVector& Pos, EBlockType Type)
{
	// FlowerPotBlock.randomTick: tegla s oko-cvijetom koja ne odgovara dobu dana postane suprotna (opposite) i svira
	// dugi zvuk nove vrste (Type.transform().longSwitchSound); vala prema susjedima nema
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || (Def->PottedPlant != EBlockType::OpenEyeblossom && Def->PottedPlant != EBlockType::ClosedEyeblossom))
	{
		return;
	}
	const bool bOpen = Def->PottedPlant == EBlockType::OpenEyeblossom;
	if (IsEyeblossomOpenTime() == bOpen)
	{
		return;
	}
	const EBlockType Opposite = Registry->GetPottedBlock(bOpen ? EBlockType::ClosedEyeblossom : EBlockType::OpenEyeblossom);
	if (Opposite != EBlockType::Air)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, Opposite);
		PlayEventSoundAt(Pos, bOpen ? TEXT("block.eyeblossom.close_long") : TEXT("block.eyeblossom.open_long"));
	}
}
