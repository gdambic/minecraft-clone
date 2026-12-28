// voxel.connecttest: spajanje ograda, zidova, staklenih ploca i resetki sa susjedima (Docs/PLAN_AllBlocks.md, korak 4b;
// [CONNECT] u logu). Headless run se nakon testa sam ugasi.

#include "VoxelTest.h"

#if !UE_BUILD_SHIPPING

#include "BlockRegistry.h"
#include "FirstPersonCharacter.h"
#include "MinecraftClone.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"

using namespace VoxelGrid;

namespace
{
	FString StateText(const FBlockDefinition* Def, uint16 State)
	{
		if (!Def)
		{
			return TEXT("?");
		}
		TArray<FString> Parts;
		for (const TCHAR* Name : { TEXT("north"), TEXT("east"), TEXT("south"), TEXT("west"), TEXT("up") })
		{
			const FString Value = Def->GetStatePropertyValue(State, Name);
			if (!Value.IsEmpty())
			{
				Parts.Add(FString::Printf(TEXT("%c=%s"), Name[0], *Value));
			}
		}
		return FString::Join(Parts, TEXT(","));
	}
}

class FConnectTest : public FVoxelTest
{
public:
	FConnectTest() : FVoxelTest(TEXT("[CONNECT]"), LogVoxelBlocks) {}

protected:
	virtual float Run(const TArray<FString>& Args) override;
};

static TVoxelTestCommand<FConnectTest> GConnectTestCommand(
	TEXT("voxel.connecttest"),
	TEXT("Provjeri spajanje ograda, zidova, staklenih ploca i resetki sa susjedima."));

