// voxel.tooltest: sjekire, lopate i macevi ([TOOL] u logu) - recept svakog alata, steta i brzina napada, brzina kopanja,
// kopanje rukom i, 5 s nakon starta, primjerci u izlozbi. Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"
#include "ItemRenderCache.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"

class FToolTest : public FVoxelTest
{
public:
	FToolTest() : FVoxelTest(TEXT("[TOOL]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

// Test zavrsava u izlozbi nakon 5 s i tada se headless proces gasi, bez dodatnog cekanja
static TVoxelTestCommand<FToolTest> GToolTestCommand(
	TEXT("voxel.tooltest"),
	TEXT("Provjeri recepte, stetu i brzinu kopanja sjekira, lopata i maceva u svim materijalima."),
	0.0f);

float FToolTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(World);
	UBlockRegistry* BlockRegistry = Registry.Get();
	if (!Recipes || !BlockRegistry)
	{
		Warn(TEXT("test: nema svijeta ili registryja"));
		return 0.f;
	}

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
	const FBlockDefinition* LogDef = BlockRegistry->GetBlockDefinition(EBlockType::OakLog);
	const FBlockDefinition* Dirt = BlockRegistry->GetBlockDefinition(EBlockType::Dirt);
	const auto Seconds = [BlockRegistry](const FBlockDefinition* Def, EItemType Tool)
	{
		const FItemDefinition* Item = BlockRegistry->GetItemDefinition(Tool);
		const float Speed = Def && Item && Item->Tool ? Item->Tool->GetMiningSpeed(Def->BlockType) : 1.f;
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
		// Steta i brzina napada iz modifikatora atributa (attack_damage 1 i attack_speed 4 igraca)
		struct FAttack { float Damage = 0.f; float AttackSpeed = 0.f; };
		const auto AttackOf = [BlockRegistry](EItemType Item)
		{
			const FItemDefinition* Def = BlockRegistry->GetItemDefinition(Item);
			return Def ? FAttack{ Def->GetAttackDamage(), Def->GetAttackSpeed() } : FAttack();
		};
		const FAttack AxeWeapon = AttackOf(Case.Axe);
		const FAttack ShovelWeapon = AttackOf(Case.Shovel);
		const FAttack SwordWeapon = AttackOf(Case.Sword);
		const float LogSeconds = Seconds(LogDef, Case.Axe);
		const float DirtSeconds = Seconds(Dirt, Case.Shovel);
		const bool bIcons = UItemRenderCache::Get(World)->GetItemIconTexture(Case.Axe) && UItemRenderCache::Get(World)->GetItemIconTexture(Case.Shovel) && UItemRenderCache::Get(World)->GetItemIconTexture(Case.Sword);
		const bool bNumbers = AxeWeapon.Damage == Case.AxeDamage && FMath::IsNearlyEqual(AxeWeapon.AttackSpeed, Case.AxeSpeed, 0.001f)
			&& ShovelWeapon.Damage == Case.ShovelDamage && FMath::IsNearlyEqual(ShovelWeapon.AttackSpeed, 1.0f, 0.001f)
			&& SwordWeapon.Damage == Case.SwordDamage && FMath::IsNearlyEqual(SwordWeapon.AttackSpeed, 1.6f, 0.001f);
		const bool bMining = FMath::IsNearlyEqual(LogSeconds, Case.LogSeconds, 0.001f) && FMath::IsNearlyEqual(DirtSeconds, Case.DirtSeconds, 0.001f)
			// Krivi alat ne pomaze: lopata na deblu i sjekira na zemlji kopaju kao ruka
			&& FMath::IsNearlyEqual(Seconds(LogDef, Case.Shovel), 3.0f, 0.001f) && FMath::IsNearlyEqual(Seconds(Dirt, Case.Axe), 0.75f, 0.001f);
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
			const float Actual = Seconds(BlockRegistry->GetBlockDefinition(Hand.Block), EItemType::None);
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
	Schedule(5.0f, [this, NameOf, Expected]()
	{
		AVoxelWorld* W = VoxelWorld.Get();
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
		// Svaki alat bez dropa je zasebna neuspjela provjera, pa ova linija ne ide kroz Check
		UE_LOG(LogVoxelBlocks, Log, TEXT("[TOOL] izlozba: alata %d, bez dropa na tlu %d (0)%s -> %s"), Expected.Num(), Missing, *Detail, Missing == 0 ? TEXT("OK") : TEXT("FAIL"));
		Failures += Missing;
		Finish();
	});
	return 5.0f;
}

#endif
