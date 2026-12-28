// Pravila blokova po Minecraftu (Docs/PLAN_Torches.md): oslonac, opstanak,
// postavljanje iz predmeta i reakcija na promjenu susjeda, te voxel.torchtest.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "Block.h"
#include "BlockMiningComponent.h"
#include "BlockRegistry.h"
#include "BlockSoundLibrary.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "CraftingRecipeRegistry.h"
#include "Engine/HitResult.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"
#include "ToolData.h"
#include "WeaponData.h"
#include "VoxelConstants.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace
{
	const FIntVector GBlockDirections[6] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};

	AVoxelWorld* FindVoxelWorldForRules(UWorld* World)
	{
		for (TActorIterator<AVoxelWorld> It(World); It; ++It)
		{
			return *It;
		}
		return nullptr;
	}
}

/**
 * voxel.torchtest - provjeri baklje ([TORCH] u logu): postavljanje, oslonac,
 * prolaznost, svjetlo i recept. Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelTorchTestCmd(
	TEXT("voxel.torchtest"),
	TEXT("Provjeri postavljanje baklji, njihov oslonac i razine svjetla."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			if (AVoxelWorld* VoxelWorld = World ? FindVoxelWorldForRules(World) : nullptr)
			{
				const float Duration = VoxelWorld->RunTorchTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
			}
		}));

/**
 * voxel.pickaxetest - provjeri krampe ([PICKAXE] u logu): recept svake krampe,
 * sto koja moze pozeti i koliko brzo kopa kamen. Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelPickaxeTestCmd(
	TEXT("voxel.pickaxetest"),
	TEXT("Provjeri recepte krampi, sto koja krampa moze pozeti i brzinu kopanja."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AVoxelWorld* VoxelWorld = World ? FindVoxelWorldForRules(World) : nullptr;
			const UCraftingRecipeRegistry* Recipes = VoxelWorld ? UCraftingRecipeRegistry::Get(VoxelWorld) : nullptr;
			UBlockRegistry* Registry = VoxelWorld ? UBlockRegistry::Get(VoxelWorld) : nullptr;
			if (!Recipes || !Registry)
			{
				UE_LOG(LogVoxelBlocks, Warning, TEXT("[PICKAXE] test: nema svijeta ili registryja"));
				return;
			}

			int32 Failures = 0;
			const auto Check = [&Failures](bool bOk, const FString& What)
			{
				UE_LOG(LogVoxelBlocks, Log, TEXT("[PICKAXE] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
				Failures += bOk ? 0 : 1;
			};
			const UEnum* ItemEnum = StaticEnum<EItemType>();
			const auto NameOf = [ItemEnum](EItemType Item) { return ItemEnum->GetNameStringByValue((int64)Item); };

			// Materijal -> krampa (Minecraftovi recepti: tri komada materijala iznad dva stapa)
			struct FRecipeCase { EItemType Material; EItemType Pickaxe; };
			const FRecipeCase RecipeCases[] = {
				{ EItemType::OakPlanks, EItemType::WoodenPickaxe }, { EItemType::BirchPlanks, EItemType::WoodenPickaxe },
				{ EItemType::Cobblestone, EItemType::StonePickaxe }, { EItemType::CobbledDeepslate, EItemType::StonePickaxe },
				{ EItemType::CopperIngot, EItemType::CopperPickaxe }, { EItemType::IronIngot, EItemType::IronPickaxe },
				{ EItemType::GoldIngot, EItemType::GoldenPickaxe }, { EItemType::Diamond, EItemType::DiamondPickaxe },
			};
			for (const FRecipeCase& Case : RecipeCases)
			{
				const TArray<EItemType> Grid = {
					Case.Material, Case.Material, Case.Material,
					EItemType::None, EItemType::Stick, EItemType::None,
					EItemType::None, EItemType::Stick, EItemType::None };
				const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, 3);
				const FItemDefinition* ItemDef = Registry->GetItemDefinition(Case.Pickaxe);
				Check(Recipe && Recipe->Result.ItemType == Case.Pickaxe && Recipe->Result.Count == 1 && ItemDef
					&& Registry->GetItemIconTexture(Case.Pickaxe) != nullptr,
					FString::Printf(TEXT("recept 3 x %s + 2 x Stick: %s (ocekivano %s), ikona %s"), *NameOf(Case.Material),
						Recipe ? *NameOf(Recipe->Result.ItemType) : TEXT("NEMA recepta"), *NameOf(Case.Pickaxe),
						Registry->GetItemIconTexture(Case.Pickaxe) ? TEXT("postoji") : TEXT("NEDOSTAJE")));
			}

			// Sto koja krampa moze pozeti (ostavlja drop) i koliko joj treba za Stone
			struct FToolCase { EItemType Pickaxe; bool bCoal; bool bIron; bool bDiamond; float StoneSeconds; };
			const FToolCase ToolCases[] = {
				// Stone: 7.5 s golom rukom bez dropa; s krampom 1.5 * 1.5 / brzina, zaokruzeno na tick navise
				{ EItemType::WoodenPickaxe, true, false, false, 1.15f },
				{ EItemType::StonePickaxe, true, true, false, 0.60f },
				{ EItemType::CopperPickaxe, true, true, false, 0.45f },
				{ EItemType::IronPickaxe, true, true, true, 0.40f },
				{ EItemType::GoldenPickaxe, true, false, false, 0.20f },
				{ EItemType::DiamondPickaxe, true, true, true, 0.30f },
			};
			const FBlockDefinition* Stone = Registry->GetBlockDefinition(EBlockType::Stone);
			const auto Harvests = [Registry](EItemType Tool, EBlockType Block)
			{
				const FBlockDefinition* Def = Registry->GetBlockDefinition(Block);
				return Def && UToolDataLibrary::CanHarvest(Tool, Def->ToolClass, Def->bRequiresTool, Def->RequiredToolTier);
			};
			for (const FToolCase& Case : ToolCases)
			{
				const bool bCoal = Harvests(Case.Pickaxe, EBlockType::CoalOre);
				const bool bIron = Harvests(Case.Pickaxe, EBlockType::IronOre);
				const bool bDiamond = Harvests(Case.Pickaxe, EBlockType::DiamondOre);

				// Minecraft: sekunde = cvrstoca * 1.5 / brzina, zaokruzeno navise na tick od 0.05 s
				const float Speed = UToolDataLibrary::GetMiningSpeed(Case.Pickaxe, EToolClass::Pickaxe);
				const float Seconds = Stone ? FMath::CeilToFloat(Stone->TimeToDestroy / Speed / VoxelConstants::TickSeconds - 1e-3f) * VoxelConstants::TickSeconds : -1.f;
				Check(bCoal == Case.bCoal && bIron == Case.bIron && bDiamond == Case.bDiamond && FMath::IsNearlyEqual(Seconds, Case.StoneSeconds, 0.001f),
					FString::Printf(TEXT("%s: ugljen %s, zeljezo %s, dijamant %s; kamen za %.2f s (ocekivano %.2f)"), *NameOf(Case.Pickaxe),
						bCoal ? TEXT("da") : TEXT("ne"), bIron ? TEXT("da") : TEXT("ne"), bDiamond ? TEXT("da") : TEXT("ne"),
						Seconds, Case.StoneSeconds));
			}

			// Izlozba: 5 s nakon starta svaka krampa jos lezi kao drop na tlu
			// (nije propala kroz svijet i igrac je nije pokupio sa svog mjesta)
			TWeakObjectPtr<AVoxelWorld> WeakWorld(VoxelWorld);
			const int32 FailuresSoFar = Failures;
			FTimerHandle ShowcaseHandle;
			World->GetTimerManager().SetTimer(ShowcaseHandle, FTimerDelegate::CreateLambda([WeakWorld, FailuresSoFar, NameOf]()
			{
				AVoxelWorld* W = WeakWorld.Get();
				if (!W)
				{
					return;
				}
				static const EItemType Pickaxes[] = {
					EItemType::WoodenPickaxe, EItemType::StonePickaxe, EItemType::CopperPickaxe,
					EItemType::IronPickaxe, EItemType::GoldenPickaxe, EItemType::DiamondPickaxe
				};
				int32 Missing = 0;
				for (const EItemType Pickaxe : Pickaxes)
				{
					int32 Count = 0;
					float LowestZ = 0.f;
					for (TActorIterator<AItemDrop> It(W->GetWorld()); It; ++It)
					{
						if (It->ItemType == Pickaxe)
						{
							LowestZ = Count == 0 ? It->GetActorLocation().Z : FMath::Min(LowestZ, (float)It->GetActorLocation().Z);
							Count++;
						}
					}
					// Drvena postoji i kao pocetni drop pokraj igraca
					const bool bOk = Count >= 1 && LowestZ > -1000.f;
					Missing += bOk ? 0 : 1;
					UE_LOG(LogVoxelBlocks, Log, TEXT("[PICKAXE] izlozba: %s - dropova %d, najnizi na Z=%.0f -> %s"),
						*NameOf(Pickaxe), Count, LowestZ, bOk ? TEXT("OK") : TEXT("FAIL"));
				}
				const int32 Total = FailuresSoFar + Missing;
				UE_LOG(LogVoxelBlocks, Log, TEXT("[PICKAXE] test GOTOVO: neuspjelih provjera %d -> %s"), Total, Total == 0 ? TEXT("OK") : TEXT("FAIL"));
				if (!GIsEditor)
				{
					FPlatformMisc::RequestExit(false);
				}
			}), 5.0f, false);
		}));

/**
 * voxel.tooltest - provjeri sjekire, lopate i maceve ([TOOL] u logu): recept
 * svakog alata, stetu i brzinu napada, brzinu kopanja i primjerke u izlozbi.
 * Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelToolTestCmd(
	TEXT("voxel.tooltest"),
	TEXT("Provjeri recepte, stetu i brzinu kopanja sjekira, lopata i maceva u svim materijalima."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			AVoxelWorld* VoxelWorld = World ? FindVoxelWorldForRules(World) : nullptr;
			const UCraftingRecipeRegistry* Recipes = VoxelWorld ? UCraftingRecipeRegistry::Get(VoxelWorld) : nullptr;
			UBlockRegistry* Registry = VoxelWorld ? UBlockRegistry::Get(VoxelWorld) : nullptr;
			if (!Recipes || !Registry)
			{
				UE_LOG(LogVoxelBlocks, Warning, TEXT("[TOOL] test: nema svijeta ili registryja"));
				return;
			}

			int32 Failures = 0;
			const auto Check = [&Failures](bool bOk, const FString& What)
			{
				UE_LOG(LogVoxelBlocks, Log, TEXT("[TOOL] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
				Failures += bOk ? 0 : 1;
			};
			const UEnum* ItemEnum = StaticEnum<EItemType>();
			const auto NameOf = [ItemEnum](EItemType Item) { return ItemEnum->GetNameStringByValue((int64)Item); };
			const EItemType N = EItemType::None;
			const EItemType S = EItemType::Stick;

			// Materijal -> alati, s vrijednostima iz Minecrafta. Vrijeme kopanja je
			// cvrstoca * 1.5 / brzina, zaokruzeno navise na tick: sjekira deblo (2.0), lopata zemlju (0.5).
			struct FCase
			{
				EItemType Material; EItemType Axe; EItemType Shovel; EItemType Sword;
				float AxeDamage; float AxeSpeed; float ShovelDamage; float SwordDamage; float LogSeconds; float DirtSeconds;
			};
			const FCase Cases[] = {
				{ EItemType::OakPlanks, EItemType::WoodenAxe, EItemType::WoodenShovel, EItemType::WoodenSword, 7.f, 0.8f, 2.5f, 4.f, 1.50f, 0.40f },
				{ EItemType::BirchPlanks, EItemType::WoodenAxe, EItemType::WoodenShovel, EItemType::WoodenSword, 7.f, 0.8f, 2.5f, 4.f, 1.50f, 0.40f },
				{ EItemType::Cobblestone, EItemType::StoneAxe, EItemType::StoneShovel, EItemType::StoneSword, 9.f, 0.8f, 3.5f, 5.f, 0.75f, 0.20f },
				{ EItemType::CobbledDeepslate, EItemType::StoneAxe, EItemType::StoneShovel, EItemType::StoneSword, 9.f, 0.8f, 3.5f, 5.f, 0.75f, 0.20f },
				{ EItemType::CopperIngot, EItemType::CopperAxe, EItemType::CopperShovel, EItemType::CopperSword, 9.f, 0.8f, 3.5f, 5.f, 0.60f, 0.15f },
				{ EItemType::IronIngot, EItemType::IronAxe, EItemType::IronShovel, EItemType::IronSword, 9.f, 0.9f, 4.5f, 6.f, 0.50f, 0.15f },
				{ EItemType::GoldIngot, EItemType::GoldenAxe, EItemType::GoldenShovel, EItemType::GoldenSword, 7.f, 1.0f, 2.5f, 4.f, 0.25f, 0.10f },
				{ EItemType::Diamond, EItemType::DiamondAxe, EItemType::DiamondShovel, EItemType::DiamondSword, 9.f, 1.0f, 5.5f, 7.f, 0.40f, 0.10f },
			};
			const FBlockDefinition* Log = Registry->GetBlockDefinition(EBlockType::OakLog);
			const FBlockDefinition* Dirt = Registry->GetBlockDefinition(EBlockType::Dirt);
			const auto Seconds = [](const FBlockDefinition* Def, EItemType Tool)
			{
				const float Speed = Def ? UToolDataLibrary::GetMiningSpeed(Tool, Def->ToolClass) : 1.f;
				return Def ? FMath::CeilToFloat(Def->TimeToDestroy / Speed / VoxelConstants::TickSeconds - 1e-3f) * VoxelConstants::TickSeconds : -1.f;
			};
			const auto ResultOf = [&](const TArray<EItemType>& Grid)
			{
				const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, 3);
				return Recipe && Recipe->Result.Count == 1 ? Recipe->Result.ItemType : EItemType::None;
			};

			for (const FCase& Case : Cases)
			{
				const EItemType M = Case.Material;

				// Recepti: sjekira (i zrcalno), lopata, mac
				const EItemType Axe = ResultOf({ M, M, N, M, S, N, N, S, N });
				const EItemType AxeMirrored = ResultOf({ N, M, M, N, S, M, N, S, N });
				const EItemType Shovel = ResultOf({ N, M, N, N, S, N, N, S, N });
				const EItemType Sword = ResultOf({ N, M, N, N, M, N, N, S, N });
				Check(Axe == Case.Axe && AxeMirrored == Case.Axe && Shovel == Case.Shovel && Sword == Case.Sword,
					FString::Printf(TEXT("recepti od %s: sjekira %s, zrcalno %s (%s), lopata %s (%s), mac %s (%s)"), *NameOf(M),
						*NameOf(Axe), *NameOf(AxeMirrored), *NameOf(Case.Axe), *NameOf(Shovel), *NameOf(Case.Shovel), *NameOf(Sword), *NameOf(Case.Sword)));
			}

			TSet<EItemType> Seen;
			for (const FCase& Case : Cases)
			{
				if (Seen.Contains(Case.Axe))
				{
					continue;
				}
				Seen.Add(Case.Axe);

				// Steta, brzina napada, brzina kopanja i ikona
				const FWeaponData AxeWeapon = UWeaponDataLibrary::GetWeaponData(Case.Axe);
				const FWeaponData ShovelWeapon = UWeaponDataLibrary::GetWeaponData(Case.Shovel);
				const FWeaponData SwordWeapon = UWeaponDataLibrary::GetWeaponData(Case.Sword);
				const float LogSeconds = Seconds(Log, Case.Axe);
				const float DirtSeconds = Seconds(Dirt, Case.Shovel);
				const bool bIcons = Registry->GetItemIconTexture(Case.Axe) && Registry->GetItemIconTexture(Case.Shovel) && Registry->GetItemIconTexture(Case.Sword);
				const bool bNumbers = AxeWeapon.Damage == Case.AxeDamage && FMath::IsNearlyEqual(AxeWeapon.AttackSpeed, Case.AxeSpeed, 0.001f)
					&& ShovelWeapon.Damage == Case.ShovelDamage && FMath::IsNearlyEqual(ShovelWeapon.AttackSpeed, 1.0f, 0.001f)
					&& SwordWeapon.Damage == Case.SwordDamage && FMath::IsNearlyEqual(SwordWeapon.AttackSpeed, 1.6f, 0.001f);
				const bool bMining = FMath::IsNearlyEqual(LogSeconds, Case.LogSeconds, 0.001f) && FMath::IsNearlyEqual(DirtSeconds, Case.DirtSeconds, 0.001f)
					// Krivi alat ne pomaze: lopata na deblu i sjekira na zemlji kopaju kao ruka
					&& FMath::IsNearlyEqual(Seconds(Log, Case.Shovel), 3.0f, 0.001f) && FMath::IsNearlyEqual(Seconds(Dirt, Case.Axe), 0.75f, 0.001f);
				Check(bIcons && bNumbers && bMining,
					FString::Printf(TEXT("%s: steta %.1f (%.1f) uz %.1f udaraca/s (%.1f), deblo za %.2f s (%.2f) | %s: steta %.1f (%.1f), zemlja za %.2f s (%.2f) | %s: steta %.1f (%.1f) | ikone %s"),
						*NameOf(Case.Axe), AxeWeapon.Damage, Case.AxeDamage, AxeWeapon.AttackSpeed, Case.AxeSpeed, LogSeconds, Case.LogSeconds,
						*NameOf(Case.Shovel), ShovelWeapon.Damage, Case.ShovelDamage, DirtSeconds, Case.DirtSeconds,
						*NameOf(Case.Sword), SwordWeapon.Damage, Case.SwordDamage, bIcons ? TEXT("postoje") : TEXT("NEDOSTAJU")));
			}

			// Kopanje rukom po Minecraftovoj cvrstoci (cvrstoca * 1.5 s)
			{
				struct FHand { EBlockType Block; float HandSeconds; };
				const FHand Hands[] = {
					{ EBlockType::Dirt, 0.75f }, { EBlockType::Grass, 0.90f }, { EBlockType::Gravel, 0.90f },
					{ EBlockType::OakLog, 3.00f }, { EBlockType::BirchLog, 3.00f }, { EBlockType::OakPlanks, 3.00f },
					{ EBlockType::CraftingTable, 3.75f }, { EBlockType::OakLeaves, 0.30f },
				};
				int32 Wrong = 0;
				FString Detail;
				for (const FHand& Hand : Hands)
				{
					const float Actual = Seconds(Registry->GetBlockDefinition(Hand.Block), EItemType::None);
					if (!FMath::IsNearlyEqual(Actual, Hand.HandSeconds, 0.001f))
					{
						Wrong++;
						Detail += FString::Printf(TEXT(" %s=%.2f(%.2f)"), *StaticEnum<EBlockType>()->GetNameStringByValue((int64)Hand.Block), Actual, Hand.HandSeconds);
					}
				}
				Check(Wrong == 0, FString::Printf(TEXT("kopanje rukom: provjereno %d blokova, krivih %d (0)%s"), (int32)UE_ARRAY_COUNT(Hands), Wrong, *Detail));
			}

			// Izlozba: 5 s nakon starta svaki alat jos lezi kao drop na tlu
			TArray<EItemType> Expected;
			for (const FCase& Case : Cases)
			{
				Expected.AddUnique(Case.Axe);
				Expected.AddUnique(Case.Shovel);
				Expected.AddUnique(Case.Sword);
			}
			TWeakObjectPtr<AVoxelWorld> WeakWorld(VoxelWorld);
			const int32 FailuresSoFar = Failures;
			FTimerHandle ShowcaseHandle;
			World->GetTimerManager().SetTimer(ShowcaseHandle, FTimerDelegate::CreateLambda([WeakWorld, FailuresSoFar, NameOf, Expected]()
			{
				AVoxelWorld* W = WeakWorld.Get();
				if (!W)
				{
					return;
				}
				int32 Missing = 0;
				FString Detail;
				for (const EItemType Tool : Expected)
				{
					int32 Count = 0;
					float LowestZ = 0.f;
					for (TActorIterator<AItemDrop> It(W->GetWorld()); It; ++It)
					{
						if (It->ItemType == Tool)
						{
							LowestZ = Count == 0 ? It->GetActorLocation().Z : FMath::Min(LowestZ, (float)It->GetActorLocation().Z);
							Count++;
						}
					}
					if (Count < 1 || LowestZ <= -1000.f)
					{
						Missing++;
						Detail += TEXT(" ") + NameOf(Tool);
					}
				}
				UE_LOG(LogVoxelBlocks, Log, TEXT("[TOOL] izlozba: alata %d, bez dropa na tlu %d (0)%s -> %s"), Expected.Num(), Missing, *Detail, Missing == 0 ? TEXT("OK") : TEXT("FAIL"));
				const int32 Total = FailuresSoFar + Missing;
				UE_LOG(LogVoxelBlocks, Log, TEXT("[TOOL] test GOTOVO: neuspjelih provjera %d -> %s"), Total, Total == 0 ? TEXT("OK") : TEXT("FAIL"));
				if (!GIsEditor)
				{
					FPlatformMisc::RequestExit(false);
				}
			}), 5.0f, false);
		}));

void AVoxelWorld::SpawnShowcaseItems()
{
	// Showcase je u chunku (0,0); bez njegovih vizuala dropovi ne bi imali na sto pasti
	const FVoxelChunk* Showcase = FindChunk(FIntPoint::ZeroValue);
	if (!Showcase || !Showcase->bVisualsBuilt)
	{
		return;
	}

	// Cetiri reda, svaki drugi stupac i svaki drugi red: krampe na Y = 14, pa
	// sjekire, lopate i macevi. Dovoljno daleko od starta igraca (4, 11) da ih
	// ne pokupi prije nego ih vidi. Redom materijala: drvo, kamen, bakar, zeljezo, zlato, dijamant.
	static const EItemType Rows[4][6] = {
		{ EItemType::WoodenPickaxe, EItemType::StonePickaxe, EItemType::CopperPickaxe,
		  EItemType::IronPickaxe, EItemType::GoldenPickaxe, EItemType::DiamondPickaxe },
		{ EItemType::WoodenAxe, EItemType::StoneAxe, EItemType::CopperAxe,
		  EItemType::IronAxe, EItemType::GoldenAxe, EItemType::DiamondAxe },
		{ EItemType::WoodenShovel, EItemType::StoneShovel, EItemType::CopperShovel,
		  EItemType::IronShovel, EItemType::GoldenShovel, EItemType::DiamondShovel },
		{ EItemType::WoodenSword, EItemType::StoneSword, EItemType::CopperSword,
		  EItemType::IronSword, EItemType::GoldenSword, EItemType::DiamondSword },
	};
	int32 RowY = 14;
	for (const EItemType (&Row)[6] : Rows)
	{
		int32 X = 4;
		for (const EItemType Item : Row)
		{
			const int32 Ground = GetGroundHeightAt(X, RowY);
			AItemDrop::SpawnItemDrop(this, Item, GridToWorld(X, RowY, Ground + 2));
			X += 2;
		}
		RowY += 2;
	}
	// Ploce za gramofon (dio 7e), jaja za stvaranje (dio 7f) i ostali predmeti bez izvora u igri ("showcase": kost, sace)
	// leze u redu Y = 22, jedna do druge
	int32 DiscX = 4;
	if (const UBlockRegistry* Registry = UBlockRegistry::Get(this))
	{
		const UEnum* ItemEnum = StaticEnum<EItemType>();
		for (int32 Index = 0; Index < ItemEnum->NumEnums() - 1; Index++)
		{
			const EItemType Item = (EItemType)ItemEnum->GetValueByIndex(Index);
			const FItemDefinition* Def = Registry->GetItemDefinition(Item);
			// Jaja za stvaranje (dio 7f) takoder nemaju izvor: leze u istom redu iza ploca
			if (Def && (Def->JukeboxSong.IsValid() || Def->SpawnEgg.IsValid() || Def->bShowcase))
			{
				// Strijela (Docs/PLAN_Bow.md) lezi kao 16 komada, da se iz izlozbe moze odmah gadati
				const int32 Count = Def->ArrowDamage > 0.f ? 16 : 1;
				for (int32 Copy = 0; Copy < Count; Copy++)
				{
					AItemDrop::SpawnItemDrop(this, Item, GridToWorld(DiscX, 22, GetGroundHeightAt(DiscX, 22) + 2));
				}
				DiscX++;
			}
		}
	}
	UE_LOG(LogVoxelBlocks, Log, TEXT("VoxelWorld: izlozba predmeta - krampe, sjekire, lopate i macevi u redovima Y=14, 16, 18, 20, X=4..14; ploce, jaja i predmeti bez izvora Y=22, X=4..%d"), DiscX - 1);
}

FTransform AVoxelWorld::GetBlockInstanceTransform(const FIntVector& Pos, EBlockType Type, uint16 State)
{
	const FVector Location = GridToWorld(Pos.X, Pos.Y, Pos.Z);
	if (bStateTransformByType[(uint16)Type])
	{
		UBlockRegistry* Registry = UBlockRegistry::Get(this);
		if (const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr)
		{
			FTransform Result = Def->GetStateTransform(State, BlockSize);
			Result.AddToTranslation(Location + GetBlockOffset(*Def, Pos));
			return Result;
		}
	}
	return FTransform(Location);
}

bool AVoxelWorld::DirtPathCanSurvive(const FIntVector& GridPosition) const
{
	// DirtPathBlock.canSurvive: iznad nije cvrsta tvar (isSolid), ili su iznad vrata ograde
	const FIntVector Above = GridPosition + FIntVector(0, 0, 1);
	const EBlockType AboveType = GetBlockTypeAt(Above);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	return !Registry || !Registry->HasBlockTag(AboveType, TEXT("legacy_solid")) || BehaviorByType[(uint16)AboveType] == EBlockBehavior::FenceGate;
}

bool AVoxelWorld::IsCollisionTopFaceFull(const FIntVector& GridPosition) const
{
	// Block.isFaceFull(getCollisionShape, UP)
	return IsCollisionFaceFull(GridPosition, FIntVector(0, 0, 1));
}

bool AVoxelWorld::IsFaceSturdy(FIntVector GridPosition, FIntVector Face) const
{
	// Minecraft isFaceSturdy: puna kocka je oslonac sa svih strana; lisce
	// (prazan oblik za oslonac) i blokovi bez kolizije nisu ni s jedne
	const EBlockType Type = GetBlockTypeAt(GridPosition);
	if (Type == EBlockType::Air)
	{
		return false;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	return Def && Def->bHasCollision && Def->bSturdy;
}

bool AVoxelWorld::CanSupportCenter(const FIntVector& GridPosition, bool bTop) const
{
	const EBlockType Type = GetBlockTypeAt(GridPosition);
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Type != EBlockType::Air && Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(GridPosition);
	if (Def->StateCenterSupport.IsValidIndex(State))
	{
		return (Def->StateCenterSupport[State] & (bTop ? 2 : 1)) != 0;
	}
	if (IsFaceSturdy(GridPosition, FIntVector(0, 0, bTop ? 1 : -1)))
	{
		return true;
	}
	return bTop ? Def->bHasCollision && Def->bSupportsCenter : Registry->HasBlockTag(Type, TEXT("center_support_down"));
}

bool AVoxelWorld::CanBlockSurvive(EBlockType Type, uint16 State, FIntVector GridPosition) const
{
	switch (BehaviorByType[(uint16)Type])
	{
	case EBlockBehavior::Torch:
	case EBlockBehavior::RedstoneTorch:
	{
		// BaseTorchBlock.canSurvive: canSupportCenter gornje stranice bloka ispod
		// (puna stranica ili SupportType.CENTER, npr. zid i ograda)
		return CanSupportCenter(GridPosition + FIntVector(0, 0, -1), /*bTop=*/true);
	}

	case EBlockBehavior::FaceAttached:
	case EBlockBehavior::Lever:
	case EBlockBehavior::Button:
	{
		// FaceAttachedHorizontalDirectionalBlock.canAttach: cvrsta stranica bloka na
		// koji je gumb ili poluga pricvrscena - ispod (floor), iznad (ceiling) ili iza (wall)
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const FString Face = Def ? Def->GetStatePropertyValue(State, TEXT("face")) : FString();
		const FIntVector Outward = Face == TEXT("floor") ? FIntVector(0, 0, 1)
			: Face == TEXT("ceiling") ? FIntVector(0, 0, -1)
			: Def ? Def->GetFacing(State) : FIntVector::ZeroValue;
		return Outward != FIntVector::ZeroValue && IsFaceSturdy(GridPosition - Outward, Outward);
	}

	case EBlockBehavior::Door:
	{
		// DoorBlock.canSurvive: donja polovica na punoj gornjoj stranici, gornja na donjoj polovici. Ovo pitanje igra
		// postavlja i kad se susjed promijeni, gdje Minecraft zove updateShape: tamo gornja polovica prihvaca bilo koja
		// vrata ispod (instanceof DoorBlock) i zatim postane njihova vrsta (UpdateConnections)
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const FIntVector Below = GridPosition + FIntVector(0, 0, -1);
		if (Def && Def->GetStatePropertyValue(State, TEXT("half")) == TEXT("upper"))
		{
			const EBlockType BelowType = GetBlockTypeAt(Below);
			const FBlockDefinition* BelowDef = BehaviorByType[(uint16)BelowType] == EBlockBehavior::Door ? Registry->GetBlockDefinition(BelowType) : nullptr;
			return BelowDef && BelowDef->GetStatePropertyValue(GetBlockStateAt(Below), TEXT("half")) == TEXT("lower");
		}
		return IsFaceSturdy(Below, FIntVector(0, 0, 1));
	}

	case EBlockBehavior::Ladder:
	{
		// LadderBlock.canSurvive: cvrsta stranica bloka iza ljestava, okrenuta prema njima
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const FIntVector Facing = Def ? Def->GetFacing(State) : FIntVector::ZeroValue;
		return Facing != FIntVector::ZeroValue && IsFaceSturdy(GridPosition - Facing, Facing);
	}

	case EBlockBehavior::Carpet:
		// CarpetBlock.canSurvive: !level.isEmptyBlock(pos.below())
		return GetBlockTypeAt(GridPosition + FIntVector(0, 0, -1)) != EBlockType::Air;

	case EBlockBehavior::Vegetation:
	case EBlockBehavior::MangrovePropagule:
	case EBlockBehavior::Eyeblossom:
	case EBlockBehavior::DoublePlant:
	case EBlockBehavior::FlowerBed:
	{
		// VegetationBlock.canSurvive -> mayPlaceOn(blok ispod): oznaka dirt ili oranica (igra je nema);
		// AzaleaBlock i MangrovePropaguleBlock jos i glina, DryVegetationBlock oznaka dry_vegetation_may_place_on.
		// Viseca sadnica mangrove treba lisce mangrove iznad. DoublePlantBlock.canSurvive: gornja polovica
		// stoji na donjoj iste biljke, donja kao ostale biljke.
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Def)
		{
			return false;
		}
		if (Def->Behavior == EBlockBehavior::MangrovePropagule && Def->GetStatePropertyValue(State, TEXT("hanging")) == TEXT("true"))
		{
			return GetBlockTypeAt(GridPosition + FIntVector(0, 0, 1)) == EBlockType::MangroveLeaves;
		}
		const FIntVector Below = GridPosition + FIntVector(0, 0, -1);
		const EBlockType BelowType = GetBlockTypeAt(Below);
		if (Def->Behavior == EBlockBehavior::DoublePlant && Def->GetStatePropertyValue(State, TEXT("half")) == TEXT("upper"))
		{
			return BelowType == Type && Def->GetStatePropertyValue(GetBlockStateAt(Below), TEXT("half")) == TEXT("lower");
		}
		return Registry->PlantMayPlaceOn(*Def, BelowType);
	}

	case EBlockBehavior::WallSign:
	{
		// WallSignBlock.canSurvive: blok iza znaka je cvrsta tvar (isSolid), ne
		// nuzno puna stranica - znak drzi i na ploci i na drugom znaku
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const FIntVector Facing = Def ? Def->GetFacing(State) : FIntVector::ZeroValue;
		return Facing != FIntVector::ZeroValue && Registry->HasBlockTag(GetBlockTypeAt(GridPosition - Facing), TEXT("legacy_solid"));
	}

	case EBlockBehavior::SnowLayer:
	{
		// SnowLayerBlock.canSurvive: ne na ledu (oznaka snow_layer_cannot_survive_on), uvijek na blatu i
		// medu (snow_layer_can_survive_on), inace na punoj gornjoj stranici kolizije bloka ispod ili na
		// punom snijegu (8 slojeva)
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FIntVector Below = GridPosition + FIntVector(0, 0, -1);
		const EBlockType BelowType = GetBlockTypeAt(Below);
		if (!Registry || Registry->HasBlockTag(BelowType, TEXT("snow_layer_cannot_survive_on")))
		{
			return false;
		}
		if (Registry->HasBlockTag(BelowType, TEXT("snow_layer_can_survive_on")))
		{
			return true;
		}
		if (BehaviorByType[(uint16)BelowType] == EBlockBehavior::SnowLayer)
		{
			return Registry->GetBlockDefinition(BelowType)->GetStatePropertyValue(GetBlockStateAt(Below), TEXT("layers")) == TEXT("8");
		}
		return IsCollisionTopFaceFull(Below);
	}

	case EBlockBehavior::StandingSign:
	{
		// StandingSignBlock.canSurvive: level.getBlockState(pos.below()).isSolid()
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		return Registry && Registry->HasBlockTag(GetBlockTypeAt(GridPosition + FIntVector(0, 0, -1)), TEXT("legacy_solid"));
	}

	case EBlockBehavior::CeilingHangingSign:
	{
		// CeilingHangingSignBlock.canSurvive: isFaceSturdy(above, DOWN, SupportType.CENTER) -
		// puna donja stranica ili njezina sredina (ograda, lanac, drugi viseci znak)
		return CanSupportCenter(GridPosition + FIntVector(0, 0, 1), /*bTop=*/false);
	}

	case EBlockBehavior::LeafLitter:
		// LeafLitterBlock.canSurvive: cvrsta gornja stranica bloka ispod
		return IsFaceSturdy(GridPosition + FIntVector(0, 0, -1), FIntVector(0, 0, 1));

	case EBlockBehavior::HangingRoots:
		// HangingRootsBlock.canSurvive: cvrsta donja stranica bloka iznad
		return IsFaceSturdy(GridPosition + FIntVector(0, 0, 1), FIntVector(0, 0, -1));

	case EBlockBehavior::SporeBlossom:
	{
		// SporeBlossomBlock.canSurvive: Block.canSupportCenter(above, DOWN) - puna donja stranica ili njezina sredina
		// (ograda, lanac); vode nema
		return CanSupportCenter(GridPosition + FIntVector(0, 0, 1), /*bTop=*/false);
	}

	case EBlockBehavior::Lantern:
	{
		// LanternBlock.canSurvive: Block.canSupportCenter bloka u smjeru oslonca - viseci (hanging) donje stranice
		// bloka iznad, stojeci gornje stranice bloka ispod (puna stranica ili njezina sredina, npr. ograda i lanac)
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const bool bHanging = Def && Def->GetStatePropertyValue(State, TEXT("hanging")) == TEXT("true");
		return CanSupportCenter(GridPosition + FIntVector(0, 0, bHanging ? 1 : -1), /*bTop=*/!bHanging);
	}

	case EBlockBehavior::Bell:
	{
		// BellBlock.canSurvive: pod (getConnectedDirection UP) - cvrsta gornja stranica bloka ispod; strop - Block.canSupportCenter
		// donje stranice bloka iznad; zid - cvrsta stranica bloka u smjeru facing (FaceAttachedHorizontalDirectionalBlock.canAttach).
		// Zvono na dva zida BellBlock.updateShape nikad ne rusi (svede ga na jedan zid, GetBellConnectedState), pa ovdje opstaje;
		// postavlja se samo kad oba zida drze
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const FString Attachment = Def ? Def->GetStatePropertyValue(State, TEXT("attachment")) : FString();
		if (Attachment == TEXT("floor"))
		{
			return IsFaceSturdy(GridPosition + FIntVector(0, 0, -1), FIntVector(0, 0, 1));
		}
		if (Attachment == TEXT("ceiling"))
		{
			return CanSupportCenter(GridPosition + FIntVector(0, 0, 1), /*bTop=*/false);
		}
		if (Attachment == TEXT("double_wall"))
		{
			return true;
		}
		const FIntVector Facing = Def ? Def->GetFacing(State) : FIntVector::ZeroValue;
		return Facing != FIntVector::ZeroValue && IsFaceSturdy(GridPosition + Facing, Facing * -1);
	}

	case EBlockBehavior::AmethystCluster:
	{
		// AmethystClusterBlock.canSurvive: blok u smjeru facing.getOpposite() ima cvrstu stranicu facing
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const FIntVector Facing = Def ? Def->GetFacing(State) : FIntVector::ZeroValue;
		return Facing != FIntVector::ZeroValue && IsFaceSturdy(GridPosition - Facing, Facing);
	}

	case EBlockBehavior::HangingMoss:
		// HangingMossBlock.canStayAtPosition: puna stranica bloka iznad (MultifaceBlock.canAttachTo) ili ista mahovina
		return CanMultifaceAttach(GridPosition, FIntVector(0, 0, 1)) || GetBlockTypeAt(GridPosition + FIntVector(0, 0, 1)) == Type;

	case EBlockBehavior::Cocoa:
	{
		// CocoaBlock.canSurvive: u smjeru facing je blok s oznakom jungle_logs
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const FIntVector Facing = Def ? Def->GetFacing(State) : FIntVector::ZeroValue;
		return Facing != FIntVector::ZeroValue && Registry->HasBlockTag(GetBlockTypeAt(GridPosition + Facing), TEXT("jungle_logs"));
	}

	case EBlockBehavior::CaveVines:
	case EBlockBehavior::CaveVinesPlant:
	{
		// GrowingPlantBlock.canSurvive (rast prema dolje): iznad je vrh ili tijelo vrijeze ili cvrsta donja stranica
		// (canAttachTo spiljskih vrijeza je uvijek true)
		const FIntVector Above = GridPosition + FIntVector(0, 0, 1);
		const EBlockBehavior AboveBehavior = BehaviorByType[(uint16)GetBlockTypeAt(Above)];
		return AboveBehavior == EBlockBehavior::CaveVines || AboveBehavior == EBlockBehavior::CaveVinesPlant
			|| IsFaceSturdy(Above, FIntVector(0, 0, -1));
	}

	case EBlockBehavior::Bamboo:
	case EBlockBehavior::BambooSapling:
	{
		// BambooStalkBlock i BambooSaplingBlock.canSurvive: ispod je blok s oznakom bamboo_plantable_on
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		return Registry && Registry->HasBlockTag(GetBlockTypeAt(GridPosition + FIntVector(0, 0, -1)), TEXT("bamboo_plantable_on"));
	}

	case EBlockBehavior::BigDripleaf:
	case EBlockBehavior::BigDripleafStem:
	{
		// BigDripleafBlock.canSurvive: ispod je list, stabljika ili oznaka big_dripleaf_placeable.
		// BigDripleafStemBlock.canSurvive: ispod stabljika ili ta oznaka, a iznad stabljika ili list
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const EBlockType BelowType = GetBlockTypeAt(GridPosition + FIntVector(0, 0, -1));
		const EBlockBehavior BelowBehavior = BehaviorByType[(uint16)BelowType];
		const bool bPlaceable = Registry && Registry->HasBlockTag(BelowType, TEXT("big_dripleaf_placeable"));
		if (BehaviorByType[(uint16)Type] == EBlockBehavior::BigDripleaf)
		{
			return bPlaceable || BelowBehavior == EBlockBehavior::BigDripleaf || BelowBehavior == EBlockBehavior::BigDripleafStem;
		}
		const EBlockBehavior AboveBehavior = BehaviorByType[(uint16)GetBlockTypeAt(GridPosition + FIntVector(0, 0, 1))];
		return (bPlaceable || BelowBehavior == EBlockBehavior::BigDripleafStem)
			&& (AboveBehavior == EBlockBehavior::BigDripleafStem || AboveBehavior == EBlockBehavior::BigDripleaf);
	}

	case EBlockBehavior::Multiface:
	case EBlockBehavior::Vine:
	case EBlockBehavior::MossyCarpet:
	{
		// VineBlock.canSurvive: nakon getUpdatedState ostaje ijedna stranica. MultifaceBlock.updateShape skida
		// stranicu bez oslonca i bez stranica postaje zrak. MossyCarpetBlock: tepih s dnom stoji na bloku koji nije
		// zrak, bez dna na tepihu s dnom (canSurvive), a bez ijedne stranice nestaje (updateShape)
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Def)
		{
			return false;
		}
		if (Def->Behavior == EBlockBehavior::MossyCarpet)
		{
			const FIntVector Below = GridPosition + FIntVector(0, 0, -1);
			const EBlockType BelowType = GetBlockTypeAt(Below);
			const bool bOnGround = Def->GetStatePropertyValue(State, TEXT("bottom")) == TEXT("true") ? BelowType != EBlockType::Air
				: BelowType == Type && Def->GetStatePropertyValue(GetBlockStateAt(Below), TEXT("bottom")) == TEXT("true");
			if (!bOnGround)
			{
				return false;
			}
		}
		return HasAnyFace(*Def, GetFacesUpdatedState(*Def, GridPosition, State));
	}

	case EBlockBehavior::WallTorch:
	case EBlockBehavior::RedstoneWallTorch:
	{
		// WallTorchBlock.canSurvive: stranica bloka iza baklje, okrenuta prema njoj
		const UBlockRegistry* Registry = UBlockRegistry::Get(this);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		const FIntVector Facing = Def ? Def->GetFacing(State) : FIntVector::ZeroValue;
		return Facing != FIntVector::ZeroValue && IsFaceSturdy(GridPosition - Facing, Facing);
	}

	default:
		return true;
	}
}

