// Biljke (Docs/PLAN_AllBlocks.md, korak 6). Dio 6a: lisce svih drva s udaljenoscu do debla i
// trulenjem, prepisano iz bytecodea LeavesBlock, te sadnice i azaleje kao blokovi (VegetationBlock,
// MangrovePropaguleBlock). Dio 6b: trava, cvijece i dvostruke biljke (nasumicni pomak modela, OffsetType) i
// oko-cvijet po dobu dana (EyeblossomBlock). Pravila opstanka su u CanBlockSurvive, postavljanje u PlaceItemAt,
// a tickovi u VoxelWorldTicks.cpp. Dio AVoxelWorld-a izdvojen u zasebnu datoteku; testovi su u Tests/LeafTest.cpp
// i Tests/PlantTest.cpp.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "EngineUtils.h"
#include "HAL/IConsoleManager.h"
#include "Kismet/GameplayStatics.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	/** LeavesBlock.DECAY_DISTANCE: lisce na toj udaljenosti nema debla u dosegu */
	constexpr int32 GLeafDecayDistance = 7;

	/** timeline/day.json, gameplay/eyeblossom_open: true od ticka 12600, false od 23401 (dan ima 24000) */
	constexpr int64 GEyeblossomOpenFrom = 12600;
	constexpr int64 GEyeblossomOpenUntil = 23401;

	/** Mth.getSeed: (long)(x * 3129871) ^ (long)z * 116129781L ^ (long)y, pa l * l * 42317861L + l * 11L, >> 16 */
	int64 McSeed(int32 X, int32 Y, int32 Z)
	{
		const int64 Start = (int64)(int32)((uint32)X * 3129871u) ^ ((int64)Z * 116129781LL) ^ (int64)Y;
		const uint64 U = (uint64)Start;
		return (int64)(U * U * 42317861ull + U * 11ull) >> 16;
	}

	/** Direction.values(): dolje, gore, sjever, jug, zapad, istok (Minecraftov y je nas Z, sjever -Y) */
	const FIntVector GLeafDirections[6] = {
		FIntVector(0, 0, -1), FIntVector(0, 0, 1), FIntVector(0, -1, 0),
		FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(1, 0, 0)
	};
}

