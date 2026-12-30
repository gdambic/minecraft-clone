// voxel.cubetest: obicne kocke iz Minecrafta (Docs/PLAN_AllBlocks.md, korak 3). Podatke blokova pise
// Scripts/build_block_data.py; test provjerava da ih igra cita i koristi kao Minecraft ([CUBE] u logu).
// Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "Block.h"
#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "FirstPersonCharacter.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "MinecraftClone.h"
#include "Misc/FileHelper.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "LootTable.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

class FCubeTest : public FVoxelTest
{
public:
	FCubeTest() : FVoxelTest(TEXT("[CUBE]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FCubeTest> GCubeTestCommand(
	TEXT("voxel.cubetest"),
	TEXT("Provjeri kocke iz Minecrafta: podatke, os debla, smjer terakote, staklo, guljenje sjekirom i recepte."));

float FCubeTest::Run(const TArray<FString>& Args)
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
	// Najslabija razina alata koja daje plijen, po oznakama incorrect_for_*_tool (needs_*_tool u jaru)
	const auto TierName = [this](EBlockType Type)
	{
		return FString(Registry->HasBlockTag(Type, TEXT("incorrect_for_iron_tool")) ? TEXT("Diamond")
			: Registry->HasBlockTag(Type, TEXT("incorrect_for_stone_tool")) ? TEXT("Iron")
			: Registry->HasBlockTag(Type, TEXT("incorrect_for_wooden_tool")) ? TEXT("Stone") : TEXT("None"));
	};

	// 1. Svaki generirani blok ima definiciju, materijal, predmet, zvucnu grupu i (osim izuzetaka) tablicu plijena
	{
		TArray<TSharedPtr<FJsonValue>> Entries;
		FString Json;
		FFileHelper::LoadFileToString(Json, *(FPaths::ProjectContentDir() / TEXT("Data/Generated/Blocks.json")));
		FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Json), Entries);
		int32 Complete = 0;
		TArray<FString> Missing;
		for (const TSharedPtr<FJsonValue>& Entry : Entries)
		{
			const FString Name = Entry->AsObject()->GetStringField(TEXT("blockType"));
			const int64 Value = StaticEnum<EBlockType>()->GetValueByNameString(Name);
			const FBlockDefinition* Def = Value != INDEX_NONE ? Registry->GetBlockDefinition((EBlockType)Value) : nullptr;
			// Zidnu inacicu (zidni znak) ne postavlja vlastiti predmet nego predmet stojece, kojem je ona wallBlock
			const FItemDefinition* WallItem = Def ? Registry->GetItemDefinition(Def->DropItemType) : nullptr;
			// Blok koji nastaje samo iz drugog bloka (dio 6f): bez predmeta (mladica bambusa, tijelo vrijeze) ili
			// s predmetom koji postavlja drugi blok (stabljika velikog kapljicastog lista)
			const FBlockDefinition* ItemBlock = Def && Def->DropItemType != EItemType::None ? Registry->GetBlockForItem(Def->DropItemType) : nullptr;
			const bool bGrownOnly = Def && Def->PlaceableFromItem == EItemType::None
				&& (Def->DropItemType == EItemType::None || (ItemBlock && ItemBlock->BlockType != Def->BlockType));
			const bool bPlaceable = Def && ((Def->PlaceableFromItem != EItemType::None && Registry->GetItemDefinition(Def->PlaceableFromItem))
				|| (WallItem && WallItem->WallBlock == Def->BlockType) || bGrownOnly);
			const bool bOk = Def && !Def->Material.IsNull() && bPlaceable && Def->SoundGroup != EBlockSoundGroup::None
				&& Registry->GetLootTable(Def->BlockType);
			Complete += bOk ? 1 : 0;
			if (!bOk)
			{
				Missing.Add(Name);
			}
		}
		Check(Entries.Num() > 0 && Complete == Entries.Num(),
			FString::Printf(TEXT("generirani blokovi: potpunih %d od %d%s"), Complete, Entries.Num(),
				Missing.Num() ? *(TEXT(", nepotpuni: ") + FString::Join(Missing, TEXT(", "))) : TEXT("")));
	}

	// 2. Podaci prema registru iz Minecrafta (cvrstoca * 1.5, alat, razina, svjetlo)
	{
		// Alat je oznaka mineable/<alat> (prazno = nijedna), razina kao TierName
		struct FExpect { EBlockType Type; float Time; const TCHAR* Tool; bool bRequires; const TCHAR* Tier; };
		const FExpect Expected[] = {
			{ EBlockType::Obsidian, 75.f, TEXT("pickaxe"), true, TEXT("Diamond") },
			{ EBlockType::DiamondBlock, 7.5f, TEXT("pickaxe"), true, TEXT("Iron") },
			{ EBlockType::StoneBricks, 2.25f, TEXT("pickaxe"), true, TEXT("None") },
			{ EBlockType::Glass, 0.45f, TEXT(""), false, TEXT("None") },
			{ EBlockType::SpruceLog, 3.0f, TEXT("axe"), false, TEXT("None") },
			{ EBlockType::Clay, 0.9f, TEXT("shovel"), false, TEXT("None") },
			{ EBlockType::WhiteWool, 1.2f, TEXT(""), false, TEXT("None") },
		};
		const auto ToolOf = [this](EBlockType Type)
		{
			for (const TCHAR* Tool : { TEXT("pickaxe"), TEXT("axe"), TEXT("shovel") })
			{
				if (Registry->HasBlockTag(Type, FName(FString(TEXT("mineable/")) + Tool)))
				{
					return FString(Tool);
				}
			}
			return FString();
		};
		FString Text;
		bool bAll = true;
		for (const FExpect& E : Expected)
		{
			const FBlockDefinition* Def = Registry->GetBlockDefinition(E.Type);
			const bool bOk = Def && FMath::IsNearlyEqual(Def->TimeToDestroy, E.Time, 1e-3f) && ToolOf(E.Type) == E.Tool
				&& Def->bRequiresTool == E.bRequires && TierName(E.Type) == E.Tier;
			bAll &= bOk;
			Text += FString::Printf(TEXT(" %s %.2f s %s%s;"), *StaticEnum<EBlockType>()->GetNameStringByValue((int64)E.Type),
				Def ? Def->TimeToDestroy : -1.f, Def && Def->bRequiresTool ? TEXT("treba alat ") : TEXT(""),
				Def ? *TierName(E.Type) : TEXT("?"));
		}
		Check(bAll, TEXT("podaci:") + Text);
	}

	// 3. Os stupa: zakret stanja okrece gornju stranicu debla u smjer osi
	{
		const FBlockDefinition* LogDef = Registry->GetBlockDefinition(EBlockType::SpruceLog);
		const auto UpOf = [LogDef](EBlockAxis Axis)
		{
			const FVector Up = LogDef->GetStateTransform(LogDef->SetValue(0, BSP::Axis, Axis), 100.f)
				.GetRotation().RotateVector(FVector::UpVector);
			return FIntVector(FMath::RoundToInt(FMath::Abs(Up.X)), FMath::RoundToInt(FMath::Abs(Up.Y)), FMath::RoundToInt(FMath::Abs(Up.Z)));
		};
		const bool bDefaultY = LogDef && LogDef->GetValue(0, BSP::Axis) == EBlockAxis::Y;
		const FIntVector X = LogDef ? UpOf(EBlockAxis::X) : FIntVector::ZeroValue;
		const FIntVector Y = LogDef ? UpOf(EBlockAxis::Y) : FIntVector::ZeroValue;
		const FIntVector Z = LogDef ? UpOf(EBlockAxis::Z) : FIntVector::ZeroValue;
		Check(bDefaultY && X == FIntVector(1, 0, 0) && Y == FIntVector(0, 0, 1) && Z == FIntVector(0, 1, 0),
			FString::Printf(TEXT("os debla: stanje 0 je axis=%s (y); kraj debla za x %s, y %s, z %s (X, Z gore, Y)"),
				LogDef ? *BSP::GetValueName(BSP::Axis, LogDef->GetValue(0, BSP::Axis)) : TEXT("?"), *X.ToString(), *Y.ToString(), *Z.ToString()));
	}

	const FIntVector PlayerGrid = World->WorldToGridPublic(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 6));
	TArray<FIntVector> Built;

	// 4. Postavljanje debla po kliknutoj stranici (RotatedPillarBlock) i terakote prema igracu
	{
		const FBlockDefinition* LogDef = Registry->GetBlockDefinition(EBlockType::OakLog);
		FString Text;
		bool bAll = LogDef != nullptr;
		struct FCase { FIntVector Face; const TCHAR* Axis; };
		for (const FCase& Case : { FCase{ FIntVector(0, 0, 1), TEXT("y") }, FCase{ FIntVector(1, 0, 0), TEXT("x") },
			FCase{ FIntVector(-1, 0, 0), TEXT("x") }, FCase{ FIntVector(0, 1, 0), TEXT("z") }, FCase{ FIntVector(0, -1, 0), TEXT("z") } })
		{
			World->PlaceItemAt(Base, EItemType::OakLog, Case.Face, FVector(0.3, 0.9, -0.3));
			const FString Axis = LogDef ? BSP::GetValueName(BSP::Axis, LogDef->GetValue(World->GetBlockStateAt(Base), BSP::Axis)) : FString();
			bAll &= World->GetBlockTypeAt(Base) == EBlockType::OakLog && Axis == Case.Axis;
			Text += FString::Printf(TEXT(" %s -> %s (%s);"), *Case.Face.ToString(), *Axis, Case.Axis);
			World->DestroyBlockAt(Base, false);
		}
		Check(bAll, TEXT("deblo po stranici:") + Text);

		const EBlockType Glazed = EBlockType::BlueGlazedTerracotta;
		const FBlockDefinition* GlazedDef = Registry->GetBlockDefinition(Glazed);
		Text.Reset();
		bAll = GlazedDef != nullptr;
		struct FLook { FVector Look; const TCHAR* Facing; };
		for (const FLook& Look : { FLook{ FVector(1, 0, 0), TEXT("west") }, FLook{ FVector(-1, 0, 0), TEXT("east") },
			FLook{ FVector(0, 1, 0), TEXT("north") }, FLook{ FVector(0, -1, 0), TEXT("south") } })
		{
			World->PlaceItemAt(Base, EItemType::BlueGlazedTerracotta, FIntVector(0, 0, 1), Look.Look);
			const FString Facing = GlazedDef ? BSP::GetValueName(BSP::Facing, GlazedDef->GetValue(World->GetBlockStateAt(Base), BSP::Facing)) : FString();
			bAll &= Facing == Look.Facing;
			Text += FString::Printf(TEXT(" pogled %s -> %s (%s);"), *Look.Look.ToCompactString(), *Facing, Look.Facing);
			World->DestroyBlockAt(Base, false);
		}
		Check(bAll, TEXT("glazirana terakota gleda prema igracu:") + Text);
	}

	// 5. Staklo propusta svjetlo baklje, zatamnjeno staklo ne; staklo se ne ispusti bez Silk Toucha
	{
		const FIntVector Torch = Base;
		const FIntVector Glass = Base + FIntVector(1, 0, 0);
		const FIntVector Behind = Base + FIntVector(2, 0, 0);
		World->PlaceBlockAt(Torch + FIntVector(0, 0, -1), EBlockType::Stone);
		Built.Add(Torch + FIntVector(0, 0, -1));
		World->PlaceBlockAt(Torch, EBlockType::Torch);
		Built.Add(Torch);
		World->PlaceBlockAt(Glass, EBlockType::Glass);
		World->FlushLightDirty();
		const int32 ThroughGlass = World->GetBlockLightAt(Behind);
		World->DestroyBlockAt(Glass, false);
		World->PlaceBlockAt(Glass, EBlockType::TintedGlass);
		World->FlushLightDirty();
		const int32 ThroughTinted = World->GetBlockLightAt(Behind);
		// Bez zida svjetlo do Behind stize oko zatamnjenog stakla, zato se gleda samo celija stakla
		const int32 InTinted = World->GetBlockLightAt(Glass);
		World->DestroyBlockAt(Glass, false);

		TArray<FLootDrop> Drops;
		World->GetBlockDrops(EBlockType::Glass, 0, EItemType::None, Drops);
		const bool bGlassFull = World->IsFullCube(EBlockType::Glass);
		Check(ThroughGlass == 12 && InTinted == 0 && Drops.Num() == 0 && !bGlassFull,
			FString::Printf(TEXT("staklo: svjetlo iza stakla %d (12), u zatamnjenom staklu %d (0), iza njega %d; plijen stakla %d (0, samo Silk Touch); puna kocka %s (ne)"),
				ThroughGlass, InTinted, ThroughTinted, Drops.Num(), bGlassFull ? TEXT("da") : TEXT("ne")));
	}

	// 6. Sjekira guli deblo i drvo, zadrzava os; krampa ne guli
	{
		const FIntVector Pos = Base + FIntVector(0, 2, 0);
		const FBlockDefinition* LogDef = Registry->GetBlockDefinition(EBlockType::OakLog);
		const FBlockDefinition* Stripped = Registry->GetBlockDefinition(EBlockType::StrippedOakLog);
		World->PlaceBlockAt(Pos, EBlockType::OakLog, LogDef ? LogDef->SetValue(0, BSP::Axis, EBlockAxis::X) : 0);
		const bool bPickaxe = ItemUseOn(Pos, EItemType::IronPickaxe);
		const bool bAxe = ItemUseOn(Pos, EItemType::StoneAxe);
		const FString Axis = Stripped ? BSP::GetValueName(BSP::Axis, Stripped->GetValue(World->GetBlockStateAt(Pos), BSP::Axis)) : FString();
		const bool bStrippedType = World->GetBlockTypeAt(Pos) == EBlockType::StrippedOakLog;
		const bool bAgain = ItemUseOn(Pos, EItemType::StoneAxe);
		World->DestroyBlockAt(Pos, false);

		// Fokusirani blok (actor): oguljeno deblo odmah ima materijal oguljenog debla
		World->PlaceBlockAt(Pos, EBlockType::OakLog);
		World->PromoteToActor(Pos);
		ItemUseOn(Pos, EItemType::StoneAxe);
		const ABlock* Focused = World->GetBlock(Pos.X, Pos.Y, Pos.Z);
		const UMaterialInterface* FocusedMaterial = Focused && Focused->MeshComponent ? Focused->MeshComponent->GetMaterial(0) : nullptr;
		const UMaterialInstanceDynamic* FocusedMID = Cast<UMaterialInstanceDynamic>(FocusedMaterial);
		const FString FocusedName = FocusedMID && FocusedMID->Parent ? FocusedMID->Parent->GetName() : GetNameSafe(FocusedMaterial);
		Check(Focused && Focused->BlockType == EBlockType::StrippedOakLog && FocusedName == TEXT("MI_StrippedOakLog"),
			FString::Printf(TEXT("guljenje fokusiranog bloka: actor %s, materijal %s (MI_StrippedOakLog)"),
				Focused ? TEXT("postoji") : TEXT("NEMA"), *FocusedName));
		World->DestroyBlockAt(Pos, false);

		World->PlaceBlockAt(Pos, EBlockType::CherryWood);
		ItemUseOn(Pos, EItemType::WoodenAxe);
		const bool bWood = World->GetBlockTypeAt(Pos) == EBlockType::StrippedCherryWood;
		World->DestroyBlockAt(Pos, false);
		Check(!bPickaxe && bAxe && bStrippedType && Axis == TEXT("x") && !bAgain && bWood,
			FString::Printf(TEXT("guljenje: krampa %s, sjekira %s -> %s axis=%s (x), oguljeno opet %s, tresnjino drvo %s"),
				bPickaxe ? TEXT("GULI") : TEXT("ne guli"), bAxe ? TEXT("guli") : TEXT("NE GULI"),
				bStrippedType ? TEXT("StrippedOakLog") : TEXT("?"), *Axis, bAgain ? TEXT("GULI") : TEXT("ne"),
				bWood ? TEXT("oguljeno") : TEXT("NIJE")));
	}

	// 7. Recepti iz jara: sve vrste dasaka, bojanje vune (bez oblika, oznaka), plava boja, kamene cigle
	{
		const EItemType N = EItemType::None;
		const auto Result = [&](const TArray<EItemType>& Grid, int32 Size)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, Size);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *ItemName(Recipe->Result.ItemType), Recipe->Result.Count) : FString(TEXT("nista"));
		};
		const EItemType P = EItemType::SprucePlanks;
		const EItemType S = EItemType::Stick;
		const FString Pickaxe = Result({ P, P, P, N, S, N, N, S, N }, 3);
		const FString Planks = Result({ EItemType::StrippedAcaciaWood, N, N, N }, 2);
		const FString RedWool = Result({ EItemType::WhiteWool, N, EItemType::RedDye, N }, 2);
		const FString Same = Result({ EItemType::RedWool, EItemType::RedDye, N, N }, 2);
		const FString Blue = Result({ N, EItemType::LapisLazuli, N, N }, 2);
		const EItemType St = EItemType::Stone;
		const FString Bricks = Result({ St, St, St, St }, 2);
		const FString Table = Result({ EItemType::CherryPlanks, EItemType::OakPlanks, EItemType::MangrovePlanks, EItemType::BirchPlanks }, 2);
		Check(Pickaxe == TEXT("WoodenPickaxe x1") && Planks == TEXT("AcaciaPlanks x4") && RedWool == TEXT("RedWool x1")
			&& Same == TEXT("nista") && Blue == TEXT("BlueDye x1") && Bricks == TEXT("StoneBricks x4") && Table == TEXT("CraftingTable x1"),
			FString::Printf(TEXT("recepti: krampa od smrekovih dasaka %s, oguljeno bagremovo drvo %s, bijela vuna + crvena boja %s, "
				"crvena vuna + crvena boja %s (nista), lapis %s, cetiri kamena %s, radni stol od cetiri vrste dasaka %s"),
				*Pickaxe, *Planks, *RedWool, *Same, *Blue, *Bricks, *Table));
	}

	// 8. Gorivo iz FuelValues (vanillaBurnTimes): blok ugljena 16000, deblo 300, vuna 100, polica 300
	{
		const auto Burn = [World](EItemType Item) { return World->GetFuelBurnTime(Item); };
		Check(Burn(EItemType::CoalBlock) == 16000 && Burn(EItemType::SpruceLog) == 300 && Burn(EItemType::RedWool) == 100
			&& Burn(EItemType::Bookshelf) == 300 && Burn(EItemType::StoneBricks) == 0,
			FString::Printf(TEXT("gorivo: blok ugljena %d (16000), smrekovo deblo %d (300), crvena vuna %d (100), polica %d (300), kamene cigle %d (0)"),
				Burn(EItemType::CoalBlock), Burn(EItemType::SpruceLog), Burn(EItemType::RedWool), Burn(EItemType::Bookshelf), Burn(EItemType::StoneBricks)));
	}

	for (const FIntVector& Pos : Built)
	{
		World->DestroyBlockAt(Pos, false);
	}
	Finish();
	return 1.0f;
}

#endif
