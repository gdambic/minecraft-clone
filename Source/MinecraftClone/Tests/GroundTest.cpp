// voxel.groundtest: pijesak, snijeg i zemljani put (Docs/PLAN_AllBlocks.md, korak 5) - slojevi snijega, oslonac,
// otapanje, plijen, put lopatom, recepti i pad pijeska ([GROUND] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FallingBlock.h"
#include "FirstPersonCharacter.h"
#include "ItemDrop.h"
#include "LootTable.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"

using namespace VoxelGrid;

class FGroundTest : public FVoxelTest
{
public:
	FGroundTest() : FVoxelTest(TEXT("[GROUND]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FGroundTest> GGroundTestCommand(
	TEXT("voxel.groundtest"),
	TEXT("Provjeri korak 5: pijesak koji pada, slojeve snijega, otapanje i zemljani put."));

float FGroundTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	if (!Player.IsValid() || !Registry.IsValid() || !Recipes)
	{
		Warn(TEXT("test: nema igraca, registryja ili recepata"));
		return 0.f;
	}

	const UEnum* ItemEnum = StaticEnum<EItemType>();
	const auto ItemName = [ItemEnum](EItemType Item) { return ItemEnum->GetNameStringByValue((int64)Item); };
	const FBlockDefinition* Snow = Registry->GetBlockDefinition(EBlockType::Snow);
	const auto SnowLayersAt = [World, Snow](const FIntVector& Pos)
	{
		return World->GetBlockTypeAt(Pos) == EBlockType::Snow && Snow ? FCString::Atoi(*Snow->GetStatePropertyValue(World->GetBlockStateAt(Pos), TEXT("layers"))) : 0;
	};
	const auto Height = [World](const FIntVector& Pos)
	{
		const FBox Box = World->GetBlockOutlineBox(World->GetBlockTypeAt(Pos), World->GetBlockStateAt(Pos));
		return FMath::RoundToInt32((Box.Max.Z / VoxelConstants::BlockSize + 0.5) * 16.0);
	};
	const auto Drops = [World](EBlockType Type, uint16 State, EItemType Tool)
	{
		TArray<FLootDrop> Out;
		World->GetBlockDrops(Type, State, Tool, Out);
		FString Result;
		for (const FLootDrop& Drop : Out)
		{
			Result += FString::Printf(TEXT("%s%s x%d"), Result.IsEmpty() ? TEXT("") : TEXT(", "),
				*StaticEnum<EItemType>()->GetNameStringByValue((int64)Drop.Item), Drop.Count);
		}
		return Result.IsEmpty() ? FString(TEXT("nista")) : Result;
	};

	const FIntVector PlayerGrid = World->WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 3, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	const FIntVector Up(0, 0, 1), Down(0, 0, -1), East(1, 0, 0);
	const FVector LookDown(0.3, 0.1, -0.95);
	TArray<FIntVector> Built;
	const auto Solid = [World, &Built](const FIntVector& Pos, EBlockType Type = EBlockType::Stone, uint16 State = 0)
	{
		World->PlaceBlockAt(Pos, Type, State);
		Built.AddUnique(Pos);
	};

	// 1. Snijeg na kamenu: svaki klik snijegom na gornju stranicu doda sloj (2 piksela po sloju, kolizija
	//    sloj manje); na punom snijegu (8) novi sloj ide u celiju iznad i drzi se
	{
		const FIntVector Pos = Base + Up;
		Solid(Base);
		TArray<FString> Steps;
		World->PlaceItemAt(Pos, EItemType::Snow, Up, LookDown);
		Steps.Add(FString::Printf(TEXT("%d/%d"), SnowLayersAt(Pos), Height(Pos)));
		for (int32 Click = 0; Click < 7; Click++)
		{
			World->PlaceItemAt(Pos + Up, EItemType::Snow, Up, LookDown);
			Steps.Add(FString::Printf(TEXT("%d/%d"), SnowLayersAt(Pos), Height(Pos)));
		}
		World->PlaceItemAt(Pos + Up, EItemType::Snow, Up, LookDown);
		const int32 Above = SnowLayersAt(Pos + Up);
		const uint16 TwoLayers = Snow ? Snow->WithStatePropertyValue(0, TEXT("layers"), TEXT("2")) : 0;
		const uint16 OneLayer = Snow ? Snow->WithStatePropertyValue(0, TEXT("layers"), TEXT("1")) : 0;
		const bool bOneCollision = Snow && Snow->StateCollision.IsValidIndex(OneLayer) && Snow->StateCollision[OneLayer].Num() == 0;
		const float TwoCollisionTop = Snow && Snow->StateCollision.IsValidIndex(TwoLayers) && Snow->StateCollision[TwoLayers].Num() == 1
			? (float)(Snow->StateCollision[TwoLayers][0].Max.Z + 0.5) * 16.f : -1.f;
		Check(FString::Join(Steps, TEXT(" ")) == TEXT("1/2 2/4 3/6 4/8 5/10 6/12 7/14 8/16") && Above == 1 && bOneCollision
			&& FMath::IsNearlyEqual(TwoCollisionTop, 2.f, 0.01f),
			FString::Printf(TEXT("slojevi (slojeva/visina px): %s (1/2 ... 8/16); na punom snijegu iznad %d (1); kolizija 1 sloja %s, 2 sloja do %.0f px (2)"),
				*FString::Join(Steps, TEXT(" ")), Above, bOneCollision ? TEXT("nema") : TEXT("IMA"), TwoCollisionTop));
		World->DestroyBlockAt(Pos + Up, false);
		World->DestroyBlockAt(Pos, false);
	}

	// 2. Oslonac snijega: ne na zbijenom ledu, da na lisce (puna kolizija), ne na donjoj ploci, da na gornjoj
	{
		const auto SnowOn = [&](EBlockType Below, const TCHAR* SlabType, int32 Offset)
		{
			const FIntVector Pos = Base + FIntVector(0, 3 + Offset, 0);
			const FBlockDefinition* BelowDef = Registry->GetBlockDefinition(Below);
			Solid(Pos, Below, SlabType && BelowDef ? BelowDef->WithStatePropertyValue(0, TEXT("type"), SlabType) : 0);
			const bool bPlaced = World->PlaceItemAt(Pos + Up, EItemType::Snow, Up, LookDown);
			World->DestroyBlockAt(Pos + Up, false);
			return bPlaced;
		};
		const bool bIce = SnowOn(EBlockType::PackedIce, nullptr, 0);
		const bool bLeaves = SnowOn(EBlockType::OakLeaves, nullptr, 2);
		const bool bBottomSlab = SnowOn(EBlockType::OakSlab, TEXT("bottom"), 4);
		const bool bTopSlab = SnowOn(EBlockType::OakSlab, TEXT("top"), 6);
		Check(!bIce && bLeaves && !bBottomSlab && bTopSlab,
			FString::Printf(TEXT("oslonac snijega: zbijeni led %s (ne), lisce %s (da), donja ploca %s (ne), gornja ploca %s (da)"),
				bIce ? TEXT("da") : TEXT("ne"), bLeaves ? TEXT("da") : TEXT("ne"), bBottomSlab ? TEXT("da") : TEXT("ne"), bTopSlab ? TEXT("da") : TEXT("ne")));
	}

	// 3. Jedan sloj snijega zamijeni drugi blok (klik na snijeg); vise slojeva ne
	{
		const FIntVector Pos = Base + FIntVector(3, 0, 1);
		Solid(Pos + Down);
		World->PlaceItemAt(Pos, EItemType::Snow, Up, LookDown);
		const bool bReplaced = World->PlaceItemAt(Pos + Up, EItemType::Stone, Up, LookDown) && World->GetBlockTypeAt(Pos) == EBlockType::Stone;
		Built.AddUnique(Pos);
		World->DestroyBlockAt(Pos, false);
		World->PlaceItemAt(Pos, EItemType::Snow, Up, LookDown);
		World->PlaceItemAt(Pos + Up, EItemType::Snow, Up, LookDown);
		World->PlaceItemAt(Pos + Up, EItemType::Stone, Up, LookDown);
		const bool bKept = SnowLayersAt(Pos) == 2 && World->GetBlockTypeAt(Pos + Up) == EBlockType::Stone;
		Built.AddUnique(Pos + Up);
		Check(bReplaced && bKept, FString::Printf(TEXT("zamjena: kamen na 1 sloj %s, na 2 sloja %s"),
			bReplaced ? TEXT("zamijeni snijeg") : TEXT("NE"), bKept ? TEXT("ide iznad") : TEXT("KRIVO")));
		World->DestroyBlockAt(Pos, false);
	}

	// 4. Otapanje (SnowLayerBlock.randomTick): uz svjetlo blokova vise od 11 snijeg nestane, bez plijena
	//    (nema lika koji ga razbija); dalje od baklje ostaje
	{
		const FIntVector Near = Base + FIntVector(6, 0, 1);
		const FIntVector Far = Near + FIntVector(4, 0, 0);
		for (int32 X = 0; X <= 4; X++)
		{
			Solid(Near + Down + FIntVector(X, 0, 0));
		}
		World->PlaceItemAt(Near, EItemType::Snow, Up, LookDown);
		World->PlaceItemAt(Far, EItemType::Snow, Up, LookDown);
		World->PlaceItemAt(Near + East, EItemType::Torch, Up, LookDown);
		Built.AddUnique(Near + East);
		const int32 NearLight = World->GetBlockLightAt(Near);
		const int32 FarLight = World->GetBlockLightAt(Far);
		TSet<AItemDrop*> Seen;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			Seen.Add(*It);
		}
		World->RunRandomBlockTick(Near, World->GetBlockTypeAt(Near), World->GetBlockStateAt(Near));
		World->RunRandomBlockTick(Far, World->GetBlockTypeAt(Far), World->GetBlockStateAt(Far));
		int32 NewDrops = 0;
		for (TActorIterator<AItemDrop> It(World->GetWorld()); It; ++It)
		{
			NewDrops += Seen.Contains(*It) ? 0 : 1;
		}
		Check(NearLight == 13 && World->GetBlockTypeAt(Near) == EBlockType::Air && FarLight <= 11 && SnowLayersAt(Far) == 1 && NewDrops == 0,
			FString::Printf(TEXT("otapanje: uz baklju svjetlo %d (13) snijeg %s, svjetlo %d (<= 11) snijeg %s; ispalo %d (0)"),
				NearLight, World->GetBlockTypeAt(Near) == EBlockType::Air ? TEXT("nestao") : TEXT("OSTAO"), FarLight,
				SnowLayersAt(Far) == 1 ? TEXT("ostao") : TEXT("NESTAO"), NewDrops));
		World->DestroyBlockAt(Far, false);
	}