float FConnectTest::Run(const TArray<FString>& Args)
{
	AVoxelWorld* World = VoxelWorld.Get();
	if (!Player.IsValid() || !Registry.IsValid())
	{
		Warn(TEXT("test: nema igraca ili registryja"));
		return 0.f;
	}

	const auto At = [World, this](const FIntVector& Pos)
	{
		return StateText(Registry->GetBlockDefinition(World->GetBlockTypeAt(Pos)), World->GetBlockStateAt(Pos));
	};

	const FIntVector PlayerGrid = World->WorldToGridPublic(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector North(0, -1, 0), East(1, 0, 0), South(0, 1, 0), West(-1, 0, 0), Up(0, 0, 1);
	TArray<FIntVector> Built;
	// Kao postavljanje igraca (getStateForPlacement): blok odmah dobiva stanje po susjedima
	const auto Place = [World, &Built](const FIntVector& Pos, EBlockType Type)
	{
		World->PlaceBlockAt(Pos, Type);
		World->UpdateConnections(Pos);
		Built.AddUnique(Pos);
	};
	const auto Clear = [World, &Built]()
	{
		for (const FIntVector& Pos : Built)
		{
			World->SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		}
		Built.Reset();
	};

	// 1. Ograda: drvene ograde se spajaju medusobno i s kamenom, ne s liscem ni sa zidom
	{
		const FIntVector A = Base;
		Place(A, EBlockType::OakFence);
		const FString Alone = At(A);
		Place(A + East, EBlockType::SpruceFence);
		Place(A + North, EBlockType::Stone);
		Place(A + West, EBlockType::OakLeaves);
		Place(A + South, EBlockType::CobblestoneWall);
		const FString Around = At(A);
		const FString Other = At(A + East);
		Clear();
		Check(Alone == TEXT("n=false,e=false,s=false,w=false") && Around == TEXT("n=true,e=true,s=false,w=false")
			&& Other == TEXT("n=false,e=false,s=false,w=true"),
			FString::Printf(TEXT("ograda: sama %s; uz smrekovu ogradu (e), kamen (n), lisce (w), zid (s) %s; smrekova %s"),
				*Alone, *Around, *Other));
	}

	// 2. Staklena ploca i resetke: spajaju se s pločama, resetkama, zidom i punom kockom (staklo)
	{
		const FIntVector A = Base + FIntVector(4, 0, 0);
		Place(A, EBlockType::GlassPane);
		Place(A + North, EBlockType::Glass);
		Place(A + East, EBlockType::IronBars);
		Place(A + South, EBlockType::CobblestoneWall);
		const FString Pane = At(A);
		const FString Bars = At(A + East);
		Place(A + West, EBlockType::RedStainedGlassPane);
		const FString Red = At(A + West);
		Clear();
		Check(Pane == TEXT("n=true,e=true,s=true,w=false") && Bars == TEXT("n=false,e=false,s=false,w=true")
			&& Red == TEXT("n=false,e=true,s=false,w=false"),
			FString::Printf(TEXT("ploca: uz staklo (n), resetke (e), zid (s) %s; resetke %s; crvena ploca zapadno %s"), *Pane, *Bars, *Red));
	}

	// 3. Zid: sam ima stup; ravan niz bez stupa; kut sa stupom; kamen iznad -> visoke strane;
	//    baklja na ravnom zidu digne stup (wall_post_override)
	{
		const FIntVector A = Base + FIntVector(8, 0, 0);
		Place(A, EBlockType::CobblestoneWall);
		const FString Alone = At(A);
		Place(A + North, EBlockType::CobblestoneWall);
		Place(A + South, EBlockType::CobblestoneWall);
		const FString Straight = At(A);
		Place(A + Up, EBlockType::Stone);
		const FString Covered = At(A);
		World->SetBlockType(A.X, A.Y, A.Z + 1, EBlockType::Air);
		World->UpdateConnections(A);
		Place(A + Up, EBlockType::Torch);
		const FString WithTorch = At(A);
		World->SetBlockType(A.X, A.Y, A.Z + 1, EBlockType::Air);
		World->UpdateConnections(A);
		Place(A + East, EBlockType::CobblestoneWall);
		const FString Corner = At(A);
		Clear();
		Check(Alone == TEXT("n=none,e=none,s=none,w=none,u=true") && Straight == TEXT("n=low,e=none,s=low,w=none,u=false")
			&& Covered == TEXT("n=tall,e=none,s=tall,w=none,u=false") && WithTorch == TEXT("n=low,e=none,s=low,w=none,u=true")
			&& Corner == TEXT("n=low,e=low,s=low,w=none,u=true"),
			FString::Printf(TEXT("zid: sam %s; ravan %s; kamen iznad %s; baklja iznad %s; s istocnim krakom %s"),
				*Alone, *Straight, *Covered, *WithTorch, *Corner));
	}

	// 4. Zid na zidu sa stupom: donji zid dobiva stup od gornjeg (above.up)
	{
		const FIntVector A = Base + FIntVector(12, 0, 0);
		Place(A, EBlockType::StoneBrickWall);
		Place(A + North, EBlockType::StoneBrickWall);
		Place(A + South, EBlockType::StoneBrickWall);
		const FString Before = At(A);
		Place(A + Up, EBlockType::StoneBrickWall);
		const FString After = At(A);
		const FString Top = At(A + Up);
		Clear();
		Check(Before == TEXT("n=low,e=none,s=low,w=none,u=false") && After == TEXT("n=low,e=none,s=low,w=none,u=true")
			&& Top == TEXT("n=none,e=none,s=none,w=none,u=true"),
			FString::Printf(TEXT("zid na zidu: donji prije %s, s gornjim zidom %s (stup), gornji %s"), *Before, *After, *Top));
	}

	// 5. Uklonjeni susjed: ograda se odspoji
	{
		const FIntVector A = Base + FIntVector(16, 0, 0);
		Place(A, EBlockType::BirchFence);
		Place(A + East, EBlockType::BirchFence);
		const FString Joined = At(A);
		World->SetBlockType(A.X + 1, A.Y, A.Z, EBlockType::Air);
		const FString Apart = At(A);
		Clear();
		Check(Joined == TEXT("n=false,e=true,s=false,w=false") && Apart == TEXT("n=false,e=false,s=false,w=false"),
			FString::Printf(TEXT("odspajanje: uz ogradu %s, nakon uklanjanja %s"), *Joined, *Apart));
	}

	Finish();
	return 1.0f;
}

#endif