void AVoxelWorld::NotifyNeighborsChanged(const FIntVector& Pos)
{
	for (const FIntVector& Direction : GBlockDirections)
	{
		const FIntVector Neighbor = Pos + Direction;
		const EBlockType Type = GetBlockTypeAt(Neighbor);
		if (Type == EBlockType::Air || BehaviorByType[(uint16)Type] == EBlockBehavior::None)
		{
			continue;
		}
		// Viseca mahovina, vrijeze, bambus i stabljika lista bez oslonca samo zakazu tick (OnNeighborChangedForTicks),
		// a tick ih razbije
		if (!BreaksOnScheduledTick(BehaviorByType[(uint16)Type]) && !CanBlockSurvive(Type, GetBlockStateAt(Neighbor), Neighbor))
		{
			DestroyBlockAt(Neighbor, /*bDropItems=*/true);
			continue;
		}
		UpdateConnections(Neighbor);
		OnNeighborChangedForTicks(Neighbor, Type, Pos);
	}
}

bool AVoxelWorld::PlaceItemAt(FIntVector GridPosition, EItemType Item, FIntVector ClickedFace, FVector LookDirection,
	const FVector* HitLocation, bool bSecondaryUse)
{
	// BlockPlaceContext: kliknuti blok koji se moze zamijeniti (trava) predmet zauzme sam (replaceClicked)
	const FIntVector ClickedPos = GridPosition - ClickedFace;
	const bool bReplacingClicked = ClickedFace != FIntVector::ZeroValue && IsReplaceableFor(ClickedPos, Item, bSecondaryUse);
	if (bReplacingClicked)
	{
		GridPosition = ClickedPos;
	}

	// BlockItem.place: zamjenjiv blok na ciljnoj celiji predmet prepise, bez plijena. Podaci se
	// prije pokusaja obrisu bez obavijesti susjedima, pa neuspjelo postavljanje ne mijenja nista.
	// Isti blok koji predmet dopunjuje (komad latica, stranica lisaja) ostaje: getStateForPlacement ga cita.
	if (!IsReplaceableFor(GridPosition, Item, bSecondaryUse) || IsMergingPlacement(GridPosition, Item, bSecondaryUse))
	{
		return PlaceItemInCell(GridPosition, Item, ClickedFace, LookDirection, HitLocation, bSecondaryUse, bReplacingClicked);
	}
	const EBlockType OldType = GetBlockTypeAt(GridPosition);
	const uint16 OldState = GetBlockStateAt(GridPosition);
	ABlock* OldActor = Blocks.FindRef(GridPosition);
	SetBlockData(GridPosition, EBlockType::Air, /*bMarkModified=*/true);
	RemoveBlockInstance(GridPosition);
	if (PlaceItemInCell(GridPosition, Item, ClickedFace, LookDirection, HitLocation, bSecondaryUse, bReplacingClicked))
	{
		if (OldActor && Blocks.FindRef(GridPosition) == OldActor)
		{
			Blocks.Remove(GridPosition);
			OldActor->Destroy();
		}
		return true;
	}
	SetBlockData(GridPosition, OldType, /*bMarkModified=*/true, OldState);
	if (!OldActor)
	{
		AddBlockInstance(GridPosition, OldType);
	}
	return false;
}