	// 5. Plijen (tablice iz jara): sloj daje grudu po sloju samo lopatom i samo kad ga razbije lik
	//    (entity_properties); blok snijega 4 grude
	{
		const uint16 Three = Snow ? Snow->WithStatePropertyValue(0, TEXT("layers"), TEXT("3")) : 0;
		const FString Shovel = Drops(EBlockType::Snow, Three, EItemType::WoodenShovel);
		const FString Hand = Drops(EBlockType::Snow, Three, EItemType::None);
		TArray<FLootDrop> Melted;
		World->GetBlockDrops(EBlockType::Snow, Three, EItemType::WoodenShovel, Melted, nullptr, /*bByEntity=*/false);
		const FString Block = Drops(EBlockType::SnowBlock, 0, EItemType::WoodenShovel);
		Check(Shovel == TEXT("Snowball x3") && Melted.Num() == 0 && Block == TEXT("Snowball x4"),
			FString::Printf(TEXT("plijen: 3 sloja lopatom %s (Snowball x3), rukom %s, bez lika %d predmeta (0); blok snijega %s (Snowball x4)"),
				*Shovel, *Hand, Melted.Num(), *Block));
	}

	// 6. Zemljani put: lopata na travi uz zrak iznad; ne odozdo i ne ispod bloka. Blok na putu ga za
	//    jedan tick pretvori u zemlju; put postavljen pod blok odmah je zemlja
	{
		const FIntVector Pos = Base + FIntVector(0, 12, 0);
		Solid(Pos, EBlockType::Grass);
		const bool bFromBelow = World->UseItemOnBlock(Pos, EItemType::WoodenShovel, Down);
		const bool bFlattened = World->UseItemOnBlock(Pos, EItemType::WoodenShovel, Up) && World->GetBlockTypeAt(Pos) == EBlockType::DirtPath;
		const int32 PathHeight = Height(Pos);
		const FIntVector Covered = Pos + East;
		Solid(Covered, EBlockType::Grass);
		Solid(Covered + Up);
		const bool bCoveredStays = !World->UseItemOnBlock(Covered, EItemType::WoodenShovel, Up) && World->GetBlockTypeAt(Covered) == EBlockType::Grass;
		const FIntVector Under = Pos + East * 2;
		Solid(Under + Up);
		Solid(Under + Down);
		World->PlaceItemAt(Under, EItemType::DirtPath, Up, LookDown);
		Built.AddUnique(Under);
		const EBlockType UnderType = World->GetBlockTypeAt(Under);
		Solid(Pos + Up);
		Check(!bFromBelow && bFlattened && PathHeight == 15 && bCoveredStays && UnderType == EBlockType::Dirt,
			FString::Printf(TEXT("put: odozdo %s, odozgo %s, visina %d px (15), ispod bloka %s; put postavljen pod blok %s (Dirt)"),
				bFromBelow ? TEXT("NAPRAVLJEN") : TEXT("ne"), bFlattened ? TEXT("napravljen") : TEXT("NE"), PathHeight,
				bCoveredStays ? TEXT("ne") : TEXT("NAPRAVLJEN"), *StaticEnum<EBlockType>()->GetNameStringByValue((int64)UnderType)));
	}

