// Vrata, poklopci i vrata ograde (Docs/PLAN_AllBlocks.md, korak 4d): voxel.doortest.
// Pravila su u PlaceItemAt, UseBlockAt, CanBlockSurvive i UpdateConnections, prepisana iz
// bytecodea DoorBlock, TrapDoorBlock i FenceGateBlock. Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockRegistry.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "PhysicsEngine/BodySetup.h"
#include "TimerManager.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

/**
 * voxel.doortest - provjeri vrata, poklopce i vrata ograde ([DOOR] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelDoorTestCmd(
	TEXT("voxel.doortest"),
	TEXT("Provjeri vrata, poklopce i vrata ograde: postavljanje, sarku, otvaranje, lom, koliziju i zvuk."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunDoorTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunDoorTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Player || !Registry)
	{
		UE_LOG(LogVoxelBlocks, Warning, TEXT("[DOOR] test: nema igraca ili registryja"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogVoxelBlocks, Log, TEXT("[DOOR] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* Def = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return Def ? Def->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString();
	};
	TSet<AItemDrop*> Seen;
	for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
	{
		Seen.Add(*It);
	}
	const auto NewDrops = [this, &Seen]()
	{
		TMap<EItemType, int32> Result;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				Result.FindOrAdd(It->ItemType)++;
				It->Destroy();
			}
		}
		return Result;
	};

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X, PlayerGrid.Y, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector Up(0, 0, 1);
	const FIntVector East(1, 0, 0), North(0, -1, 0);
	const FVector LookEast(0.95, 0.05, -0.3);
	TArray<FIntVector> Built;
	const auto Floor = [this, &Built](const FIntVector& Pos)
	{
		PlaceBlockAt(Pos, EBlockType::Stone);
		Built.AddUnique(Pos);
	};

	// 1. Vrata: dvije polovice istog smjera i sarke; desni klik otvara obje; zeljezna se ne otvaraju
	{
		const FIntVector Pos = Base + Up;
		Floor(Base);
		const FVector Hit = GridToWorld(Base.X, Base.Y, Base.Z) + FVector(0, -30, BlockSize * 0.5);
		const bool bPlaced = PlaceItemAt(Pos, EItemType::OakDoor, Up, LookEast, &Hit);
		const FString Lower = Property(Pos, TEXT("half")) + TEXT(" ") + Property(Pos, TEXT("facing")) + TEXT(" ") + Property(Pos, TEXT("hinge"));
		const FString Upper = Property(Pos + Up, TEXT("half")) + TEXT(" ") + Property(Pos + Up, TEXT("facing")) + TEXT(" ") + Property(Pos + Up, TEXT("hinge"));
		const bool bUsed = UseBlockAt(Pos + Up, LookEast);
		const FString OpenLower = Property(Pos, TEXT("open"));
		const FString OpenUpper = Property(Pos + Up, TEXT("open"));

		const FIntVector IronPos = Base + FIntVector(0, 3, 1);
		Floor(IronPos - Up);
		PlaceItemAt(IronPos, EItemType::IronDoor, Up, LookEast);
		const bool bIronUsed = UseBlockAt(IronPos, LookEast);
		const FString IronOpen = Property(IronPos, TEXT("open"));

		Check(bPlaced && Lower == TEXT("lower east left") && Upper == TEXT("upper east left") && bUsed
			&& OpenLower == TEXT("true") && OpenUpper == TEXT("true") && !bIronUsed && IronOpen == TEXT("false"),
			FString::Printf(TEXT("vrata: donja %s, gornja %s (lower/upper east left); klik na gornju -> open %s i %s (true true); zeljezna klik %s, open %s"),
				*Lower, *Upper, *OpenLower, *OpenUpper, bIronUsed ? TEXT("POTROSEN") : TEXT("prolazi"), *IronOpen));

		// 2. Lom gornje polovice: donja nestaje i ispusti jedna vrata (tablica plijena: half=lower)
		DestroyBlockAt(Pos + Up, true);
		const TMap<EItemType, int32> Drops = NewDrops();
		Check(GetBlockTypeAt(Pos) == EBlockType::Air && GetBlockTypeAt(Pos + Up) == EBlockType::Air && Drops.FindRef(EItemType::OakDoor) == 1 && Drops.Num() == 1,
			FString::Printf(TEXT("lom gornje polovice: donja %s, ispalo vrata %d (1)"),
				GetBlockTypeAt(Pos) == EBlockType::Air ? TEXT("nestala") : TEXT("OSTALA"), Drops.FindRef(EItemType::OakDoor)));
		DestroyBlockAt(IronPos, false);
		NewDrops();
	}

	// 3. Sarka: puni blok desno od vrata (gledano iz smjera pogleda) daje desnu sarku, lijevo lijevu
	{
		const FIntVector Pos = Base + FIntVector(4, 0, 1);
		Floor(Pos - Up);
		// Pogled na istok: lijevo je sjever (-Y), desno jug (+Y)
		Floor(Pos + FIntVector(0, 1, 0));
		PlaceItemAt(Pos, EItemType::OakDoor, Up, LookEast);
		const FString WithRight = Property(Pos, TEXT("hinge"));
		DestroyBlockAt(Pos, false);
		SetBlockType(Pos.X, Pos.Y + 1, Pos.Z, EBlockType::Air);
		Floor(Pos + FIntVector(0, -1, 0));
		PlaceItemAt(Pos, EItemType::OakDoor, Up, LookEast);
		const FString WithLeft = Property(Pos, TEXT("hinge"));
		DestroyBlockAt(Pos, false);
		NewDrops();
		Check(WithRight == TEXT("right") && WithLeft == TEXT("left"),
			FString::Printf(TEXT("sarka: blok desno %s (right), blok lijevo %s (left)"), *WithRight, *WithLeft));
	}

	// 4. Poklopac: klik na bocnu stranicu u gornju polovicu -> facing te stranice, top; klik na pod -> bottom
	{
		const FIntVector Wall = Base + FIntVector(8, 0, 1);
		Floor(Wall);
		const FIntVector Pos = Wall + East;
		const FVector Hit = GridToWorld(Wall.X, Wall.Y, Wall.Z) + FVector(BlockSize * 0.5, 0, 20);
		PlaceItemAt(Pos, EItemType::OakTrapdoor, East, LookEast * -1, &Hit);
		const FString Side = Property(Pos, TEXT("facing")) + TEXT(" ") + Property(Pos, TEXT("half"));
		UseBlockAt(Pos, LookEast);
		const FString Opened = Property(Pos, TEXT("open"));
		DestroyBlockAt(Pos, false);
		PlaceItemAt(Wall + Up, EItemType::OakTrapdoor, Up, LookEast);
		const FString OnTop = Property(Wall + Up, TEXT("facing")) + TEXT(" ") + Property(Wall + Up, TEXT("half"));
		DestroyBlockAt(Wall + Up, false);
		NewDrops();
		Check(Side == TEXT("east top") && Opened == TEXT("true") && OnTop == TEXT("west bottom"),
			FString::Printf(TEXT("poklopac: na istocnu stranicu gore %s (east top), klik otvara %s; na pod, pogled na istok %s (west bottom)"),
				*Side, *Opened, *OnTop));
	}

	// 5. Vrata ograde: gledaju u smjeru pogleda, otvaraju se od igraca, otvorena su prolazna;
	//    ograda se spaja s vratima okrenutim okomito, in_wall izmedu zidova
	{
		const FIntVector Pos = Base + FIntVector(12, 0, 1);
		Floor(Pos - Up);
		PlaceItemAt(Pos, EItemType::OakFenceGate, Up, LookEast);
		const FString Facing = Property(Pos, TEXT("facing"));
		UseBlockAt(Pos, LookEast * -1);
		const FString OpenFacing = Property(Pos, TEXT("facing")) + TEXT(" ") + Property(Pos, TEXT("open"));
		const FBlockDefinition* GateDef = Registry->GetBlockDefinition(EBlockType::OakFenceGate);
		const bool bOpenPassable = GateDef && IsModelPassable(*GateDef, GateDef->GetStateModel(GetBlockStateAt(Pos)));
		UseBlockAt(Pos, LookEast);
		const bool bClosedSolid = GateDef && !IsModelPassable(*GateDef, GateDef->GetStateModel(GetBlockStateAt(Pos)));

		// Ograda sjeverno od vrata okrenutih na istok: vrata se protezu sjever-jug, pa se spaja
		PlaceBlockAt(Pos + North, EBlockType::OakFence);
		UpdateConnections(Pos + North);
		Built.Add(Pos + North);
		const FString FenceSouth = Property(Pos + North, TEXT("south"));

		// Zidovi s bocnih strana (sjever i jug) -> in_wall
		SetBlockType(Pos.X, Pos.Y - 1, Pos.Z, EBlockType::Air);
		PlaceBlockAt(Pos + North, EBlockType::CobblestoneWall);
		PlaceBlockAt(Pos - North, EBlockType::CobblestoneWall);
		Built.Add(Pos - North);
		const FString InWall = Property(Pos, TEXT("in_wall"));
		Check(Facing == TEXT("east") && OpenFacing == TEXT("west true") && bOpenPassable && bClosedSolid
			&& FenceSouth == TEXT("true") && InWall == TEXT("true"),
			FString::Printf(TEXT("vrata ograde: %s (east); otvorena od igraca s istoka %s (west true), otvorena %s, zatvorena %s; ograda sjeverno south=%s (true); medu zidovima in_wall=%s (true)"),
				*Facing, *OpenFacing, bOpenPassable ? TEXT("prolazna") : TEXT("NISU prolazna"), bClosedSolid ? TEXT("cvrsta") : TEXT("PROLAZNA"),
				*FenceSouth, *InWall));
		DestroyBlockAt(Pos, false);
		NewDrops();
	}

	// 6. Kolizija ograde iz Minecrafta: visoka 1.5 bloka (24 piksela)
	{
		const FBlockDefinition* FenceDef = Registry->GetBlockDefinition(EBlockType::SpruceFence);
		UStaticMesh* Mesh = FenceDef ? GetModelMesh(EBlockType::SpruceFence, FenceDef->GetStateModel(0)) : nullptr;
		float Top = 0.f;
		if (Mesh && Mesh->GetBodySetup())
		{
			for (const FKBoxElem& Box : Mesh->GetBodySetup()->AggGeom.BoxElems)
			{
				Top = FMath::Max(Top, (float)(Box.Center.Z + Box.Z * 0.5));
			}
		}
		// Celija je od -50 do 50; vrh kolizije 1.5 bloka iznad dna je na 100
		Check(FMath::IsNearlyEqual(Top, BlockSize, 0.5f), FString::Printf(TEXT("ograda: vrh kolizije %.1f (%.1f, 1.5 bloka)"), Top, BlockSize));
	}

	// 7. Zvuk desnog klika po Minecraftovom dogadaju
	{
		float Volume = 0.f, Pitch = 0.f;
		USoundBase* Door = Registry->GetUseSound(EBlockType::OakDoor, true, Volume, Pitch);
		USoundBase* Button = Registry->GetUseSound(EBlockType::StoneButton, true, Volume, Pitch);
		const float ButtonVolume = Volume, ButtonPitch = Pitch;
		USoundBase* Gate = Registry->GetUseSound(EBlockType::OakFenceGate, false, Volume, Pitch);
		Check(Door && Button && Gate && FMath::IsNearlyEqual(ButtonVolume, 0.3f) && FMath::IsNearlyEqual(ButtonPitch, 0.6f),
			FString::Printf(TEXT("zvuk: vrata %s, kameni gumb %s (glasnoca %.2f, visina %.2f iz sounds.json), vrata ograde %s"),
				Door ? *Door->GetName() : TEXT("NEMA"), Button ? *Button->GetName() : TEXT("NEMA"), ButtonVolume, ButtonPitch,
				Gate ? *Gate->GetName() : TEXT("NEMA")));
	}

	for (const FIntVector& Pos : Built)
	{
		SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
	}
	NewDrops();

	UE_LOG(LogVoxelBlocks, Log, TEXT("[DOOR] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.0f;
}