FIntVector AVoxelWorld::GetPlacePosition(const FIntVector& Clicked, const FIntVector& ClickedFace, EItemType Item) const
{
	return IsReplaceableFor(Clicked, Item) ? Clicked : Clicked + ClickedFace;
}

bool AVoxelWorld::IsReplaceableFor(const FIntVector& Pos, EItemType Item, bool bSecondaryUse) const
{
	// BlockBehaviour.canBeReplaced(context): canBeReplaced stanja i predmet u ruci nije predmet tog bloka.
	// Snijeg je zamjenjiv samo s jednim slojem i ima svoje pravilo u PlaceItemInCell.
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type == EBlockType::Air || BehaviorByType[(uint16)Type] == EBlockBehavior::SnowLayer)
	{
		return false;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(Pos);
	switch (Def->Behavior)
	{
	case EBlockBehavior::FlowerBed:
	case EBlockBehavior::LeafLitter:
	{
		// SegmentableBlock.canBeReplaced: bez Shifta predmet istog bloka dodaje komad dok ih nije cetiri
		const TCHAR* Amount = Def->Behavior == EBlockBehavior::FlowerBed ? TEXT("flower_amount") : TEXT("segment_amount");
		if (!bSecondaryUse && Def->PlaceableFromItem == Item && FCString::Atoi(*Def->GetStatePropertyValue(State, Amount)) < 4)
		{
			return true;
		}
		break;
	}

	case EBlockBehavior::Multiface:
	{
		// MultifaceBlock.canBeReplaced: drugi predmet uvijek, isti dok ima slobodnu stranicu (hasAnyVacantFace)
		if (Def->PlaceableFromItem != Item)
		{
			return true;
		}
		for (const TCHAR* Name : { TEXT("down"), TEXT("up"), TEXT("north"), TEXT("south"), TEXT("west"), TEXT("east") })
		{
			if (Def->GetStatePropertyValue(State, Name) != TEXT("true"))
			{
				return true;
			}
		}
		return false;
	}

	case EBlockBehavior::Vine:
	{
		// VineBlock.canBeReplaced: kliknuta celija je povijusa s manje od pet stranica (bilo koji predmet)
		int32 Faces = 0;
		for (const TCHAR* Name : { TEXT("up"), TEXT("north"), TEXT("east"), TEXT("south"), TEXT("west") })
		{
			Faces += Def->GetStatePropertyValue(State, Name) == TEXT("true") ? 1 : 0;
		}
		return Faces < 5;
	}

	default:
		break;
	}
	return Def->bReplaceable && Def->PlaceableFromItem != Item;
}