	// 7. Recepti iz jara: blok snijega od 4 grude, 6 slojeva od 3 bloka, pjescenjak od 4 pijeska; pijesak se tali u staklo
	{
		const EItemType N = EItemType::None;
		const auto Result = [&](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *ItemName(Recipe->Result.ItemType), Recipe->Result.Count) : FString(TEXT("nista"));
		};
		const EItemType B = EItemType::SnowBlock, S = EItemType::Sand;
		const FString SnowBlock = Result({ EItemType::Snowball, EItemType::Snowball, EItemType::Snowball, EItemType::Snowball }, 2);
		const FString Layer = Result({ B, B, B, N, N, N, N, N, N }, 3);
		const FString Sandstone = Result({ S, S, S, S }, 2);
		const bool bGlass = World->CanSmeltItem(EItemType::Sand) && World->CanSmeltItem(EItemType::RedSand);
		Check(SnowBlock == TEXT("SnowBlock x1") && Layer == TEXT("Snow x6") && Sandstone == TEXT("Sandstone x1") && bGlass,
			FString::Printf(TEXT("recepti: 4 grude %s, 3 bloka %s, 4 pijeska %s; pijesak i crveni pijesak u peci %s"),
				*SnowBlock, *Layer, *Sandstone, bGlass ? TEXT("se tale") : TEXT("NE")));
	}

	// 8. Pijesak i crveni pijesak padaju kad nestane oslonca (kao sljunak, FallingBlock)
	const FIntVector SandPos = Base + FIntVector(0, 16, 1);
	Solid(SandPos + Down);
	World->PlaceBlockAt(SandPos, EBlockType::Sand);
	World->PlaceBlockAt(SandPos + East, EBlockType::RedSand);
	Solid(SandPos + East + Down);
	World->DestroyBlockAt(SandPos + Down, false);
	World->DestroyBlockAt(SandPos + East + Down, false);

	const FIntVector Path = Base + FIntVector(0, 12, 0);
	Schedule(0.5f, [this, World, SandPos, East, Path, Built]()
	{
		int32 FallingSand = 0;
		for (TActorIterator<AFallingBlock> It(World->GetWorld()); It; ++It)
		{
			FallingSand += It->GetBlockType() == EBlockType::Sand || It->GetBlockType() == EBlockType::RedSand ? 1 : 0;
		}
		const bool bLeft = World->GetBlockTypeAt(SandPos) == EBlockType::Air && World->GetBlockTypeAt(SandPos + East) == EBlockType::Air;
		Check(bLeft && FallingSand == 2, FString::Printf(TEXT("pijesak bez oslonca: mjesta %s, padaju %d (2)"), bLeft ? TEXT("prazna") : TEXT("ZAUZETA"), FallingSand));
		Check(World->GetBlockTypeAt(Path) == EBlockType::Dirt,
			FString::Printf(TEXT("put pod kamenom nakon ticka: %s (Dirt)"), *StaticEnum<EBlockType>()->GetNameStringByValue((int64)World->GetBlockTypeAt(Path))));
		for (const FIntVector& Pos : Built)
		{
			World->DestroyBlockAt(Pos, false);
		}
		World->DestroyBlockAt(Path, false);
		Finish();
	});
	return 1.0f;
}

#endif
