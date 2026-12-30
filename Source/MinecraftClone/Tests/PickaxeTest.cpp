// voxel.pickaxetest: krampe ([PICKAXE] u logu) - recept svake krampe, sto koja moze pozeti, koliko brzo kopa kamen i,
// 5 s nakon starta, da svaka krampa lezi kao drop u izlozbi. Headless run se nakon testa sam ugasi.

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

class FPickaxeTest : public FVoxelTest
{
public:
	FPickaxeTest() : FVoxelTest(TEXT("[PICKAXE]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

// Test zavrsava u izlozbi nakon 5 s i tada se headless proces gasi, bez dodatnog cekanja
static TVoxelTestCommand<FPickaxeTest> GPickaxeTestCommand(
	TEXT("voxel.pickaxetest"),
	TEXT("Provjeri recepte krampi, sto koja krampa moze pozeti i brzinu kopanja."),
	0.0f);

float FPickaxeTest::Run(const TArray<FString>& Args)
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
		const FItemDefinition* ItemDef = BlockRegistry->GetItemDefinition(Case.Pickaxe);
		Check(Recipe && Recipe->Result.ItemType == Case.Pickaxe && Recipe->Result.Count == 1 && ItemDef
			&& UItemRenderCache::Get(World)->GetItemIconTexture(Case.Pickaxe) != nullptr,
			FString::Printf(TEXT("recept 3 x %s + 2 x Stick: %s (ocekivano %s), ikona %s"), *NameOf(Case.Material),
				Recipe ? *NameOf(Recipe->Result.ItemType) : TEXT("NEMA recepta"), *NameOf(Case.Pickaxe),
				UItemRenderCache::Get(World)->GetItemIconTexture(Case.Pickaxe) ? TEXT("postoji") : TEXT("NEDOSTAJE")));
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
	const FBlockDefinition* Stone = BlockRegistry->GetBlockDefinition(EBlockType::Stone);
	const auto Harvests = [BlockRegistry](EItemType Tool, EBlockType Block)
	{
		// Player.hasCorrectToolForDrops: blok koji ne trazi alat uvijek, inace po komponenti alata
		const FBlockDefinition* Def = BlockRegistry->GetBlockDefinition(Block);
		const FItemDefinition* Item = BlockRegistry->GetItemDefinition(Tool);
		return Def && (!Def->bRequiresTool || (Item && Item->Tool && Item->Tool->IsCorrectForDrops(Block)));
	};
	for (const FToolCase& Case : ToolCases)
	{
		const bool bCoal = Harvests(Case.Pickaxe, EBlockType::CoalOre);
		const bool bIron = Harvests(Case.Pickaxe, EBlockType::IronOre);
		const bool bDiamond = Harvests(Case.Pickaxe, EBlockType::DiamondOre);

		// Minecraft: sekunde = cvrstoca * 1.5 / brzina, zaokruzeno navise na tick od 0.05 s
		const FItemDefinition* PickaxeDef = BlockRegistry->GetItemDefinition(Case.Pickaxe);
		const float Speed = PickaxeDef && PickaxeDef->Tool ? PickaxeDef->Tool->GetMiningSpeed(EBlockType::Stone) : 1.f;
		const float Seconds = Stone ? FMath::CeilToFloat(Stone->TimeToDestroy / Speed / VoxelConstants::TickSeconds - 1e-3f) * VoxelConstants::TickSeconds : -1.f;
		Check(bCoal == Case.bCoal && bIron == Case.bIron && bDiamond == Case.bDiamond && FMath::IsNearlyEqual(Seconds, Case.StoneSeconds, 0.001f),
			FString::Printf(TEXT("%s: ugljen %s, zeljezo %s, dijamant %s; kamen za %.2f s (ocekivano %.2f)"), *NameOf(Case.Pickaxe),
				bCoal ? TEXT("da") : TEXT("ne"), bIron ? TEXT("da") : TEXT("ne"), bDiamond ? TEXT("da") : TEXT("ne"),
				Seconds, Case.StoneSeconds));
	}

	// Izlozba: 5 s nakon starta svaka krampa jos lezi kao drop na tlu
	// (nije propala kroz svijet i igrac je nije pokupio sa svog mjesta)
	Schedule(5.0f, [this, NameOf]()
	{
		AVoxelWorld* W = VoxelWorld.Get();
		static const EItemType Pickaxes[] = {
			EItemType::WoodenPickaxe, EItemType::StonePickaxe, EItemType::CopperPickaxe,
			EItemType::IronPickaxe, EItemType::GoldenPickaxe, EItemType::DiamondPickaxe
		};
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
			Check(bOk, FString::Printf(TEXT("izlozba: %s - dropova %d, najnizi na Z=%.0f"), *NameOf(Pickaxe), Count, LowestZ));
		}
		Finish();
	});
	return 5.0f;
}

#endif