bool AVoxelWorld::PlaceItemInCell(FIntVector GridPosition, EItemType Item, FIntVector ClickedFace, FVector LookDirection,
	const FVector* HitLocation, bool bSecondaryUse, bool bReplacingClicked)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* BlockDef = Registry ? Registry->GetBlockForItem(Item) : nullptr;
	if (!BlockDef)
	{
		return false;
	}

	// BlockPlaceContext.getNearestLookingDirections: 6 smjerova od najblizeg
	// pogledu do najdaljeg, pa smjer suprotan kliknutoj stranici na prvo mjesto
	TArray<FIntVector> Directions(GBlockDirections, 6);
	const FVector Look = LookDirection.GetSafeNormal();
	Directions.Sort([&Look](const FIntVector& A, const FIntVector& B)
	{
		return (FVector(A) | Look) > (FVector(B) | Look);
	});
	// Kad zamjenjuje kliknuti blok, poredak ostaje samo po pogledu (BlockPlaceContext.getNearestLookingDirections)
	const FIntVector Behind = ClickedFace * -1;
	if (!bReplacingClicked && ClickedFace != FIntVector::ZeroValue && Directions.Remove(Behind) > 0)
	{
		Directions.Insert(Behind, 0);
	}

	// Vodoravni smjer u kojem igrac gleda
	const FIntVector Horizontal = FMath::Abs(LookDirection.X) >= FMath::Abs(LookDirection.Y)
		? FIntVector(LookDirection.X >= 0. ? 1 : -1, 0, 0)
		: FIntVector(0, LookDirection.Y >= 0. ? 1 : -1, 0);

	// SnowLayerBlock.canBeReplaced: snijeg na snijegu dodaje sloj (na kliknutom snijegu samo klikom
	// na gornju stranicu); jedan sloj snijega zamijeni bilo koji drugi blok
	{
		const FIntVector Clicked = bReplacingClicked ? GridPosition : GridPosition - ClickedFace;
		const auto SnowLayers = [this, Registry](const FIntVector& At)
		{
			const EBlockType AtType = GetBlockTypeAt(At);
			return BehaviorByType[(uint16)AtType] == EBlockBehavior::SnowLayer
				? FCString::Atoi(*Registry->GetBlockDefinition(AtType)->GetStatePropertyValue(GetBlockStateAt(At), TEXT("layers"))) : 0;
		};
		if (BlockDef->Behavior == EBlockBehavior::SnowLayer)
		{
			// SnowLayerBlock.getStateForPlacement: snijeg na mjestu snijega dobiva sloj vise (najvise 8)
			const FIntVector Target = ClickedFace.Z > 0 && SnowLayers(Clicked) > 0 && SnowLayers(Clicked) < 8 ? Clicked
				: SnowLayers(GridPosition) > 0 && SnowLayers(GridPosition) < 8 ? GridPosition : FIntVector(INT32_MAX);
			if (Target.X != INT32_MAX)
			{
				const FString NewLayers = FString::FromInt(FMath::Min(8, SnowLayers(Target) + 1));
				if (!SetBlockStateAt(Target, BlockDef->WithStatePropertyValue(GetBlockStateAt(Target), TEXT("layers"), NewLayers)))
				{
					return false;
				}
				UBlockSoundLibrary::PlayBlockSound(this, BlockDef->BlockType, EBlockSoundEvent::Place, GridToWorld(Target.X, Target.Y, Target.Z));
				NotifyNeighborsChanged(Target);
				return true;
			}
		}
		else
		{
			const FIntVector Replace = ClickedFace != FIntVector::ZeroValue && SnowLayers(Clicked) == 1 ? Clicked
				: SnowLayers(GridPosition) == 1 ? GridPosition : FIntVector(INT32_MAX);
			if (Replace.X != INT32_MAX)
			{
				const uint16 SnowState = GetBlockStateAt(Replace);
				const EBlockType SnowType = GetBlockTypeAt(Replace);
				SetBlockType(Replace.X, Replace.Y, Replace.Z, EBlockType::Air);
				if (PlaceItemAt(Replace, Item, ClickedFace, LookDirection, HitLocation, bSecondaryUse))
				{
					return true;
				}
				SetBlockType(Replace.X, Replace.Y, Replace.Z, SnowType, SnowState);
				return false;
			}
		}
	}

	if (BlockDef->Behavior == EBlockBehavior::DirtPath && !DirtPathCanSurvive(GridPosition))
	{
		// DirtPathBlock.getStateForPlacement: pod cvrstom tvari se postavi zemlja
		return PlaceBlockAt(GridPosition, EBlockType::Dirt);
	}

	if (BlockDef->Behavior == EBlockBehavior::Scaffolding)
	{
		// ScaffoldingBlockItem.updatePlacementContext (provjereno u bytecodeu): klik skelom na skelu
		// trazi prvo slobodno mjesto od kliknute skele prema gore, ili vodoravno u smjeru pogleda kad
		// se klikne gornja stranica; uz Shift u smjeru kliknute stranice. Vodoravno najvise 7 koraka.
		const EBlockType Type = BlockDef->BlockType;
		FIntVector Target = GridPosition;
		const FIntVector Clicked = bReplacingClicked ? GridPosition : GridPosition - ClickedFace;
		if (ClickedFace != FIntVector::ZeroValue && GetBlockTypeAt(Clicked) == Type)
		{
			const FIntVector Direction = bSecondaryUse ? ClickedFace : ClickedFace.Z > 0 ? Horizontal : FIntVector(0, 0, 1);
			FIntVector Cursor = Clicked + Direction;
			bool bFound = false;
			for (int32 Steps = 0; Steps < 7 && IsValidZ(Cursor.Z);)
			{
				const EBlockType At = GetBlockTypeAt(Cursor);
				if (At != Type)
				{
					bFound = At == EBlockType::Air;
					break;
				}
				Cursor += Direction;
				Steps += Direction.Z == 0 ? 1 : 0;
			}
			if (!bFound)
			{
				return false;
			}
			Target = Cursor;
		}
		else if (GetScaffoldingDistance(GridPosition) == 7)
		{
			// Skela bez oslonca u dosegu se ne postavlja
			return false;
		}
		// ScaffoldingBlock.getStateForPlacement; predmet ne trazi canSurvive (mustSurvive je false)
		const int32 Distance = GetScaffoldingDistance(Target);
		uint16 State = BlockDef->WithStatePropertyValue(0, TEXT("distance"), FString::FromInt(Distance));
		State = BlockDef->WithStatePropertyValue(State, TEXT("bottom"), IsScaffoldingBottom(Target, Distance) ? TEXT("true") : TEXT("false"));
		return PlaceBlockAt(Target, Type, State);
	}

	const FItemDefinition* ItemDef = Registry->GetItemDefinition(Item);
	const EBlockType WallType = ItemDef ? ItemDef->WallBlock : EBlockType::Air;
	const FBlockDefinition* WallDef = WallType != EBlockType::Air ? Registry->GetBlockDefinition(WallType) : nullptr;
	if (!WallDef)
	{
		EBlockType Type = BlockDef->BlockType;
		uint16 State = 0;
		switch (BlockDef->Behavior)
		{
		case EBlockBehavior::Furnace:
			// AbstractFurnaceBlock.getStateForPlacement: prednja stranica gleda
			// suprotno od vodoravnog smjera u kojem igrac gleda, dakle prema njemu
			State = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal * -1));
			break;

		case EBlockBehavior::Door:
		{
			// DoorBlock.getStateForPlacement: iznad mora biti mjesta; facing = smjer pogleda,
			// sarka po getHinge; setPlacedBy postavi gornju polovicu
			const FIntVector Above = GridPosition + FIntVector(0, 0, 1);
			if (!IsValidZ(Above.Z) || GetBlockTypeAt(Above) != EBlockType::Air)
			{
				return false;
			}
			State = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal));
			State = BlockDef->WithStatePropertyValue(State, TEXT("hinge"), IsDoorHingeRight(GridPosition, Horizontal, HitLocation) ? TEXT("right") : TEXT("left"));
			State = BlockDef->WithStatePropertyValue(State, TEXT("half"), TEXT("lower"));
			if (!PlaceBlockAt(GridPosition, Type, State))
			{
				return false;
			}
			return PlaceBlockAt(Above, Type, BlockDef->WithStatePropertyValue(State, TEXT("half"), TEXT("upper")));
		}

		case EBlockBehavior::DoublePlant:
		{
			// DoublePlantBlock.getStateForPlacement: celija iznad mora biti zamjenjiva (zrak, trava);
			// setPlacedBy postavi gornju polovicu preko onoga sto je ondje. Mali kapljicasti list
			// (SmallDripleafBlock) gleda prema igracu, a gornja polovica preuzme smjer
			const FIntVector Above = GridPosition + FIntVector(0, 0, 1);
			if (!IsValidZ(Above.Z) || (GetBlockTypeAt(Above) != EBlockType::Air && !IsReplaceableFor(Above, Item)))
			{
				return false;
			}
			const uint16 Facing = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal * -1));
			if (!CanBlockSurvive(Type, BlockDef->WithStatePropertyValue(Facing, TEXT("half"), TEXT("lower")), GridPosition)
				|| !PlaceBlockAt(GridPosition, Type, BlockDef->WithStatePropertyValue(Facing, TEXT("half"), TEXT("lower"))))
			{
				return false;
			}
			if (GetBlockTypeAt(Above) != EBlockType::Air)
			{
				SetBlockData(Above, EBlockType::Air, /*bMarkModified=*/true);
				RemoveBlockInstance(Above);
				if (ABlock* Actor = Blocks.FindRef(Above))
				{
					Blocks.Remove(Above);
					Actor->Destroy();
				}
			}
			return PlaceBlockAt(Above, Type, BlockDef->WithStatePropertyValue(Facing, TEXT("half"), TEXT("upper")));
		}

		case EBlockBehavior::Cocoa:
		case EBlockBehavior::CaveVines:
		case EBlockBehavior::Bamboo:
		case EBlockBehavior::BigDripleaf:
		{
			// getStateForPlacement moze dati drugi blok (bambus na podlozi postavi mladicu, vrijeza iznad vrijeze tijelo);
			// BlockItem.canPlace trazi opstanak tog bloka
			EBlockType PlacedType = Type;
			uint16 PlacedState = 0;
			if (!GetCavePlantPlacement(*BlockDef, GridPosition, Directions, Horizontal, PlacedType, PlacedState)
				|| !CanBlockSurvive(PlacedType, PlacedState, GridPosition))
			{
				return false;
			}
			return PlaceBlockAt(GridPosition, PlacedType, PlacedState);
		}

		case EBlockBehavior::Trapdoor:
		{
			// TrapDoorBlock.getStateForPlacement: klik na bocnu stranicu - facing je ta stranica,
			// half po visini klika; inace facing suprotno od pogleda, half po gornjoj/donjoj stranici
			const FIntVector Clicked = bReplacingClicked ? GridPosition : GridPosition - ClickedFace;
			if (ClickedFace.Z == 0 && ClickedFace != FIntVector::ZeroValue)
			{
				const bool bUpperHalf = HitLocation && HitLocation->Z > GridToWorld(Clicked.X, Clicked.Y, Clicked.Z).Z;
				State = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(ClickedFace));
				State = BlockDef->WithStatePropertyValue(State, TEXT("half"), bUpperHalf ? TEXT("top") : TEXT("bottom"));
			}
			else
			{
				State = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal * -1));
				State = BlockDef->WithStatePropertyValue(State, TEXT("half"), ClickedFace.Z > 0 ? TEXT("bottom") : TEXT("top"));
			}
			break;
		}

		case EBlockBehavior::Ladder:
			// LadderBlock.getStateForPlacement: prvi vodoravni smjer s popisa (najblizi pogledu,
			// kliknuta stranica prva) uz ciji blok ljestve mogu stajati; gledaju od njega
			for (const FIntVector& Direction : Directions)
			{
				if (Direction.Z != 0)
				{
					continue;
				}
				const uint16 Candidate = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Direction * -1));
				if (CanBlockSurvive(Type, Candidate, GridPosition))
				{
					return PlaceBlockAt(GridPosition, Type, Candidate);
				}
			}
			return false;

		case EBlockBehavior::FenceGate:
			// FenceGateBlock.getStateForPlacement: facing = smjer pogleda; in_wall u UpdateConnections
			State = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal));
			break;

		case EBlockBehavior::Stairs:
		{
			// StairBlock.getStateForPlacement: facing = vodoravni smjer pogleda; half = TOP za klik
			// na donju stranicu ili u gornju polovicu bocne; shape po susjedima (UpdateConnections)
			const FIntVector Clicked = bReplacingClicked ? GridPosition : GridPosition - ClickedFace;
			const bool bUpperHalf = HitLocation && HitLocation->Z > GridToWorld(Clicked.X, Clicked.Y, Clicked.Z).Z;
			const bool bTop = ClickedFace.Z < 0 || (ClickedFace.Z == 0 && bUpperHalf);
			State = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal));
			State = BlockDef->WithStatePropertyValue(State, TEXT("half"), bTop ? TEXT("top") : TEXT("bottom"));
			break;
		}

		case EBlockBehavior::Leaves:
			// LeavesBlock.getStateForPlacement: persistent, udaljenost po susjedima (updateDistance)
			State = BlockDef->WithStatePropertyValue(0, TEXT("persistent"), TEXT("true"));
			State = BlockDef->WithStatePropertyValue(State, TEXT("distance"), FString::FromInt(ComputeLeafDistance(GridPosition)));
			break;

		case EBlockBehavior::MangrovePropagule:
			// MangrovePropaguleBlock.getStateForPlacement: postavljena sadnica je odrasla (age 4), ne visi
			State = BlockDef->WithStatePropertyValue(0, TEXT("age"), TEXT("4"));
			break;

		case EBlockBehavior::Facing:
			// GlazedTerracottaBlock.getStateForPlacement: facing = getHorizontalDirection().getOpposite()
			State = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal * -1));
			break;

		case EBlockBehavior::Shelf:
			// ShelfBlock.getStateForPlacement: facing = getHorizontalDirection().getOpposite(); powered = hasNeighborSignal,
			// a struje u igri nema
			State = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal * -1));
			break;

		case EBlockBehavior::DecoratedPot:
			// DecoratedPotBlock.getStateForPlacement: facing = getHorizontalDirection (bez okretanja), cracked = false
			State = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal));
			break;

		case EBlockBehavior::Chest:
			// ChestBlock.getStateForPlacement (VoxelWorldContainers.cpp); uz bakrenu skrinju nova polovica postane
			// manje oksidirana od dvije, a druga polovica zatim isti blok (CopperChestBlock)
			State = GetChestPlacementState(*BlockDef, Type, GridPosition, Horizontal, ClickedFace, bSecondaryUse);
			Type = ResolveCopperChestPlacement(*BlockDef, GridPosition, State);
			if (!CanBlockSurvive(Type, State, GridPosition) || !PlaceBlockAt(GridPosition, Type, State))
			{
				return false;
			}
			UpdateConnections(GridPosition);
			SyncChestPartner(GridPosition);
			return true;

		case EBlockBehavior::Barrel:
		{
			// BarrelBlock.getStateForPlacement: facing = getNearestLookingDirection().getOpposite(), svih sest smjerova
			FIntVector Nearest = GBlockDirections[0];
			for (const FIntVector& Direction : GBlockDirections)
			{
				if ((FVector(Direction) | LookDirection) > (FVector(Nearest) | LookDirection))
				{
					Nearest = Direction;
				}
			}
			State = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Nearest * -1));
			break;
		}

		case EBlockBehavior::AmethystCluster:
			// AmethystClusterBlock.getStateForPlacement: facing = getClickedFace (pupoljak raste od kliknute stranice)
			State = BlockDef->WithStatePropertyValue(0, TEXT("facing"),
				ClickedFace == FIntVector::ZeroValue ? TEXT("up") : BlockFacing::NameFromDirection(ClickedFace));
			break;

		case EBlockBehavior::Pillar:
		{
			// RotatedPillarBlock.getStateForPlacement: os kliknute stranice. Minecraftova
			// os y je nasa Z; x i z se citaju iz imena smjera (east/west je x, north/south z)
			const FString Face = ClickedFace.Z != 0 || ClickedFace == FIntVector::ZeroValue
				? FString() : BlockFacing::NameFromDirection(ClickedFace);
			const TCHAR* Axis = Face.IsEmpty() ? TEXT("y") : (Face == TEXT("east") || Face == TEXT("west")) ? TEXT("x") : TEXT("z");
			State = BlockDef->WithStatePropertyValue(0, TEXT("axis"), Axis);
			break;
		}

		case EBlockBehavior::Slab:
		{
			// Je li klik u gornjoj polovici kliknute celije (clickLocation.y - pos.y > 0.5)
			const FIntVector Clicked = bReplacingClicked ? GridPosition : GridPosition - ClickedFace;
			const bool bUpperHalf = HitLocation && HitLocation->Z > GridToWorld(Clicked.X, Clicked.Y, Clicked.Z).Z;
			const auto SlabTypeAt = [this, BlockDef, Type](const FIntVector& Pos)
			{
				return GetBlockTypeAt(Pos) == Type ? BlockDef->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("type")) : FString();
			};
			const auto MakeDouble = [this, BlockDef, Type](const FIntVector& Pos)
			{
				// SlabBlock.getStateForPlacement: ista ploca na mjestu postojece daje dvostruku
				if (!SetBlockStateAt(Pos, BlockDef->WithStatePropertyValue(GetBlockStateAt(Pos), TEXT("type"), TEXT("double"))))
				{
					return false;
				}
				UBlockSoundLibrary::PlayBlockSound(this, Type, EBlockSoundEvent::Place, GridToWorld(Pos.X, Pos.Y, Pos.Z));
				return true;
			};

			// SlabBlock.canBeReplaced, klik na samu plocu: donja prima drugu polovicu
			// odozgo (ili sa strane u gornju polovicu), gornja odozdo (ili sa strane u donju)
			const FString ClickedSlab = ClickedFace != FIntVector::ZeroValue ? SlabTypeAt(Clicked) : FString();
			if (ClickedSlab == TEXT("bottom") && (ClickedFace.Z > 0 || (ClickedFace.Z == 0 && bUpperHalf)))
			{
				return MakeDouble(Clicked);
			}
			if (ClickedSlab == TEXT("top") && (ClickedFace.Z < 0 || (ClickedFace.Z == 0 && !bUpperHalf)))
			{
				return MakeDouble(Clicked);
			}

			// SlabBlock.canBeReplaced, susjedna celija: polovica u njoj prima drugu
			const FString Existing = SlabTypeAt(GridPosition);
			if (Existing == TEXT("bottom") || Existing == TEXT("top"))
			{
				return MakeDouble(GridPosition);
			}

			// SlabBlock.getStateForPlacement: gornja ploca za klik na donju stranicu
			// bloka iznad ili u gornju polovicu bocne stranice
			const bool bTop = ClickedFace.Z < 0 || (ClickedFace.Z == 0 && bUpperHalf);
			State = BlockDef->WithStatePropertyValue(0, TEXT("type"), bTop ? TEXT("top") : TEXT("bottom"));
			break;
		}

		case EBlockBehavior::FaceAttached:
		case EBlockBehavior::Lever:
		case EBlockBehavior::Button:
			// FaceAttachedHorizontalDirectionalBlock.getStateForPlacement: prvi smjer s
			// popisa u kojem blok moze opstati. Okomit smjer daje pod ili strop, a
			// facing je vodoravni pogled igraca; vodoravan smjer daje zid
			for (const FIntVector& Direction : Directions)
			{
				uint16 Candidate = 0;
				if (Direction.Z != 0)
				{
					Candidate = BlockDef->WithStatePropertyValue(0, TEXT("face"), Direction.Z > 0 ? TEXT("ceiling") : TEXT("floor"));
					Candidate = BlockDef->WithStatePropertyValue(Candidate, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal));
				}
				else
				{
					Candidate = BlockDef->WithStatePropertyValue(0, TEXT("face"), TEXT("wall"));
					Candidate = BlockDef->WithStatePropertyValue(Candidate, TEXT("facing"), BlockFacing::NameFromDirection(Direction * -1));
				}
				if (CanBlockSurvive(Type, Candidate, GridPosition))
				{
					return PlaceBlockAt(GridPosition, Type, Candidate);
				}
			}
			return false;

		case EBlockBehavior::FlowerBed:
		case EBlockBehavior::LeafLitter:
		case EBlockBehavior::Multiface:
		case EBlockBehavior::Vine:
		{
			// SegmentableBlock, MultifaceBlock i VineBlock.getStateForPlacement: na istom bloku se dodaje komad
			// ili stranica (setBlock s novim stanjem), inace novi blok
			const int32 Placed = GetFlatPlantPlacementState(*BlockDef, GridPosition, Directions, Horizontal);
			if (Placed < 0)
			{
				return false;
			}
			if (GetBlockTypeAt(GridPosition) == Type)
			{
				if (!SetBlockStateAt(GridPosition, (uint16)Placed))
				{
					return false;
				}
				UBlockSoundLibrary::PlayBlockSound(this, Type, EBlockSoundEvent::Place, GridToWorld(GridPosition.X, GridPosition.Y, GridPosition.Z));
				NotifyNeighborsChanged(GridPosition);
				return true;
			}
			State = (uint16)Placed;
			break;
		}

		case EBlockBehavior::MossyCarpet:
		{
			// MossyCarpetBlock.getStateForPlacement: tepih s dnom i niskim stranicama uz pune stranice susjeda;
			// setPlacedBy na blok iznad stavi tepih bez dna, svaku stranicu u pola slucajeva
			State = GetFacesUpdatedState(*BlockDef, GridPosition, 0, /*bCreateSides=*/true);
			if (!CanBlockSurvive(Type, State, GridPosition) || !PlaceBlockAt(GridPosition, Type, State))
			{
				return false;
			}
			const int32 Topper = GetMossyCarpetTopper(*BlockDef, GridPosition, []() { return FMath::RandBool(); });
			if (Topper >= 0)
			{
				const FIntVector Above = GridPosition + FIntVector(0, 0, 1);
				SetBlockType(Above.X, Above.Y, Above.Z, Type, (uint16)Topper);
			}
			return true;
		}

		case EBlockBehavior::Lantern:
			// LanternBlock.getStateForPlacement: prvi okomiti smjer s popisa u kojem fenjer opstaje;
			// gore = viseci. Kliknuta stranica bira samo poredak (BlockPlaceContext.getNearestLookingDirections)
			for (const FIntVector& Direction : Directions)
			{
				const uint16 Candidate = BlockDef->WithStatePropertyValue(0, TEXT("hanging"), Direction.Z > 0 ? TEXT("true") : TEXT("false"));
				if (Direction.Z != 0 && CanBlockSurvive(Type, Candidate, GridPosition))
				{
					return PlaceBlockAt(GridPosition, Type, Candidate);
				}
			}
			return false;

		case EBlockBehavior::Bell:
		{
			// BellBlock.getStateForPlacement: klik na gornju ili donju stranicu daje pod ili strop (facing = vodoravni pogled);
			// klik na bok daje zid (facing prema kliknutom bloku), dva zida kad drze oba susjeda na toj osi. Zid koji ne drzi:
			// pod ako je ispod cvrsta gornja stranica, inace strop, s istim facing
			const auto CanAttach = [this](const FIntVector& Pos, const FIntVector& Direction)
			{
				return IsFaceSturdy(Pos + Direction, Direction * -1);
			};
			if (ClickedFace.Z != 0)
			{
				uint16 Candidate = BlockDef->WithStatePropertyValue(0, TEXT("attachment"), ClickedFace.Z < 0 ? TEXT("ceiling") : TEXT("floor"));
				Candidate = BlockDef->WithStatePropertyValue(Candidate, TEXT("facing"), BlockFacing::NameFromDirection(Horizontal));
				return CanBlockSurvive(Type, Candidate, GridPosition) && PlaceBlockAt(GridPosition, Type, Candidate);
			}
			if (ClickedFace == FIntVector::ZeroValue)
			{
				return false;
			}
			const FIntVector Facing = ClickedFace * -1;
			const bool bDouble = CanAttach(GridPosition, Facing) && CanAttach(GridPosition, ClickedFace);
			uint16 Candidate = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Facing));
			Candidate = BlockDef->WithStatePropertyValue(Candidate, TEXT("attachment"), bDouble ? TEXT("double_wall") : TEXT("single_wall"));
			if (CanAttach(GridPosition, Facing))
			{
				return PlaceBlockAt(GridPosition, Type, Candidate);
			}
			const bool bFloor = IsFaceSturdy(GridPosition + FIntVector(0, 0, -1), FIntVector(0, 0, 1));
			Candidate = BlockDef->WithStatePropertyValue(Candidate, TEXT("attachment"), bFloor ? TEXT("floor") : TEXT("ceiling"));
			return CanBlockSurvive(Type, Candidate, GridPosition) && PlaceBlockAt(GridPosition, Type, Candidate);
		}

		case EBlockBehavior::WallSign:
			// WallSignBlock.getStateForPlacement: prvi vodoravni smjer s popisa u
			// kojem je blok iza znaka cvrst; znak gleda od njega
			for (const FIntVector& Direction : Directions)
			{
				const uint16 Candidate = BlockDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Direction * -1));
				if (Direction.Z == 0 && CanBlockSurvive(Type, Candidate, GridPosition))
				{
					return PlaceBlockAt(GridPosition, Type, Candidate);
				}
			}
			return false;

		default:
			break;
		}
		// BlockItem.canPlace: blok mora moci opstati na mjestu (mustSurvive)
		if (!CanBlockSurvive(Type, State, GridPosition))
		{
			return false;
		}
		// getStateForPlacement ograde, zida, ploce i stepenica: stanje po susjedima. Samo pri
		// postavljanju igraca - blok postavljen sa zadanim stanjem (nacrt) ga zadrzava, kao setBlock
		if (!PlaceBlockAt(GridPosition, Type, State))
		{
			return false;
		}
		UpdateConnections(GridPosition);
		return true;
	}

	// Kut pogleda igraca kao Minecraftov yRot (BlockPlaceContext.getRotation): 0 = jug, 90 = zapad.
	// Minecraftov smjer pogleda je (-sin yRot, cos yRot) u osima x i z, a nase X i Y su njegove x i z
	const float YRot = FMath::RadiansToDegrees(FMath::Atan2(-(float)LookDirection.X, (float)LookDirection.Y));

	// Zidna inacica: getStateForPlacement zidnog bloka, jednom prije petlje kao u StandingAndWallBlockItem
	bool bWallStateFound = false;
	uint16 WallState = 0;
	for (const FIntVector& Direction : Directions)
	{
		if (Direction.Z != 0)
		{
			continue;
		}
		if (WallDef->Behavior == EBlockBehavior::WallHangingSign)
		{
			// WallHangingSignBlock.getStateForPlacement: vodoravni smjer koji nije na osi kliknute
			// stranice; znak gleda suprotno od njega, a greda mora imati oslonac (canPlace)
			if ((Direction.X != 0 && ClickedFace.X != 0) || (Direction.Y != 0 && ClickedFace.Y != 0))
			{
				continue;
			}
			const uint16 Candidate = WallDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Direction * -1));
			if (CanWallHangingSignAttach(WallType, Candidate, GridPosition))
			{
				bWallStateFound = true;
				WallState = Candidate;
				break;
			}
			continue;
		}
		if (WallDef->Behavior == EBlockBehavior::WallSkull)
		{
			// WallSkullBlock.getStateForPlacement: prvi vodoravni smjer s popisa u kojem susjed nije
			// zamjenjiv (canBeReplaced, zrak jest); glava gleda od njega i ne treba mu cvrstu stranicu
			const FIntVector Neighbor = GridPosition + Direction;
			if (GetBlockTypeAt(Neighbor) == EBlockType::Air || IsReplaceableFor(Neighbor, Item))
			{
				continue;
			}
			bWallStateFound = true;
			WallState = WallDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Direction * -1));
			break;
		}
		// WallTorchBlock i WallSignBlock.getStateForPlacement: prvi vodoravni smjer s popisa
		// u kojem blok iza moze nositi baklju ili znak; gleda od njega
		const uint16 Candidate = WallDef->WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Direction * -1));
		if (CanBlockSurvive(WallType, Candidate, GridPosition))
		{
			bWallStateFound = true;
			WallState = Candidate;
			break;
		}
	}

	// Stojeca (ili stropna) inacica: getStateForPlacement bloka predmeta
	const EBlockType Type = BlockDef->BlockType;
	uint16 State = 0;
	if (BlockDef->Behavior == EBlockBehavior::StandingSign)
	{
		// StandingSignBlock.getStateForPlacement: RotationSegment.convertToSegment(yRot + 180)
		State = BlockDef->WithStatePropertyValue(0, TEXT("rotation"), FString::FromInt(SignRotationSegment(YRot + 180.f)));
	}
	else if (BlockDef->Behavior == EBlockBehavior::CeilingHangingSign)
	{
		State = GetCeilingHangingSignState(*BlockDef, GridPosition, YRot, bSecondaryUse);
	}
	else if (BlockDef->Behavior == EBlockBehavior::Skull)
	{
		// SkullBlock.getStateForPlacement: RotationSegment.convertToSegment(yRot), bez +180 kao kod znaka;
		// lice modela gleda na sjever pri rotation 0, dakle prema igracu
		State = BlockDef->WithStatePropertyValue(0, TEXT("rotation"), FString::FromInt(SignRotationSegment(YRot)));
	}

	// StandingAndWallBlockItem.getPlacementState: prolazi istim popisom, preskace smjer suprotan
	// smjeru pricvrscenja (baklja i znak gore, viseci znak dolje), za smjer pricvrscenja nudi blok
	// predmeta, za ostale zidni; uzima prvi koji moze opstati (HangingSignItem.canPlace: i greda
	// zidnog viseceg znaka mora imati oslonac)
	const FIntVector Attachment = BlockDef->Behavior == EBlockBehavior::CeilingHangingSign ? FIntVector(0, 0, 1) : FIntVector(0, 0, -1);
	for (const FIntVector& Direction : Directions)
	{
		if (Direction == Attachment * -1)
		{
			continue;
		}
		if (Direction == Attachment)
		{
			if (CanBlockSurvive(Type, State, GridPosition))
			{
				return PlaceBlockAt(GridPosition, Type, State);
			}
		}
		else if (bWallStateFound)
		{
			return PlaceBlockAt(GridPosition, WallType, WallState);
		}
	}
	return false;
}