/**
 * voxel.time [ticks] - ispisi ili postavi doba dana u tickovima (kao Minecraftov /time set; 0 jutro, 13000 noc)
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelTimeCmd(
	TEXT("voxel.time"),
	TEXT("Doba dana u tickovima (24000 po danu): bez argumenta ispise, s brojem postavi. Oko-cvijet je otvoren od 12600 do 23401."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				if (Args.Num() > 0)
				{
					It->DayTime = FCString::Atoi64(*Args[0]);
				}
				UE_LOG(LogVoxelBlocks, Log, TEXT("[PLANT] doba dana %lld (u danu %lld)"), It->DayTime, It->DayTime % 24000);
				break;
			}
		}));

FVector AVoxelWorld::GetBlockOffset(const FBlockDefinition& Def, const FIntVector& Pos) const
{
	if (Def.OffsetType == 0)
	{
		return FVector::ZeroVector;
	}
	// BlockBehaviour.Properties.offsetType (provjereno u bytecodeu): seed iz Minecraftovih x i z (nasi X i Y),
	// visina 0; dijeljenje s 15 u floatu, ostalo u doubleu
	const int64 Seed = McSeed(Pos.X, 0, Pos.Y);
	const double MaxHorizontal = Def.MaxHorizontalOffset;
	const auto Horizontal = [MaxHorizontal](int64 Bits)
	{
		return FMath::Clamp(((double)((float)(Bits & 15) / 15.f) - 0.5) * 0.5, -MaxHorizontal, MaxHorizontal);
	};
	const double X = Horizontal(Seed);
	const double Z = Horizontal(Seed >> 8);
	const double Y = Def.OffsetType == 2 ? ((double)((float)((Seed >> 4) & 15) / 15.f) - 1.0) * (double)Def.MaxVerticalOffset : 0.0;
	// Minecraftovi x, y (gore), z su nasi X, Z, Y
	return FVector(X, Z, Y) * BlockSize;
}

bool AVoxelWorld::IsEyeblossomOpenTime() const
{
	const int64 Time = ((DayTime % 24000) + 24000) % 24000;
	return Time >= GEyeblossomOpenFrom && Time < GEyeblossomOpenUntil;
}

void AVoxelWorld::TickEyeblossom(const FIntVector& Pos, EBlockType Type, bool bLongSound)
{
	// EyeblossomBlock.tryChangingState: cvijet koji vec odgovara dobu dana ne radi nista
	const bool bOpen = Type == EBlockType::OpenEyeblossom;
	if (IsEyeblossomOpenTime() == bOpen)
	{
		return;
	}
	SetBlockType(Pos.X, Pos.Y, Pos.Z, bOpen ? EBlockType::ClosedEyeblossom : EBlockType::OpenEyeblossom);

	// Type.transform(): zvuk nove vrste - dugi iz nasumicnog ticka, kratki iz odgodenog
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const TCHAR* Event = bOpen ? (bLongSound ? TEXT("block.eyeblossom.close_long") : TEXT("block.eyeblossom.close"))
		: (bLongSound ? TEXT("block.eyeblossom.open_long") : TEXT("block.eyeblossom.open"));
	float Volume = 1.f;
	float Pitch = 1.f;
	if (USoundBase* Sound = Registry ? Registry->GetEventSound(Event, Volume, Pitch) : nullptr)
	{
		UGameplayStatics::PlaySoundAtLocation(this, Sound, GridToWorld(Pos.X, Pos.Y, Pos.Z), Volume, Pitch);
	}

	// Val: isti cvjetovi (stara vrsta) u kvadru +-3, +-2 (visina), +-3 dobiju odgodeni tick nakon
	// nextIntBetweenInclusive(d * 5, d * 10) tickova, d = udaljenost
	for (int32 DZ = -2; DZ <= 2; DZ++)
	{
		for (int32 DY = -3; DY <= 3; DY++)
		{
			for (int32 DX = -3; DX <= 3; DX++)
			{
				const FIntVector Other = Pos + FIntVector(DX, DY, DZ);
				if (GetBlockTypeAt(Other) == Type)
				{
					const double Distance = FMath::Sqrt((double)(DX * DX + DY * DY + DZ * DZ));
					ScheduleBlockTick(Other, FMath::RandRange((int32)(Distance * 5.0), (int32)(Distance * 10.0)));
				}
			}
		}
	}
}

int32 AVoxelWorld::GetLeafDistanceSource(const FIntVector& Pos) const
{
	// LeavesBlock.getOptionalDistanceAt: oznaka logs daje 0, blok sa svojstvom distance (lisce, ali i
	// skela) svoju vrijednost; getDistanceAt sve ostalo broji kao 7
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (!Registry || Type == EBlockType::Air)
	{
		return GLeafDecayDistance;
	}
	if (Registry->HasBlockTag(Type, TEXT("logs")))
	{
		return 0;
	}
	const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
	const FString Value = Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("distance")) : FString();
	return Value.IsEmpty() ? GLeafDecayDistance : FCString::Atoi(*Value);
}

int32 AVoxelWorld::ComputeLeafDistance(const FIntVector& Pos) const
{
	// LeavesBlock.updateDistance: susjedi redom Direction.values(), staje kad nade deblo
	int32 Distance = GLeafDecayDistance;
	for (const FIntVector& Direction : GLeafDirections)
	{
		Distance = FMath::Min(Distance, GetLeafDistanceSource(Pos + Direction) + 1);
		if (Distance == 1)
		{
			break;
		}
	}
	return Distance;
}

void AVoxelWorld::TickLeaves(const FIntVector& Pos, uint16 State)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(GetBlockTypeAt(Pos)) : nullptr;
	if (!Def)
	{
		return;
	}
	// LeavesBlock.tick: setBlock(updateDistance(state), 3); isto stanje ne mijenja nista
	const uint16 NewState = Def->WithStatePropertyValue(State, TEXT("distance"), FString::FromInt(ComputeLeafDistance(Pos)));
	if (NewState != State)
	{
		SetBlockStateAt(Pos, NewState);
		NotifyNeighborsChanged(Pos);
	}
}

bool AVoxelWorld::IsLeafDecaying(EBlockType Type, uint16 State) const
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	return Def && Def->GetStatePropertyValue(State, TEXT("persistent")) != TEXT("true")
		&& FCString::Atoi(*Def->GetStatePropertyValue(State, TEXT("distance"))) == GLeafDecayDistance;
}
