// voxel.usetest: desni klik na blok (Docs/PLAN_AllBlocks.md, korak 2) - poluga, gumb i slaganje ploca prema mjestu klika
// ([USE] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "FaceAttachedBlock.h"
#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "GameClockSubsystem.h"

using namespace VoxelGrid;

class FUseTest : public FVoxelTest
{
public:
	FUseTest() : FVoxelTest(TEXT("[USE]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FUseTest> GUseTestCommand(
	TEXT("voxel.usetest"),
	TEXT("Provjeri desni klik na blok: polugu, gumb i postavljanje ploce prema mjestu klika."));

float FUseTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	if (!Player.IsValid() || !Registry.IsValid())
	{
		Warn(TEXT("test: nema igraca ili registryja"));
		return 0.f;
	}

	const auto Property = [World, this](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos));
		return Def ? Def->GetValueName(World->GetBlockStateAt(Pos), Name) : FString(TEXT("-"));
	};
	const auto BoxText = [](const FBox& Box)
	{
		return FString::Printf(TEXT("(%.1f,%.1f,%.1f)..(%.1f,%.1f,%.1f)"), Box.Min.X, Box.Min.Y, Box.Min.Z, Box.Max.X, Box.Max.Y, Box.Max.Z);
	};

	const FIntVector PlayerGrid = World->WorldToGridPublic(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 20));
	const FIntVector Up(0, 0, 1);
	const FVector LookDown(0.3f, 0.f, -0.95f);
	TArray<FIntVector> Built;
	const auto Build = [World, &Built](const FIntVector& Pos, EBlockType Type)
	{
		if (World->PlaceBlockAt(Pos, Type))
		{
			Built.Add(Pos);
		}
	};
	Check(World->UseBlockAt(Base) == false, TEXT("klik u zrak ne radi nista"));

	// 1. Poluga: klik je prebaci, drugi klik vrati; izgled prati stanje, obris ostaje isti
	{
		const FIntVector Floor = Base;
		Build(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + Up;
		const bool bPlaced = World->PlaceItemAt(Pos, EItemType::Lever, Up, LookDown);
		Built.Add(Pos);
		const FString Initial = Property(Pos, TEXT("powered"));
		const uint16 ModelOff = World->GetVisualKey(EBlockType::Lever, World->GetBlockStateAt(Pos)).Model;
		const FBox BoxOff = World->GetBlockOutlineBox(EBlockType::Lever, World->GetBlockStateAt(Pos));

		const bool bUsed = World->UseBlockAt(Pos);
		const FString AfterFirst = Property(Pos, TEXT("powered"));
		const uint16 ModelOn = World->GetVisualKey(EBlockType::Lever, World->GetBlockStateAt(Pos)).Model;
		const FBox BoxOn = World->GetBlockOutlineBox(EBlockType::Lever, World->GetBlockStateAt(Pos));
		const bool bInstanceOn = World->HasBlockInstance(Pos);
		const FString FaceAfter = Property(Pos, TEXT("face"));

		World->UseBlockAt(Pos);
		const FString AfterSecond = Property(Pos, TEXT("powered"));
		Check(bPlaced && bUsed && Initial == TEXT("false") && AfterFirst == TEXT("true") && AfterSecond == TEXT("false")
			&& ModelOff != ModelOn && bInstanceOn && FaceAfter == TEXT("floor")
			&& BoxOff.Min.Equals(BoxOn.Min, 0.1) && BoxOff.Max.Equals(BoxOn.Max, 0.1),
			FString::Printf(TEXT("poluga: powered %s -> %s -> %s (false, true, false), model %d pa %d (razliciti), obris ukljucene %s kao iskljucene %s"),
				*Initial, *AfterFirst, *AfterSecond, (int32)ModelOff, (int32)ModelOn, *BoxText(BoxOn), *BoxText(BoxOff)));
	}

	// 2. Gumb: pritisne se, klik dok je pritisnut ne radi nista, vrati se sam nakon 20 tickova
	{
		const FIntVector Floor = Base + FIntVector(3, 0, 0);
		Build(Floor, EBlockType::Stone);
		const FIntVector Pos = Floor + Up;
		const bool bPlaced = World->PlaceItemAt(Pos, EItemType::StoneButton, Up, LookDown);
		Built.Add(Pos);
		const FBlockDefinition* ButtonDef = Registry->GetBlockDefinition(EBlockType::StoneButton);
		const int32 PressTicks = ButtonDef && ButtonDef->Behavior == EBlockBehavior::Button
			? static_cast<const FButtonBlock&>(ButtonDef->GetBehavior()).GetPressTicks() : 0;

		const bool bUsed = World->UseBlockAt(Pos);
		const FString Pressed = Property(Pos, TEXT("powered"));
		const FBox PressedBox = World->GetBlockOutlineBox(EBlockType::StoneButton, World->GetBlockStateAt(Pos));
		for (int32 i = 0; i < 5; i++)
		{
			World->GetClock()->StepServerTick();
		}
		const bool bUsedAgain = World->UseBlockAt(Pos);
		for (int32 i = 5; i < PressTicks - 1; i++)
		{
			World->GetClock()->StepServerTick();
		}
		const FString BeforeRelease = Property(Pos, TEXT("powered"));
		World->GetClock()->StepServerTick();
		const FString Released = Property(Pos, TEXT("powered"));
		const FBox ReleasedBox = World->GetBlockOutlineBox(EBlockType::StoneButton, World->GetBlockStateAt(Pos));
		// Visina obrisa u Minecraftovim pikselima: 2 otpusten, 1 pritisnut
		const double PressedHeight = PressedBox.GetSize().Z / VoxelConstants::BlockSize * 16.0;
		const double ReleasedHeight = ReleasedBox.GetSize().Z / VoxelConstants::BlockSize * 16.0;
		Check(bPlaced && bUsed && bUsedAgain && PressTicks == 20 && Pressed == TEXT("true") && BeforeRelease == TEXT("true") && Released == TEXT("false")
			&& FMath::IsNearlyEqual(PressedHeight, 1.0, 0.05) && FMath::IsNearlyEqual(ReleasedHeight, 2.0, 0.05),
			FString::Printf(TEXT("gumb: nakon klika powered=%s, nakon %d tickova %s, nakon %d tickova %s (true, true, false); visina obrisa %.2f pa %.2f piksela (1 i 2)"),
				*Pressed, PressTicks - 1, *BeforeRelease, PressTicks, *Released, PressedHeight, ReleasedHeight));
	}

	// 3. Ploca prema mjestu klika (SlabBlock.getStateForPlacement i canBeReplaced)
	{
		const EItemType Slab = EItemType::SmoothStoneSlab;
		const FVector Look(1.f, 0.f, 0.f);
		const float Quarter = VoxelConstants::BlockSize * 0.25f;

		// Zid od dva kamena bloka; klik na njegovu zapadnu stranicu
		const FIntVector Wall = Base + FIntVector(8, 0, 0);
		Build(Wall, EBlockType::Stone);
		Build(Wall + Up, EBlockType::Stone);
		const FIntVector West(-1, 0, 0);

		// Gornja polovica stranice -> gornja ploca; donja polovica -> donja ploca
		const FIntVector HighPos = Wall + Up + West;
		const FVector HighHit = World->GridToWorld(Wall.X, Wall.Y, Wall.Z + 1) + FVector(-VoxelConstants::BlockSize * 0.5f, 0.f, Quarter);
		World->PlaceItemAt(HighPos, Slab, West, Look, &HighHit);
		Built.Add(HighPos);
		const FIntVector LowPos = Wall + West;
		const FVector LowHit = World->GridToWorld(Wall.X, Wall.Y, Wall.Z) + FVector(-VoxelConstants::BlockSize * 0.5f, 0.f, -Quarter);
		World->PlaceItemAt(LowPos, Slab, West, Look, &LowHit);
		Built.Add(LowPos);
		Check(Property(HighPos, TEXT("type")) == TEXT("top") && Property(LowPos, TEXT("type")) == TEXT("bottom"),
			FString::Printf(TEXT("ploca na stranicu bloka: klik u gornju polovicu -> %s (top), u donju -> %s (bottom)"),
				*Property(HighPos, TEXT("type")), *Property(LowPos, TEXT("type"))));

		// Klik na gornju stranicu donje ploce istom plocom -> dvostruka, na istom mjestu
		const FVector TopOfLow = World->GridToWorld(LowPos.X, LowPos.Y, LowPos.Z);
		const bool bMerged = World->PlaceItemAt(LowPos + Up, Slab, Up, FVector(0.f, 0.f, -1.f), &TopOfLow);
		Check(bMerged && Property(LowPos, TEXT("type")) == TEXT("double") && World->GetBlockTypeAt(LowPos + Up) == EBlockType::SmoothStoneSlab
			&& Property(LowPos + Up, TEXT("type")) == TEXT("top"),
			FString::Printf(TEXT("ista ploca na donju plocu: %s (double); celija iznad i dalje %s"),
				*Property(LowPos, TEXT("type")), *Property(LowPos + Up, TEXT("type"))));

		// Klik na donju stranicu gornje ploce -> dvostruka
		const FIntVector Hanging = Base + FIntVector(8, 3, 2);
		Build(Hanging + Up, EBlockType::Stone);
		const FVector Underside = World->GridToWorld(Hanging.X, Hanging.Y, Hanging.Z + 1) + FVector(0.f, 0.f, -VoxelConstants::BlockSize * 0.5f);
		World->PlaceItemAt(Hanging, Slab, FIntVector(0, 0, -1), FVector(0.f, 0.f, 1.f), &Underside);
		Built.Add(Hanging);
		const FString HangingType = Property(Hanging, TEXT("type"));
		const FVector UndersideOfSlab = World->GridToWorld(Hanging.X, Hanging.Y, Hanging.Z);
		const bool bMergedTop = World->PlaceItemAt(Hanging + FIntVector(0, 0, -1), Slab, FIntVector(0, 0, -1), FVector(0.f, 0.f, 1.f), &UndersideOfSlab);
		Check(HangingType == TEXT("top") && bMergedTop && Property(Hanging, TEXT("type")) == TEXT("double")
			&& World->GetBlockTypeAt(Hanging + FIntVector(0, 0, -1)) == EBlockType::Air,
			FString::Printf(TEXT("ploca na donju stranicu bloka: %s (top); ista ploca odozdo: %s (double), celija ispod %s"),
				*HangingType, *Property(Hanging, TEXT("type")),
				World->GetBlockTypeAt(Hanging + FIntVector(0, 0, -1)) == EBlockType::Air ? TEXT("prazna") : TEXT("ZAUZETA")));

		// Klik na dvostruku plocu postavlja novu u susjednu celiju
		const FVector TopOfDouble = World->GridToWorld(Hanging.X, Hanging.Y, Hanging.Z) + FVector(-VoxelConstants::BlockSize * 0.5f, 0.f, -Quarter);
		const bool bBeside = World->PlaceItemAt(Hanging + West, Slab, West, Look, &TopOfDouble);
		Built.Add(Hanging + West);
		Check(bBeside && Property(Hanging, TEXT("type")) == TEXT("double") && Property(Hanging + West, TEXT("type")) == TEXT("bottom"),
			FString::Printf(TEXT("klik na dvostruku plocu: ona ostaje %s, nova u susjednoj celiji je %s (bottom)"),
				*Property(Hanging, TEXT("type")), *Property(Hanging + West, TEXT("type"))));
	}

	for (int32 Index = Built.Num() - 1; Index >= 0; Index--)
	{
		World->DestroyBlockAt(Built[Index], /*bDropItems=*/false);
	}

	Finish();
	return 1.0f;
}

#endif