int32 AVoxelWorld::SignRotationSegment(float Degrees)
{
	// RotationSegment.convertToSegment(float) = SegmentedAnglePrecision(4).fromDegrees:
	// Math.round(stupnjevi * 16 / 360) & 15 (provjereno u bytecodeu)
	return FMath::FloorToInt32(Degrees * (16.f / 360.f) + 0.5f) & 15;
}

bool AVoxelWorld::CanWallHangingSignAttach(EBlockType Type, uint16 State, const FIntVector& GridPosition) const
{
	// WallHangingSignBlock.canPlace: greda se drzi bloka lijevo ili desno od znaka (smjer
	// getClockWise ili getCounterClockWise od facing). canAttachTo: susjed je zidni viseci znak
	// iste osi ili mu je stranica prema znaku puna (SupportType.FULL)
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	const FIntVector Facing = Def ? Def->GetFacing(State) : FIntVector::ZeroValue;
	if (Facing == FIntVector::ZeroValue)
	{
		return false;
	}
	// Vodoravno okomito na facing: (x, y) -> (-y, x) i suprotno
	const FIntVector Sides[2] = { FIntVector(-Facing.Y, Facing.X, 0), FIntVector(Facing.Y, -Facing.X, 0) };
	for (const FIntVector& Side : Sides)
	{
		const FIntVector Neighbor = GridPosition + Side;
		const EBlockType NeighborType = GetBlockTypeAt(Neighbor);
		if (Registry->HasBlockTag(NeighborType, TEXT("wall_hanging_signs")))
		{
			const FIntVector NeighborFacing = Registry->GetBlockDefinition(NeighborType)->GetFacing(GetBlockStateAt(Neighbor));
			if (NeighborFacing.X * Facing.X + NeighborFacing.Y * Facing.Y != 0)
			{
				return true;
			}
		}
		else if (IsFaceSturdy(Neighbor, Side * -1))
		{
			return true;
		}
	}
	return false;
}

