// voxel.buildtest [ime]: gradevina po nacrtu (Docs/PLAN_Structures.md, default green-atv) - asseti blokova, obrisi blokova
// koji vise na susjedu i svaki blok na svom mjestu u svom stanju, odmah i nakon 2 s ([BUILD] u logu). Headless run se
// nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelStructure.h"
#include "VoxelWorld.h"

namespace BSP = BlockStateProperties;

class FBuildTest : public FVoxelTest
{
public:
	FBuildTest() : FVoxelTest(TEXT("[BUILD]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;

private:
	/** Svaki blok nacrta stoji na svom mjestu u svom stanju */
	void Verify(const TCHAR* When);

	FVoxelStructure Structure;
	FIntVector Origin = FIntVector::ZeroValue;
};

static TVoxelTestCommand<FBuildTest> GBuildTestCommand(
	TEXT("voxel.buildtest"),
	TEXT("Slozi gradevinu po nacrtu i provjeri svaki blok: voxel.buildtest [ime]."));

float FBuildTest::Run(const TArray<FString>& Args)
{
	constexpr float BlockSize = VoxelConstants::BlockSize;

	AVoxelWorld* World = VoxelWorld.Get();
	const FString Name = Args.Num() > 0 ? Args[0] : FString(VoxelStructure::DefaultName);
	FString Error;
	if (!Registry.IsValid() || !VoxelStructure::Load(Registry.Get(), Name, Structure, Error))
	{
		UE_LOG(LogVoxelBlocks, Error, TEXT("[BUILD] test %s: %s"), *Name, Registry.IsValid() ? *Error : TEXT("nema registryja"));
		Log(TEXT("test GOTOVO: nacrt nije ucitan -> FAIL"));
		return 0.f;
	}

	// 1. Svaki blok nacrta ima mesh i materijal (inace bi bio siva kocka ili nevidljiv)
	World->BuildBlockAssetCache();
	{
		TSet<EBlockType> Types;
		for (const TArray<FStructureBlock>& Layer : Structure.Layers)
		{
			for (const FStructureBlock& Block : Layer)
			{
				Types.Add(Block.Type);
			}
		}
		FString Missing;
		for (const EBlockType Type : Types)
		{
			const FBlockAssets* Assets = World->BlockAssetCache.Find(Type);
			if (!Assets || !Assets->Mesh || !Assets->Material)
			{
				Missing += TEXT(" ") + VoxelStructure::DescribeBlock(Registry.Get(), Type, 0);
			}
		}
		Check(Missing.IsEmpty(), FString::Printf(TEXT("asseti: vrsta blokova %d, bez mesha ili materijala:%s"),
			Types.Num(), Missing.IsEmpty() ? TEXT(" nijedna") : *Missing));
	}

	// 2. Obris bloka koji visi na susjedu dodiruje stranicu celije prema osloncu.
	// Time se provjerava zakret stanja (x pa yaw) i pomak gornje ploce.
	{
		int32 Checked = 0;
		FString Wrong;
		TSet<uint32> Seen;
		for (const TArray<FStructureBlock>& Layer : Structure.Layers)
		{
			for (const FStructureBlock& Block : Layer)
			{
				const FBlockDefinition* Def = Registry->GetBlockDefinition(Block.Type);
				bool bAlreadySeen = false;
				Seen.Add(((uint32)Block.Type << 8) | Block.State, &bAlreadySeen);
				if (!Def || bAlreadySeen)
				{
					continue;
				}

				// Smjer od bloka prema osloncu
				FIntVector Toward = FIntVector::ZeroValue;
				// Blok bez svojstva face ide po facingu, kao zid
				const EAttachFace Face = Def->GetOptionalValue(Block.State, BSP::AttachFace).Get(EAttachFace::Wall);
				switch (Def->Behavior)
				{
				case EBlockBehavior::FaceAttached:
				case EBlockBehavior::Lever:
				case EBlockBehavior::Button:
					Toward = Face == EAttachFace::Floor ? FIntVector(0, 0, -1) : Face == EAttachFace::Ceiling ? FIntVector(0, 0, 1) : Def->GetFacing(Block.State) * -1;
					break;
				case EBlockBehavior::WallSign:
				case EBlockBehavior::WallTorch:
				case EBlockBehavior::RedstoneWallTorch:
					Toward = Def->GetFacing(Block.State) * -1;
					break;
				case EBlockBehavior::Slab:
					Toward = Def->GetValue(Block.State, BSP::SlabType) == ESlabType::Top ? FIntVector(0, 0, 1) : FIntVector(0, 0, -1);
					break;
				default:
					break;
				}
				if (Toward == FIntVector::ZeroValue)
				{
					continue;
				}

				const FBox Box = World->GetBlockOutlineBox(Block.Type, Block.State);
				const FVector Direction(Toward);
				const float Reach = (float)FMath::Max(Box.Min | Direction, Box.Max | Direction);
				const float Far = (float)FMath::Min(Box.Min | Direction, Box.Max | Direction);
				Checked++;
				// Dodiruje stranicu prema osloncu (pola bloka od sredine) i ne ispunjava celiju do suprotne
				if (!FMath::IsNearlyEqual(Reach, BlockSize * 0.5f, 0.5f) || (Far < -BlockSize * 0.5f + 1.f && Def->Behavior != EBlockBehavior::Slab))
				{
					Wrong += FString::Printf(TEXT(" %s (doseg %.1f, drugi kraj %.1f)"), *VoxelStructure::DescribeBlock(Registry.Get(), Block.Type, Block.State), Reach, Far);
				}
				else if (Def->Behavior == EBlockBehavior::Slab && !FMath::IsNearlyEqual(Far, 0.f, 0.5f))
				{
					Wrong += FString::Printf(TEXT(" %s (ploca od %.1f do %.1f)"), *VoxelStructure::DescribeBlock(Registry.Get(), Block.Type, Block.State), Far, Reach);
				}
			}
		}
		Check(Wrong.IsEmpty(), FString::Printf(TEXT("obrisi: provjereno stanja %d, obris ne dodiruje oslonac:%s"),
			Checked, Wrong.IsEmpty() ? TEXT(" nijedan") : *Wrong));
	}

	// 3. Gradnja sloj po sloj, odjednom
	if (!World->FindStructureOrigin(Structure.Size, Origin))
	{
		Check(false, TEXT("mjesto: nema igraca ili gradevina ne stane ispod vrha svijeta"));
		Finish();
		return 0.f;
	}
	Log(FString::Printf(TEXT("test %s (%s): %d x %d x %d, ugao na (%d,%d,%d)"), *Name, *Structure.DisplayName,
		Structure.Size.X, Structure.Size.Y, Structure.Size.Z, Origin.X, Origin.Y, Origin.Z));

	TArray<FStructureBlock> Waiting;
	for (int32 Z = 0; Z < Structure.Layers.Num(); Z++)
	{
		const int32 Placed = VoxelStructure::PlaceLayer(World, Registry.Get(), Origin, Structure.Layers[Z], Waiting);
		Log(FString::Printf(TEXT("sloj %d od %d: blokova u sloju %d, postavljeno %d, ceka oslonac %d"),
			Z + 1, Structure.Layers.Num(), Structure.Layers[Z].Num(), Placed, Waiting.Num()));
	}
	Check(Waiting.Num() == 0, FString::Printf(TEXT("gradnja: blokova %d, nepostavljenih %d (0)"), Structure.NumBlocks(), Waiting.Num()));

	// 4. Svaki blok stoji na svom mjestu u svom stanju - odmah i nakon 2 s
	// (blok bez oslonca otpadne kad mu se promijeni susjed)
	Verify(TEXT("odmah nakon gradnje"));
	const float Duration = 2.f;
	Schedule(Duration, [this]()
	{
		Verify(TEXT("nakon 2 s"));
		Finish();
	});
	return Duration;
}

void FBuildTest::Verify(const TCHAR* When)
{
	AVoxelWorld* World = VoxelWorld.Get();
	int32 Wrong = 0;
	FString Detail;
	for (const TArray<FStructureBlock>& Layer : Structure.Layers)
	{
		for (const FStructureBlock& Block : Layer)
		{
			const FIntVector Pos = Origin + Block.Offset;
			const EBlockType Type = World->GetBlockTypeAt(Pos);
			const uint16 State = World->GetBlockStateAt(Pos);
			if (Type != Block.Type || State != Block.State)
			{
				Wrong++;
				Detail += FString::Printf(TEXT(" (%d,%d,%d) je %s, treba %s;"), Block.Offset.X, Block.Offset.Y, Block.Offset.Z,
					*VoxelStructure::DescribeBlock(Registry.Get(), Type, State), *VoxelStructure::DescribeBlock(Registry.Get(), Block.Type, Block.State));
			}
		}
	}
	Check(Wrong == 0, FString::Printf(TEXT("%s: provjereno blokova %d, krivih %d (0)%s"), When, Structure.NumBlocks(), Wrong, *Detail));
}

#endif