uint16 AVoxelWorld::GetCeilingHangingSignState(const FBlockDefinition& Def, const FIntVector& GridPosition, float YRot, bool bSecondaryUse) const
{
	// CeilingHangingSignBlock.getStateForPlacement (provjereno u bytecodeu): znak visi s lancima
	// u obliku slova V (attached) kad donja stranica bloka iznad nije puna ili igrac drzi Shift.
	// Ispod viseceg znaka iste osi kao pogled je ravan i okrenut kao on
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FIntVector Above = GridPosition + FIntVector(0, 0, 1);
	const EBlockType AboveType = GetBlockTypeAt(Above);
	const uint16 AboveState = GetBlockStateAt(Above);
	const FBlockDefinition* AboveDef = Registry ? Registry->GetBlockDefinition(AboveType) : nullptr;

	// Direction.fromYRot: from2DDataValue(floor(yRot / 90 + 0.5) & 3), redom jug, zapad, sjever, istok
	static const FIntVector ByData2D[4] = { FIntVector(0, 1, 0), FIntVector(-1, 0, 0), FIntVector(0, -1, 0), FIntVector(1, 0, 0) };
	const FIntVector Look = ByData2D[FMath::FloorToInt32(YRot / 90.f + 0.5f) & 3];
	const auto SameAxis = [&Look](const FIntVector& Other) { return Other.X * Look.X + Other.Y * Look.Y != 0; };

	bool bAttached = !IsFaceSturdy(Above, FIntVector(0, 0, -1)) || bSecondaryUse;
	if (AboveDef && Registry->HasBlockTag(AboveType, TEXT("all_hanging_signs")) && !bSecondaryUse)
	{
		if (AboveDef->Behavior == EBlockBehavior::WallHangingSign)
		{
			bAttached = SameAxis(AboveDef->GetFacing(AboveState)) ? false : bAttached;
		}
		else if (AboveDef->Behavior == EBlockBehavior::CeilingHangingSign)
		{
			// RotationSegment.convertToDirection: 0 sjever, 4 istok, 8 jug, 12 zapad, ostalo nista
			const int32 Rotation = FCString::Atoi(*AboveDef->GetStatePropertyValue(AboveState, TEXT("rotation")));
			static const FIntVector BySegment[4] = { FIntVector(0, -1, 0), FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0) };
			if (Rotation % 4 == 0 && SameAxis(BySegment[Rotation / 4]))
			{
				bAttached = false;
			}
		}
	}

	// Ravan znak gleda suprotno od pogleda (convertToSegment(Direction) = get2DDataValue * 4),
	// V-znak u jednom od 16 smjerova kao stojeci
	const int32 Rotation = bAttached ? SignRotationSegment(YRot + 180.f)
		: ((FMath::FloorToInt32(YRot / 90.f + 0.5f) + 2) & 3) * 4;
	uint16 State = Def.WithStatePropertyValue(0, TEXT("attached"), bAttached ? TEXT("true") : TEXT("false"));
	return Def.WithStatePropertyValue(State, TEXT("rotation"), FString::FromInt(Rotation));
}

float AVoxelWorld::RunTorchTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[TORCH] test: nema igraca ili registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[TORCH] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto CountTorchDrops = [this]()
	{
		int32 Count = 0;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			Count += It->ItemType == EItemType::Torch ? 1 : 0;
		}
		return Count;
	};
	const UEnum* BlockEnum = StaticEnum<EBlockType>();
	const auto Describe = [this, BlockEnum, Registry](const FIntVector& Pos)
	{
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry->GetBlockDefinition(Type);
		const FString Facing = Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), TEXT("facing")) : FString();
		return BlockEnum->GetNameStringByValue((int64)Type) + (Facing.IsEmpty() ? FString() : TEXT(" facing=") + Facing);
	};

	// 0. Izlozba kod spawna: stojeca baklja na tlu i stup s cetiri zidne baklje, svaka s osloncem
	{
		int32 Standing = 0;
		int32 Wall = 0;
		int32 Unsupported = 0;
		TSet<FString> Facings;
		const FIntVector Origin = ChunkOrigin(FIntPoint::ZeroValue);
		if (const FVoxelChunk* Showcase = FindChunk(FIntPoint::ZeroValue))
		{
			for (int32 Z = WorldMinZ; Z <= WorldMaxZ; Z++)
			{
				for (int32 LocalY = 0; LocalY < ChunkSize; LocalY++)
				{
					for (int32 LocalX = 0; LocalX < ChunkSize; LocalX++)
					{
						const FIntVector Local(LocalX, LocalY, Z);
						const EBlockType Type = Showcase->GetBlock(Local);
						if (Type != EBlockType::Torch && Type != EBlockType::WallTorch)
						{
							continue;
						}
						Standing += Type == EBlockType::Torch ? 1 : 0;
						Wall += Type == EBlockType::WallTorch ? 1 : 0;
						Unsupported += CanBlockSurvive(Type, Showcase->GetState(Local), Origin + Local) ? 0 : 1;
						if (Type == EBlockType::WallTorch)
						{
							Facings.Add(Registry->GetBlockDefinition(Type)->GetStatePropertyValue(Showcase->GetState(Local), TEXT("facing")));
						}
					}
				}
			}
		}
		Check(Standing == 1 && Wall == 4 && Facings.Num() == 4 && Unsupported == 0,
			FString::Printf(TEXT("izlozba: stojecih baklji %d (1), zidnih %d (4), razlicitih smjerova %d (4), bez oslonca %d (0)"),
				Standing, Wall, Facings.Num(), Unsupported));
	}

	// 0a. Tint u custom data: materijal gornju stranicu mnozi tintom, pa instanca
	// s tintom nula ima crnu gornju plohu (blokovi bez tinta moraju imati bijelo)
	{
		int32 Instances = 0;
		int32 BlackTint = 0;
		for (const TPair<FIntPoint, TUniquePtr<FVoxelChunk>>& ChunkPair : Chunks)
		{
			for (const TPair<FBlockVisualKey, FChunkInstanceSet>& SetPair : ChunkPair.Value->InstanceSets)
			{
				const UInstancedStaticMeshComponent* Component = SetPair.Value.Component;
				if (!Component || Component->NumCustomDataFloats != NumBlockCustomFloats)
				{
					continue;
				}
				for (int32 Index = 0; Index < SetPair.Value.InstanceToGrid.Num(); Index++)
				{
					const float* Tint = &Component->PerInstanceSMCustomData[Index * NumBlockCustomFloats];
					Instances++;
					BlackTint += Tint[0] <= 0.f && Tint[1] <= 0.f && Tint[2] <= 0.f ? 1 : 0;
				}
			}
		}
		Check(Instances > 0 && BlackTint == 0,
			FString::Printf(TEXT("tint instanci: pregledano %d, s crnim tintom %d (0)"), Instances, BlackTint));
	}

	// Poligon visoko u zraku iznad igraca, da teren i svjetlo s tla ne utjecu: pod 5x5 od kamena
	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 12));
	TArray<FIntVector> Built;
	const auto Build = [this, &Built](const FIntVector& Pos, EBlockType Type)
	{
		if (PlaceBlockAt(Pos, Type))
		{
			Built.Add(Pos);
		}
	};
	for (int32 DY = -2; DY <= 2; DY++)
	{
		for (int32 DX = -2; DX <= 2; DX++)
		{
			Build(Base + FIntVector(DX, DY, 0), EBlockType::Stone);
		}
	}
	Check(Built.Num() == 25, FString::Printf(TEXT("poligon: pod 5x5 na (%d,%d,%d), postavljeno %d blokova"), Base.X, Base.Y, Base.Z, Built.Num()));

	// Neovisna provjera svjetla: razine u kocki oko poligona izracunate iznova,
	// sirenjem iz svih izvora u njoj, moraju biti jednake spremljenima
	const auto VerifyLight = [this, &Check, Base](const TCHAR* When)
	{
		constexpr int32 Reach = 20;
		constexpr int32 Side = 2 * Reach + 1;
		TArray<uint8> Expected;
		Expected.SetNumZeroed(Side * Side * Side);
		const auto IndexOf = [Base](const FIntVector& Cell)
		{
			const FIntVector Rel = Cell - Base + FIntVector(Reach);
			return Rel.X < 0 || Rel.Y < 0 || Rel.Z < 0 || Rel.X >= Side || Rel.Y >= Side || Rel.Z >= Side
				? INDEX_NONE : (Rel.Z * Side + Rel.Y) * Side + Rel.X;
		};
		TArray<FIntVector> Queue;
		for (int32 DZ = -Reach; DZ <= Reach; DZ++)
		{
			for (int32 DY = -Reach; DY <= Reach; DY++)
			{
				for (int32 DX = -Reach; DX <= Reach; DX++)
				{
					const FIntVector Cell = Base + FIntVector(DX, DY, DZ);
					if (const uint8 Emission = EmissionByType[(uint16)GetBlockTypeAt(Cell)])
					{
						Expected[IndexOf(Cell)] = Emission;
						Queue.Add(Cell);
					}
				}
			}
		}
		for (int32 Head = 0; Head < Queue.Num(); Head++)
		{
			const FIntVector Cell = Queue[Head];
			const int32 Level = Expected[IndexOf(Cell)];
			for (const FIntVector& Direction : GBlockDirections)
			{
				const FIntVector Next = Cell + Direction;
				const int32 Index = IndexOf(Next);
				if (Index != INDEX_NONE && IsValidZ(Next.Z) && !bBlocksLightByType[(uint16)GetBlockTypeAt(Next)] && Expected[Index] < Level - 1)
				{
					Expected[Index] = (uint8)(Level - 1);
					Queue.Add(Next);
				}
			}
		}

		int32 Mismatches = 0;
		FString First;
		for (int32 DZ = -Reach; DZ <= Reach; DZ++)
		{
			for (int32 DY = -Reach; DY <= Reach; DY++)
			{
				for (int32 DX = -Reach; DX <= Reach; DX++)
				{
					const FIntVector Cell = Base + FIntVector(DX, DY, DZ);
					const int32 Actual = GetBlockLightAt(Cell);
					if (Actual != Expected[IndexOf(Cell)] && Mismatches++ == 0)
					{
						First = FString::Printf(TEXT(", prva na (%d,%d,%d): spremljeno %d, izracunato %d"),
							Cell.X, Cell.Y, Cell.Z, Actual, Expected[IndexOf(Cell)]);
					}
				}
			}
		}
		Check(Mismatches == 0, FString::Printf(TEXT("svjetlo %s: razlika prema neovisnom izracunu %d (0)%s"), When, Mismatches, *First));
	};

	// 1. Klik na gornju stranicu poda -> stojeca baklja
	const FIntVector FloorTorch = Base + FIntVector(0, 0, 1);
	const bool bFloorPlaced = PlaceItemAt(FloorTorch, EItemType::Torch, FIntVector(0, 0, 1), FVector(0.6f, 0.f, -0.8f));
	Check(bFloorPlaced && GetBlockTypeAt(FloorTorch) == EBlockType::Torch,
		FString::Printf(TEXT("klik na vrh bloka: %s (ocekivano Torch)"), *Describe(FloorTorch)));

	// 2. Svjetlo: 14 u celiji baklje, 13 pokraj nje, 0 u kamenu ispod. Ispod
	// sredine poda svjetlo mora obici rub: 3 u stranu, 2 dolje, 3 natrag = 14 - 8
	FlushLightDirty();
	const int32 LightAt = GetBlockLightAt(FloorTorch);
	const int32 LightBeside = GetBlockLightAt(FloorTorch + FIntVector(1, 0, 0));
	const int32 LightInStone = GetBlockLightAt(Base);
	const int32 LightUnder = GetBlockLightAt(Base + FIntVector(0, 0, -1));
	Check(LightAt == 14 && LightBeside == 13 && LightInStone == 0 && LightUnder == 6,
		FString::Printf(TEXT("svjetlo: baklja %d (14), pokraj %d (13), u kamenu %d (0), ispod poda %d (6)"),
			LightAt, LightBeside, LightInStone, LightUnder));

	// 3. Vizuali: baklja i blok ispod nje imaju instancu; gornja stranica bloka nosi svjetlinu razine 14
	float TopFaceLight = -1.f;
	if (const FVoxelChunk* Chunk = FindChunk(GridToChunk(Base)))
	{
		const FChunkInstanceSet* Set = Chunk->InstanceSets.Find(EBlockType::Stone);
		const int32* Index = Set && Set->Component ? Set->GridToInstance.Find(Base) : nullptr;
		if (Index && Set->Component->PerInstanceSMCustomData.IsValidIndex(*Index * NumBlockCustomFloats + 5))
		{
			TopFaceLight = Set->Component->PerInstanceSMCustomData[*Index * NumBlockCustomFloats + 5];
		}
	}
	Check(HasBlockInstance(FloorTorch) && HasBlockInstance(Base) && FMath::IsNearlyEqual(TopFaceLight, 1.1667f, 0.001f),
		FString::Printf(TEXT("vizuali: baklja %s, blok ispod %s, svjetlina njegove gornje stranice %.4f (1.1667)"),
			HasBlockInstance(FloorTorch) ? TEXT("ima instancu") : TEXT("NEMA instancu"),
			HasBlockInstance(Base) ? TEXT("ima instancu") : TEXT("NEMA instancu"), TopFaceLight));

	// 4. Prolaznost: zraka igraca (ECC_Pawn) prolazi kroz baklju, zraka nisana (ECC_Visibility) je pogada
	const FVector TorchCenter = GridToWorld(FloorTorch.X, FloorTorch.Y, FloorTorch.Z) + FVector(0.f, 0.f, -20.f);
	const FVector TraceStart = TorchCenter + FVector(-150.f, 0.f, 0.f);
	const FVector TraceEnd = TorchCenter + FVector(150.f, 0.f, 0.f);
	FHitResult PawnHit;
	FHitResult SightHit;
	FCollisionQueryParams TraceParams;
	TraceParams.AddIgnoredActor(Player);
	const bool bPawnBlocked = GetWorld()->LineTraceSingleByChannel(PawnHit, TraceStart, TraceEnd, ECC_Pawn, TraceParams);
	const bool bSightBlocked = GetWorld()->LineTraceSingleByChannel(SightHit, TraceStart, TraceEnd, ECC_Visibility, TraceParams);
	FIntVector SightPos = FIntVector::ZeroValue;
	EBlockType SightType = EBlockType::Air;
	const bool bSightIsTorch = bSightBlocked && ResolveHitToGrid(SightHit, SightPos, SightType) && SightPos == FloorTorch;
	Check(!bPawnBlocked && bSightIsTorch,
		FString::Printf(TEXT("prolaznost: zraka igraca %s, zraka nisana %s"),
			bPawnBlocked ? TEXT("ZAUSTAVLJENA") : TEXT("prolazi"), bSightIsTorch ? TEXT("pogada baklju") : TEXT("NE pogada baklju")));

	// 5. Obris i trenutno razbijanje
	const FBox Outline = GetBlockOutlineBox(EBlockType::Torch, 0);
	const UBlockMiningComponent* Mining = Player->FindComponentByClass<UBlockMiningComponent>();
	const float BreakTime = Mining ? Mining->GetBreakTime(FloorTorch, EItemType::None) : -2.f;
	Check(Outline.GetSize().Equals(FVector(25.f, 25.f, 62.5f), 0.01f) && BreakTime == 0.f,
		FString::Printf(TEXT("obris %.1f x %.1f x %.1f (25 x 25 x 62.5), vrijeme kopanja %.2f s (0)"),
			Outline.GetSize().X, Outline.GetSize().Y, Outline.GetSize().Z, BreakTime));

	// 6. Zid istocno od sredine: klik na njegovu zapadnu stranicu -> zidna baklja koja gleda na zapad
	const FIntVector Wall = Base + FIntVector(2, 1, 1);
	Build(Wall, EBlockType::Stone);
	const FIntVector WallTorchPos = Wall + FIntVector(-1, 0, 0);
	const bool bWallPlaced = PlaceItemAt(WallTorchPos, EItemType::Torch, FIntVector(-1, 0, 0), FVector(0.9f, 0.f, -0.1f));
	const FBox WallOutline = GetBlockOutlineBox(EBlockType::WallTorch, GetBlockStateAt(WallTorchPos));
	Check(bWallPlaced && Describe(WallTorchPos) == TEXT("WallTorch facing=west")
		&& FMath::IsNearlyEqual(WallOutline.Max.X, 50.f, 0.01f) && FMath::IsNearlyEqual(WallOutline.Min.X, 18.75f, 0.01f),
		FString::Printf(TEXT("klik na bok bloka: %s (ocekivano WallTorch facing=west), obris X %.2f..%.2f (18.75..50)"),
			*Describe(WallTorchPos), WallOutline.Min.X, WallOutline.Max.X));

	VerifyLight(TEXT("s dvije baklje"));

	// 6a. Fokus: baklja postaje actor zakrenut prema stanju, pa se vraca u instancu
	ABlock* Promoted = PromoteToActor(WallTorchPos);
	const float PromotedYaw = Promoted ? FRotator::ClampAxis(Promoted->GetActorRotation().Yaw) : -1.f;
	const bool bInstanceWhilePromoted = HasBlockInstance(WallTorchPos);
	DemoteToInstance(WallTorchPos);
	Check(Promoted && FMath::IsNearlyEqual(PromotedYaw, 180.f, 0.1f) && !bInstanceWhilePromoted && HasBlockInstance(WallTorchPos),
		FString::Printf(TEXT("fokus: actor %s, zakret %.0f (180), nakon fokusa %s"),
			Promoted ? TEXT("stvoren") : TEXT("NIJE stvoren"), PromotedYaw,
			HasBlockInstance(WallTorchPos) ? TEXT("opet instanca") : TEXT("NEMA instance")));

	// 6b. Unload i ponovno ucitavanje chunka: stanje bloka, svjetlo i vizuali se vracaju
	const FIntPoint TorchChunk = GridToChunk(WallTorchPos);
	UnloadChunk(TorchChunk);
	const bool bGoneWhileUnloaded = GetBlockTypeAt(WallTorchPos) == EBlockType::Air;
	ApplyChunkVisuals(LoadChunkData(TorchChunk));
	FlushLightDirty();
	Check(bGoneWhileUnloaded && Describe(WallTorchPos) == TEXT("WallTorch facing=west") && GetBlockTypeAt(FloorTorch) == EBlockType::Torch
		&& GetBlockLightAt(FloorTorch) == 14 && GetBlockLightAt(WallTorchPos) == 14 && HasBlockInstance(WallTorchPos) && HasBlockInstance(FloorTorch),
		FString::Printf(TEXT("ponovno ucitan chunk (%d,%d): %s, svjetlo baklji %d i %d (14 i 14), instance %s"),
			TorchChunk.X, TorchChunk.Y, *Describe(WallTorchPos), GetBlockLightAt(FloorTorch), GetBlockLightAt(WallTorchPos),
			HasBlockInstance(WallTorchPos) && HasBlockInstance(FloorTorch) ? TEXT("postoje") : TEXT("NEDOSTAJU")));

	VerifyLight(TEXT("nakon ponovnog ucitavanja chunka"));

	// 7. Klik na strop bez zida i poda u blizini -> nista
	const FIntVector Ceiling = Base + FIntVector(-1, -1, 4);
	Build(Ceiling, EBlockType::Stone);
	const FIntVector UnderCeiling = Ceiling + FIntVector(0, 0, -1);
	const bool bCeilingPlaced = PlaceItemAt(UnderCeiling, EItemType::Torch, FIntVector(0, 0, -1), FVector(0.f, 0.f, 1.f));
	Check(!bCeilingPlaced && GetBlockTypeAt(UnderCeiling) == EBlockType::Air,
		FString::Printf(TEXT("klik na strop bez oslonca: %s (ocekivano odbijeno)"), bCeilingPlaced ? TEXT("POSTAVLJENO") : TEXT("odbijeno")));

	// 8. Lisce nije oslonac
	const FIntVector Leaves = Base + FIntVector(-2, 2, 1);
	Build(Leaves, EBlockType::OakLeaves);
	const bool bOnLeaves = PlaceItemAt(Leaves + FIntVector(0, 0, 1), EItemType::Torch, FIntVector(0, 0, 1), FVector(0.f, 0.f, -1.f));
	Check(!bOnLeaves, FString::Printf(TEXT("baklja na liscu: %s (ocekivano odbijeno)"), bOnLeaves ? TEXT("POSTAVLJENA") : TEXT("odbijeno")));

	// 9. Bez oslonca baklja otpada i ispusta jedan predmet; svjetlo nestaje
	const int32 DropsBefore = CountTorchDrops();
	DestroyBlockAt(Wall, /*bDropItems=*/false);
	Built.Remove(Wall);
	const int32 DropsAfterWall = CountTorchDrops();
	DestroyBlockAt(Base, /*bDropItems=*/false);
	Built.Remove(Base);
	const int32 DropsAfterFloor = CountTorchDrops();
	FlushLightDirty();
	Check(GetBlockTypeAt(WallTorchPos) == EBlockType::Air && GetBlockTypeAt(FloorTorch) == EBlockType::Air
		&& DropsAfterWall - DropsBefore == 1 && DropsAfterFloor - DropsAfterWall == 1,
		FString::Printf(TEXT("oslonac: zidna baklja %s, stojeca %s, ispusteno predmeta %d i %d (1 i 1)"),
			GetBlockTypeAt(WallTorchPos) == EBlockType::Air ? TEXT("otpala") : TEXT("OSTALA"),
			GetBlockTypeAt(FloorTorch) == EBlockType::Air ? TEXT("otpala") : TEXT("OSTALA"),
			DropsAfterWall - DropsBefore, DropsAfterFloor - DropsAfterWall));

	VerifyLight(TEXT("nakon uklanjanja baklji"));

	Check(GetBlockLightAt(FloorTorch) == 0 && GetBlockLightAt(WallTorchPos) == 0,
		FString::Printf(TEXT("svjetlo na mjestu uklonjenih baklji: %d i %d (0 i 0)"), GetBlockLightAt(FloorTorch), GetBlockLightAt(WallTorchPos)));

	// 10. Recept: ugljen iznad stapa daje 4 baklje
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	const TArray<EItemType> Grid = { EItemType::Coal, EItemType::None, EItemType::Stick, EItemType::None };
	const FCraftingRecipe* Recipe = Recipes ? Recipes->FindMatchingRecipe(Grid, 2) : nullptr;
	Check(Recipe && Recipe->Result.ItemType == EItemType::Torch && Recipe->Result.Count == 4,
		FString::Printf(TEXT("recept ugljen iznad stapa: %s"),
			Recipe ? *FString::Printf(TEXT("%s x%d (Torch x4)"),
				*StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count) : TEXT("NEMA recepta")));

	// Poligon se uklanja da ne ostane u svijetu
	for (const FIntVector& Pos : Built)
	{
		DestroyBlockAt(Pos, /*bDropItems=*/false);
	}

	UE_LOG(LogVoxelBlocks, Log, TEXT("[TORCH] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
