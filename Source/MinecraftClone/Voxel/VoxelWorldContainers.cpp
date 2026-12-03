// Spremnici (Docs/PLAN_AllBlocks.md, korak 7, dio 7a): skrinja (ChestBlock, ChestBlockEntity, ChestLidController)
// i bacva (BarrelBlock, BarrelBlockEntity). Prepisano iz bytecodea 1.21.11. Ovdje su postavljanje i spajanje u
// dvostruku skrinju (getStateForPlacement, updateShape), blokovi ciji se sadrzaj otvara, otvaranje i zatvaranje
// (ContainerOpenersCounter: zvuk, poklopac, svojstvo open bacve), poklopac skrinje i voxel.chesttest. Polja
// otvorenog spremnika su u UInventoryComponent, a prozor je UContainerScreenWidget.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockModel.h"
#include "BlockPartActor.h"
#include "BlockRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "CraftingRecipe.h"
#include "CraftingRecipeRegistry.h"
#include "EngineUtils.h"
#include "FirstPersonCharacter.h"
#include "HAL/IConsoleManager.h"
#include "InventoryComponent.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "TimerManager.h"

using namespace VoxelGrid;

namespace
{
	/** ChestLidController.tickLid: poklopac se po ticku pomakne za 0.1 prema otvorenom ili zatvorenom */
	constexpr float GLidStep = 0.1f;

	/** Direction.getClockWise gledano odozgo: north -> east -> south -> west */
	FIntVector ClockWise(const FIntVector& Direction)
	{
		return FIntVector(-Direction.Y, Direction.X, 0);
	}

	FIntVector CounterClockWise(const FIntVector& Direction)
	{
		return FIntVector(Direction.Y, -Direction.X, 0);
	}

	/** ChestBlock.getConnectedDirection: lijeva polovica ima par u smjeru kazaljke od facing, desna obrnuto */
	FIntVector ChestConnectedDirection(const FBlockDefinition& Def, uint16 State)
	{
		const FIntVector Facing = Def.GetFacing(State);
		return Def.GetStatePropertyValue(State, TEXT("type")) == TEXT("left") ? ClockWise(Facing) : CounterClockWise(Facing);
	}
}

uint16 AVoxelWorld::GetChestPlacementState(const FBlockDefinition& Def, EBlockType Type, const FIntVector& Pos,
	const FIntVector& Horizontal, const FIntVector& ClickedFace, bool bSecondaryUse) const
{
	// ChestBlock.candidatePartnerFacing: jednostruka skrinja iste vrste na At daje svoj smjer
	const auto CandidatePartnerFacing = [this, &Def, Type](const FIntVector& At)
	{
		if (!ChestCanConnectTo(Type, GetBlockTypeAt(At)))
		{
			return FIntVector::ZeroValue;
		}
		const uint16 Other = GetBlockStateAt(At);
		return Def.GetStatePropertyValue(Other, TEXT("type")) == TEXT("single") ? Def.GetFacing(Other) : FIntVector::ZeroValue;
	};

	FIntVector Facing = Horizontal * -1;
	const TCHAR* ChestType = TEXT("single");
	// Shift i klik na bocnu stranicu jednostruke skrinje: nova se spoji s njom ako ona ne gleda duz kliknute osi
	const bool bHorizontalFace = ClickedFace.Z == 0 && ClickedFace != FIntVector::ZeroValue;
	if (bHorizontalFace && bSecondaryUse)
	{
		const FIntVector Partner = CandidatePartnerFacing(Pos - ClickedFace);
		if (Partner != FIntVector::ZeroValue && (Partner.X == 0) != (ClickedFace.X == 0))
		{
			Facing = Partner;
			ChestType = CounterClockWise(Facing) == ClickedFace * -1 ? TEXT("right") : TEXT("left");
		}
	}
	// ChestBlock.getChestType: bez Shifta se spoji s jednostrukom skrinjom istog smjera lijevo ili desno
	if (FCString::Strcmp(ChestType, TEXT("single")) == 0 && !bSecondaryUse)
	{
		if (Facing == CandidatePartnerFacing(Pos + ClockWise(Facing)))
		{
			ChestType = TEXT("left");
		}
		else if (Facing == CandidatePartnerFacing(Pos + CounterClockWise(Facing)))
		{
			ChestType = TEXT("right");
		}
	}
	const uint16 State = Def.WithStatePropertyValue(0, TEXT("facing"), BlockFacing::NameFromDirection(Facing));
	return Def.WithStatePropertyValue(State, TEXT("type"), ChestType);
}

uint16 AVoxelWorld::GetChestConnectedState(const FBlockDefinition& Def, EBlockType Type, const FIntVector& Pos, uint16 State) const
{
	// ChestBlock.updateShape: polovica ciji par vise nije skrinja postaje jednostruka; jednostruka postaje
	// suprotna polovica susjedne skrinje istog smjera koja je u paru prema njoj
	const FString ChestType = Def.GetStatePropertyValue(State, TEXT("type"));
	if (ChestType != TEXT("single"))
	{
		return ChestCanConnectTo(Type, GetBlockTypeAt(Pos + ChestConnectedDirection(Def, State)))
			? State : Def.WithStatePropertyValue(State, TEXT("type"), TEXT("single"));
	}
	const FIntVector Facing = Def.GetFacing(State);
	for (const FIntVector& Side : { FIntVector(0, -1, 0), FIntVector(1, 0, 0), FIntVector(0, 1, 0), FIntVector(-1, 0, 0) })
	{
		if (!ChestCanConnectTo(Type, GetBlockTypeAt(Pos + Side)))
		{
			continue;
		}
		const uint16 Other = GetBlockStateAt(Pos + Side);
		const FString OtherType = Def.GetStatePropertyValue(Other, TEXT("type"));
		if (OtherType != TEXT("single") && Def.GetFacing(Other) == Facing && ChestConnectedDirection(Def, Other) == Side * -1)
		{
			return Def.WithStatePropertyValue(State, TEXT("type"), OtherType == TEXT("left") ? TEXT("right") : TEXT("left"));
		}
	}
	return State;
}

bool AVoxelWorld::ChestCanConnectTo(EBlockType Type, EBlockType Other) const
{
	if (Type == Other)
	{
		return true;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	return Registry && BehaviorByType[(uint16)Other] == EBlockBehavior::Chest && Registry->HasBlockTag(Type, TEXT("copper_chests"))
		&& Registry->HasBlockTag(Other, TEXT("copper_chests"));
}

EBlockType AVoxelWorld::ResolveCopperChestPlacement(const FBlockDefinition& Def, const FIntVector& Pos, uint16& InOutState) const
{
	// getLeastOxidizedChestOfConnectedBlocks: druga polovica je bakrena skrinja; ako vosak ima samo jedna, obje se
	// gledaju bez voska (unwaxBlock); pobjeduje manje oksidirana, a nova pri jednakom stupnju zadrzi svoju vrstu
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry || Def.GetStatePropertyValue(InOutState, TEXT("type")) == TEXT("single") || !Registry->HasBlockTag(Def.BlockType, TEXT("copper_chests")))
	{
		return Def.BlockType;
	}
	const EBlockType PartnerType = GetBlockTypeAt(Pos + ChestConnectedDirection(Def, InOutState));
	const FBlockDefinition* Partner = Registry->GetBlockDefinition(PartnerType);
	if (!Partner || !Registry->HasBlockTag(PartnerType, TEXT("copper_chests")))
	{
		return Def.BlockType;
	}
	EBlockType Mine = Def.BlockType;
	EBlockType Theirs = PartnerType;
	const bool bMineWaxed = Def.UnwaxedBlock != EBlockType::Air;
	if (bMineWaxed != (Partner->UnwaxedBlock != EBlockType::Air))
	{
		Mine = bMineWaxed ? Def.UnwaxedBlock : Mine;
		Theirs = bMineWaxed ? Theirs : Partner->UnwaxedBlock;
	}
	const EBlockType Result = GetCopperAge(Mine) <= GetCopperAge(Theirs) ? Mine : Theirs;
	const FBlockDefinition* ResultDef = Registry->GetBlockDefinition(Result);
	if (!ResultDef)
	{
		return Def.BlockType;
	}
	InOutState = ResultDef->WithPropertiesOf(Def, InOutState);
	return Result;
}

void AVoxelWorld::SyncChestPartner(const FIntVector& Pos)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::Chest ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return;
	}
	const uint16 State = GetBlockStateAt(Pos);
	if (Def->GetStatePropertyValue(State, TEXT("type")) == TEXT("single"))
	{
		return;
	}
	const FIntVector Other = Pos + ChestConnectedDirection(*Def, State);
	const EBlockType OtherType = GetBlockTypeAt(Other);
	const FBlockDefinition* OtherDef = OtherType != Type && ChestCanConnectTo(Type, OtherType) ? Registry->GetBlockDefinition(OtherType) : nullptr;
	if (!OtherDef)
	{
		return;
	}
	// Sadrzaj ostaje (shouldChangedStateKeepBlockEntity: nova vrsta je u oznaci copper_chests)
	if (FBlockEntity* Entity = BlockEntities.Find(Other))
	{
		Entity->Type = Type;
	}
	SetBlockType(Other.X, Other.Y, Other.Z, Type, Def->WithPropertiesOf(*OtherDef, GetBlockStateAt(Other)));
}

bool AVoxelWorld::GetContainerPositions(const FIntVector& Pos, TArray<FIntVector>& OutPositions) const
{
	OutPositions.Reset();
	const EBlockType Type = GetBlockTypeAt(Pos);
	const EBlockBehavior Behavior = BehaviorByType[(uint16)Type];
	if (Behavior == EBlockBehavior::Barrel)
	{
		OutPositions.Add(Pos);
		return true;
	}
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const FBlockDefinition* Def = Registry && Behavior == EBlockBehavior::Chest ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}

	// ChestBlock.isChestBlockedAt: iznad skrinje je vodic redstonea (puna kocka; macka se ne gleda, macaka nema)
	const auto IsBlocked = [this, Registry](const FIntVector& At)
	{
		return Registry->HasBlockTag(GetBlockTypeAt(At + FIntVector(0, 0, 1)), TEXT("redstone_conductor"));
	};
	if (IsBlocked(Pos))
	{
		return false;
	}

	// DoubleBlockCombiner.combineWithNeigbour: par je skrinja iste vrste i smjera, druga polovica; prva
	// (FIRST, gornjih 27 polja) je desna polovica
	const uint16 State = GetBlockStateAt(Pos);
	const FString ChestType = Def->GetStatePropertyValue(State, TEXT("type"));
	if (ChestType != TEXT("single"))
	{
		const FIntVector Other = Pos + ChestConnectedDirection(*Def, State);
		const uint16 OtherState = GetBlockStateAt(Other);
		const FString OtherType = Def->GetStatePropertyValue(OtherState, TEXT("type"));
		if (ChestCanConnectTo(Type, GetBlockTypeAt(Other)) && OtherType != TEXT("single") && OtherType != ChestType
			&& Def->GetFacing(OtherState) == Def->GetFacing(State))
		{
			if (IsBlocked(Other))
			{
				return false;
			}
			OutPositions.Add(ChestType == TEXT("right") ? Pos : Other);
			OutPositions.Add(ChestType == TEXT("right") ? Other : Pos);
			return true;
		}
	}
	OutPositions.Add(Pos);
	return true;
}

void AVoxelWorld::StartOpenContainer(const TArray<FIntVector>& Positions)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	for (const FIntVector& Pos : Positions)
	{
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
		int32& Openers = ContainerOpeners.FindOrAdd(Pos);
		if (!Def || Openers++ > 0)
		{
			continue;
		}
		const uint16 State = GetBlockStateAt(Pos);
		// playSound: glasnoca 0.5, visina nextFloat * 0.1 + 0.9
		const float Pitch = FMath::FRand() * 0.1f + 0.9f;
		if (Def->Behavior == EBlockBehavior::Chest)
		{
			// ChestBlockEntity.playSound: lijeva polovica ne svira, desna svira izmedu obje polovice
			ChestLids.FindOrAdd(Pos).bShouldBeOpen = true;
			const FString ChestType = Def->GetStatePropertyValue(State, TEXT("type"));
			if (ChestType != TEXT("left"))
			{
				const FVector Offset = ChestType == TEXT("right") ? FVector(ChestConnectedDirection(*Def, State)) * (BlockSize * 0.5f) : FVector::ZeroVector;
				PlayUseSoundAt(GridToWorld(Pos.X, Pos.Y, Pos.Z) + Offset, Type, true, 0.5f, Pitch);
			}
		}
		else if (Def->Behavior == EBlockBehavior::Barrel)
		{
			// BarrelBlockEntity.onOpen: svojstvo open, zvuk na prednjoj stranici
			SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("open"), TEXT("true")));
			PlayUseSoundAt(GridToWorld(Pos.X, Pos.Y, Pos.Z) + FVector(Def->GetFacing(State)) * (BlockSize * 0.5f), Type, true, 0.5f, Pitch);
		}
	}
}

void AVoxelWorld::StopOpenContainer(const TArray<FIntVector>& Positions)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	for (const FIntVector& Pos : Positions)
	{
		int32* Openers = ContainerOpeners.Find(Pos);
		if (!Openers || --(*Openers) > 0)
		{
			continue;
		}
		ContainerOpeners.Remove(Pos);
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Def)
		{
			continue;
		}
		const uint16 State = GetBlockStateAt(Pos);
		const float Pitch = FMath::FRand() * 0.1f + 0.9f;
		if (Def->Behavior == EBlockBehavior::Chest)
		{
			if (FChestLid* Lid = ChestLids.Find(Pos))
			{
				Lid->bShouldBeOpen = false;
			}
			const FString ChestType = Def->GetStatePropertyValue(State, TEXT("type"));
			if (ChestType != TEXT("left"))
			{
				const FVector Offset = ChestType == TEXT("right") ? FVector(ChestConnectedDirection(*Def, State)) * (BlockSize * 0.5f) : FVector::ZeroVector;
				PlayUseSoundAt(GridToWorld(Pos.X, Pos.Y, Pos.Z) + Offset, Type, false, 0.5f, Pitch);
			}
		}
		else if (Def->Behavior == EBlockBehavior::Barrel)
		{
			SetBlockStateAt(Pos, Def->WithStatePropertyValue(State, TEXT("open"), TEXT("false")));
			PlayUseSoundAt(GridToWorld(Pos.X, Pos.Y, Pos.Z) + FVector(Def->GetFacing(State)) * (BlockSize * 0.5f), Type, false, 0.5f, Pitch);
		}
	}
}

float AVoxelWorld::GetChestLidOpenness(const FIntVector& Pos) const
{
	const FChestLid* Lid = ChestLids.Find(Pos);
	return Lid ? Lid->Openness : 0.f;
}

ABlockPartActor* AVoxelWorld::GetChestLidActor(const FIntVector& Pos) const
{
	const FChestLid* Lid = ChestLids.Find(Pos);
	return Lid ? Lid->Actor.Get() : nullptr;
}

void AVoxelWorld::TickChestLids()
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry)
	{
		return;
	}
	for (auto It = ChestLids.CreateIterator(); It; ++It)
	{
		const FIntVector Pos = It.Key();
		FChestLid& Lid = It.Value();
		const EBlockType Type = GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = BehaviorByType[(uint16)Type] == EBlockBehavior::Chest ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Def)
		{
			// Skrinja razbijena (ili chunk otisao): poklopca vise nema
			if (Lid.Actor.IsValid())
			{
				Lid.Actor->Destroy();
			}
			ContainerOpeners.Remove(Pos);
			It.RemoveCurrent();
			continue;
		}

		// ChestLidController.tickLid
		Lid.PrevOpenness = Lid.Openness;
		if (!Lid.bShouldBeOpen && Lid.Openness > 0.f)
		{
			Lid.Openness = FMath::Max(Lid.Openness - GLidStep, 0.f);
		}
		else if (Lid.bShouldBeOpen && Lid.Openness < 1.f)
		{
			Lid.Openness = FMath::Min(Lid.Openness + GLidStep, 1.f);
		}

		// Podignut poklopac crta zaseban mesh, a instanca bloka tada ima samo donji dio (stanje lid=open)
		const bool bRaised = Lid.Openness > 0.f || Lid.PrevOpenness > 0.f;
		const uint16 State = GetBlockStateAt(Pos);
		const uint16 Wanted = Def->WithStatePropertyValue(State, TEXT("lid"), bRaised ? TEXT("open") : TEXT("closed"));
		if (Wanted != State)
		{
			SetBlockStateAt(Pos, Wanted);
		}
		if (!bRaised)
		{
			if (Lid.Actor.IsValid())
			{
				Lid.Actor->Destroy();
			}
			Lid.Actor = nullptr;
			if (!Lid.bShouldBeOpen)
			{
				It.RemoveCurrent();
			}
			continue;
		}

		// Mesh poklopca po vrsti skrinje (jednostruka, lijeva, desna), u prostoru sarke
		const FString Kind = Def->GetStatePropertyValue(Wanted, TEXT("type"));
		const FName MeshKey(*FString::Printf(TEXT("%s_%s"), *StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type), *Kind));
		UStaticMesh* Mesh = ChestLidMeshes.FindRef(MeshKey);
		const int32* ModelIndex = Def->ModelIndexByName.Find(Kind + TEXT("_lid"));
		const FBlockAssets* Assets = BlockAssetCache.Find(Type);
		if (!Mesh && ModelIndex && Def->Models.IsValidIndex(*ModelIndex) && Assets)
		{
			FBlockModel Model = *Def->Models[*ModelIndex];
			const FVector3f Shift = FVector3f(8.f) - Def->ChestLidPivot;
			for (FBlockModelQuad& Quad : Model.Quads)
			{
				for (FVector3f& Position : Quad.Positions)
				{
					Position += Shift;
				}
			}
			Mesh = BlockModel::BuildStaticMesh(this, FName(*FString::Printf(TEXT("SM_ChestLid_%s"), *MeshKey.ToString())), Model,
				Assets->Material, FBox(FVector(-BlockSize), FVector(BlockSize)), BlockSize);
			ChestLidMeshes.Add(MeshKey, Mesh);
		}
		if (!Lid.Actor.IsValid())
		{
			FActorSpawnParameters Params;
			Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			Lid.Actor = GetWorld()->SpawnActor<ABlockPartActor>(ABlockPartActor::StaticClass(), FTransform(GridToWorld(Pos.X, Pos.Y, Pos.Z)), Params);
		}
		if (Lid.Actor.IsValid() && Lid.Actor->GetPartComponent()->GetStaticMesh() != Mesh)
		{
			Lid.Actor->SetPartMesh(Mesh);
		}
	}
}

void AVoxelWorld::UpdateChestLidVisuals(float Partial)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	if (!Registry || ChestLids.Num() == 0)
	{
		return;
	}
	const auto LerpOpenness = [this, Partial](const FIntVector& At)
	{
		const FChestLid* Lid = ChestLids.Find(At);
		return Lid ? FMath::Lerp(Lid->PrevOpenness, Lid->Openness, Partial) : 0.f;
	};
	for (TPair<FIntVector, FChestLid>& Pair : ChestLids)
	{
		ABlockPartActor* Actor = Pair.Value.Actor.Get();
		const EBlockType Type = GetBlockTypeAt(Pair.Key);
		const FBlockDefinition* Def = Actor ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Def || Def->Behavior != EBlockBehavior::Chest)
		{
			continue;
		}
		const uint16 State = GetBlockStateAt(Pair.Key);
		// ChestBlock.opennessCombiner: dvostruka skrinja uzima vecu otvorenost polovica
		float Open = LerpOpenness(Pair.Key);
		if (Def->GetStatePropertyValue(State, TEXT("type")) != TEXT("single"))
		{
			Open = FMath::Max(Open, LerpOpenness(Pair.Key + ChestConnectedDirection(*Def, State)));
		}
		// ChestRenderer.submit: 1 - (1 - o)^3; ChestModel.setupAnim: poklopac i brava xRot = -o * pi/2
		Open = 1.f - (1.f - Open) * (1.f - Open) * (1.f - Open);
		const float Angle = -Open * UE_HALF_PI;
		const float C = FMath::Cos(Angle);
		const float S = FMath::Sin(Angle);
		// Zakret oko Minecraftove osi x (istok) u nasim osima, gdje je Minecraftov y nas Z, a z nas Y:
		// Y' = cY + sZ, Z' = -sY + cZ
		const FQuat LidRotation(FMatrix(FVector(1., 0., 0.), FVector(0., C, -S), FVector(0., S, C), FVector::ZeroVector));
		const FTransform Instance = GetBlockInstanceTransform(Pair.Key, Type, State);
		const FVector Pivot = BlockModel::McToLocal(Def->ChestLidPivot, BlockSize);
		Actor->SetActorLocationAndRotation(Instance.GetLocation() + Instance.GetRotation().RotateVector(Pivot),
			Instance.GetRotation() * LidRotation);
	}
}

void AVoxelWorld::CloseChestLidsInChunk(const FIntPoint& Coord)
{
	const UBlockRegistry* Registry = UBlockRegistry::Get(this);
	for (auto It = ChestLids.CreateIterator(); It; ++It)
	{
		if (GridToChunk(It.Key()) != Coord)
		{
			continue;
		}
		// Podaci chunka ostaju u memoriji: skrinja se vrati zatvorena
		const EBlockType Type = GetBlockTypeAt(It.Key());
		const FBlockDefinition* Def = Registry && BehaviorByType[(uint16)Type] == EBlockBehavior::Chest ? Registry->GetBlockDefinition(Type) : nullptr;
		if (Def)
		{
			SetBlockData(It.Key(), Type, /*bMarkModified=*/true, Def->WithStatePropertyValue(GetBlockStateAt(It.Key()), TEXT("lid"), TEXT("closed")));
		}
		if (It.Value().Actor.IsValid())
		{
			It.Value().Actor->Destroy();
		}
		ContainerOpeners.Remove(It.Key());
		It.RemoveCurrent();
	}
}

/**
 * voxel.chesttest - provjeri skrinju i bacvu ([CHEST] u logu). Headless run se nakon testa sam ugasi.
 */
static FAutoConsoleCommandWithWorldAndArgs GVoxelChestTestCmd(
	TEXT("voxel.chesttest"),
	TEXT("Provjeri skrinju i bacvu: podatke, postavljanje, dvostruku skrinju, otvaranje, poklopac i polja."),
	FConsoleCommandWithWorldAndArgsDelegate::CreateLambda([](const TArray<FString>& Args, UWorld* World)
		{
			for (TActorIterator<AVoxelWorld> It(World); It; ++It)
			{
				const float Duration = It->RunChestTest();
				if (!GIsEditor)
				{
					FTimerHandle QuitHandle;
					World->GetTimerManager().SetTimer(QuitHandle, FTimerDelegate::CreateLambda(
						[]() { FPlatformMisc::RequestExit(false); }), Duration + 2.0f, false);
				}
				break;
			}
		}));

float AVoxelWorld::RunChestTest()
{
	AFirstPersonCharacter* Player = Cast<AFirstPersonCharacter>(UGameplayStatics::GetPlayerPawn(GetWorld(), 0));
	UBlockRegistry* Registry = UBlockRegistry::Get(this);
	const UCraftingRecipeRegistry* Recipes = UCraftingRecipeRegistry::Get(this);
	UInventoryComponent* Inventory = Player ? Player->FindComponentByClass<UInventoryComponent>() : nullptr;
	if (!Player || !Registry || !Recipes || !Inventory)
	{
		UE_LOG(LogTemp, Warning, TEXT("[CHEST] test: nema igraca, registryja, recepata ili inventara"));
		return 0.f;
	}

	int32 Failures = 0;
	const auto Check = [&Failures](bool bOk, const FString& What)
	{
		UE_LOG(LogTemp, Log, TEXT("[CHEST] %s -> %s"), *What, bOk ? TEXT("OK") : TEXT("FAIL"));
		Failures += bOk ? 0 : 1;
	};
	const auto Property = [this, Registry](const FIntVector& Pos, const TCHAR* Name)
	{
		const FBlockDefinition* D = Registry->GetBlockDefinition(GetBlockTypeAt(Pos));
		return D ? D->GetStatePropertyValue(GetBlockStateAt(Pos), Name) : FString(TEXT("-"));
	};
	const auto Describe = [&Property](const FIntVector& Pos)
	{
		return FString::Printf(TEXT("%s %s %s"), *Property(Pos, TEXT("facing")), *Property(Pos, TEXT("type")), *Property(Pos, TEXT("lid")));
	};
	const auto Ticks = [this](int32 Count)
	{
		for (int32 Index = 0; Index < Count; Index++)
		{
			StepBlockTick();
		}
		UpdateChestLidVisuals(0.f);
	};

	const FBlockDefinition* ChestDef = Registry->GetBlockDefinition(EBlockType::Chest);
	const FBlockDefinition* BarrelDef = Registry->GetBlockDefinition(EBlockType::Barrel);
	if (!ChestDef || !BarrelDef)
	{
		UE_LOG(LogTemp, Warning, TEXT("[CHEST] test: nema definicije skrinje ili bacve"));
		return 0.f;
	}

	// 1. Podaci iz jara: 24 stanja skrinje (smjer, vrsta, poklopac), 27 polja, sjekira, cvrstoca 2.5
	{
		Check(ChestDef->Behavior == EBlockBehavior::Chest && ChestDef->GetNumStates() == 24 && ChestDef->ContainerSize == 27
			&& ChestDef->Interaction == EBlockInteraction::Container && FMath::IsNearlyEqual(ChestDef->TimeToDestroy, 3.75f)
			&& !ChestDef->bBlocksLight && ChestDef->ModelIndexByName.Contains(TEXT("left_lid")),
			FString::Printf(TEXT("skrinja: stanja %d (24), polja %d (27), kopanje %.2f s (3.75), propusta svjetlo %s"),
				ChestDef->GetNumStates(), ChestDef->ContainerSize, ChestDef->TimeToDestroy, ChestDef->bBlocksLight ? TEXT("ne") : TEXT("da")));
		Check(BarrelDef->Behavior == EBlockBehavior::Barrel && BarrelDef->GetNumStates() == 12 && BarrelDef->ContainerSize == 27
			&& BarrelDef->bFullCube && BarrelDef->bBlocksLight,
			FString::Printf(TEXT("bacva: stanja %d (12), polja %d (27), puna kocka %s"), BarrelDef->GetNumStates(), BarrelDef->ContainerSize,
				BarrelDef->bFullCube ? TEXT("da") : TEXT("ne")));
		Check(FMath::IsNearlyEqual(ChestDef->ChestLidPivot.Y, 9.f) && FMath::IsNearlyEqual(ChestDef->ChestLidPivot.Z, 1.f),
			FString::Printf(TEXT("sarka poklopca (%.0f, %.0f, %.0f) (0, 9, 1)"), ChestDef->ChestLidPivot.X, ChestDef->ChestLidPivot.Y, ChestDef->ChestLidPivot.Z));

		const auto Made = [Recipes](const TArray<EItemType>& Grid)
		{
			const FCraftingRecipe* Recipe = Recipes->FindMatchingRecipe(Grid, 3);
			return Recipe ? FString::Printf(TEXT("%s x%d"), *StaticEnum<EItemType>()->GetNameStringByValue((int64)Recipe->Result.ItemType), Recipe->Result.Count)
				: FString(TEXT("nista"));
		};
		const EItemType P = EItemType::OakPlanks, B = EItemType::BirchPlanks, S = EItemType::OakSlab, N = EItemType::None;
		const FString Chest = Made({ P, P, P, P, N, B, B, B, B });
		const FString Barrel = Made({ P, S, P, P, N, P, P, S, P });
		Check(Chest == TEXT("Chest x1") && Barrel == TEXT("Barrel x1"),
			FString::Printf(TEXT("recepti: osam dasaka (hrast i breza) %s (Chest x1), daske i ploce %s (Barrel x1)"), *Chest, *Barrel));
	}

	const FIntVector PlayerGrid = WorldToGrid(Player->GetActorLocation());
	const FIntVector Base(PlayerGrid.X + 2, PlayerGrid.Y + 2, FMath::Min(PlayerGrid.Z + 30, WorldMaxZ - 8));
	const FIntVector North(0, -1, 0), East(1, 0, 0), South(0, 1, 0), West(-1, 0, 0), Up(0, 0, 1);
	const FVector LookNorth(0., -1., 0.), LookWest(-1., 0., 0.);
	TArray<FIntVector> Built;
	const auto Place = [this, &Built](const FIntVector& Pos, EItemType Item, const FIntVector& Face, const FVector& Look, bool bShift = false)
	{
		const bool bPlaced = PlaceItemAt(Pos, Item, Face, Look, nullptr, bShift);
		Built.AddUnique(Pos);
		return bPlaced;
	};
	const auto Clear = [this, &Built, &Ticks]()
	{
		for (const FIntVector& Pos : Built)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z, EBlockType::Air);
		}
		Built.Reset();
		Ticks(12);
	};

	// 2. Postavljanje: skrinja gleda prema igracu; druga do nje istog smjera ih spoji u dvostruku
	//    (getChestType: nova je lijeva ako je par u smjeru kazaljke, stara postaje desna)
	{
		const FIntVector A = Base;
		const FIntVector B = Base + East;
		const FIntVector C = Base + East * 2;
		Place(A, EItemType::Chest, Up, LookNorth);
		Check(Describe(A) == TEXT("south single closed"), FString::Printf(TEXT("pogled prema sjeveru: %s (south single closed)"), *Describe(A)));
		Place(B, EItemType::Chest, Up, LookNorth);
		Check(Describe(A) == TEXT("south right closed") && Describe(B) == TEXT("south left closed"),
			FString::Printf(TEXT("druga skrinja istocno: prva %s (south right), druga %s (south left)"), *Describe(A), *Describe(B)));
		Place(C, EItemType::Chest, Up, LookNorth);
		Check(Describe(C) == TEXT("south single closed"), FString::Printf(TEXT("treca uz par ostaje sama: %s (south single)"), *Describe(C)));

		TArray<FIntVector> Positions;
		const bool bFromLeft = GetContainerPositions(B, Positions);
		Check(bFromLeft && Positions.Num() == 2 && Positions[0] == A && Positions[1] == B,
			FString::Printf(TEXT("polja dvostruke: %d blokova, prva desna polovica %s"), Positions.Num(),
				Positions.Num() == 2 && Positions[0] == A ? TEXT("da") : TEXT("ne")));

		// Lom polovice: druga postaje jednostruka (updateShape)
		DestroyBlockAt(B, /*bDropItems=*/false);
		Check(Describe(A) == TEXT("south single closed"), FString::Printf(TEXT("lom lijeve polovice: desna postaje %s (south single)"), *Describe(A)));
		Clear();
	}

	// 3. Shift: skrinja se spoji samo klikom na bocnu stranicu jednostruke skrinje i preuzme njen smjer;
	//    bez Shifta gleda prema igracu, a uz Shift i klik odozgo ostaje sama
	{
		const FIntVector A = Base;
		Place(A, EItemType::Chest, Up, LookNorth);
		Place(A + East, EItemType::Chest, East, LookWest, /*bShift=*/true);
		Check(Describe(A + East) == TEXT("south left closed") && Describe(A) == TEXT("south right closed"),
			FString::Printf(TEXT("Shift i klik na istocnu stranicu: nova %s (south left), stara %s (south right)"), *Describe(A + East), *Describe(A)));
		DestroyBlockAt(A + East, false);
		Place(A + East, EItemType::Chest, East, LookWest);
		Check(Describe(A + East) == TEXT("east single closed"), FString::Printf(TEXT("isto bez Shifta: %s (east single)"), *Describe(A + East)));
		DestroyBlockAt(A + East, false);
		Place(A + East, EItemType::Chest, Up, LookNorth, /*bShift=*/true);
		Check(Describe(A + East) == TEXT("south single closed") && Describe(A) == TEXT("south single closed"),
			FString::Printf(TEXT("Shift i klik odozgo: %s i %s (obje single)"), *Describe(A + East), *Describe(A)));
		Clear();
	}

	// 4. Blokirana skrinja: kamen iznad (vodic redstonea) je ne da otvoriti, staklo da
	{
		const FIntVector A = Base;
		Place(A, EItemType::Chest, Up, LookNorth);
		TArray<FIntVector> Positions;
		const bool bFree = GetContainerPositions(A, Positions);
		PlaceBlockAt(A + Up, EBlockType::Stone);
		Built.AddUnique(A + Up);
		const bool bStone = GetContainerPositions(A, Positions);
		SetBlockType(A.X, A.Y, A.Z + 1, EBlockType::Air);
		PlaceBlockAt(A + Up, EBlockType::Glass);
		const bool bGlass = GetContainerPositions(A, Positions);
		Check(bFree && !bStone && bGlass, FString::Printf(TEXT("otvara se: bez bloka %s, pod kamenom %s, pod staklom %s (da, ne, da)"),
			bFree ? TEXT("da") : TEXT("ne"), bStone ? TEXT("da") : TEXT("ne"), bGlass ? TEXT("da") : TEXT("ne")));
		Clear();
	}

	// 5. Poklopac (ChestLidController): 0.1 po ticku, stanje lid i actor dok je podignut; dvostruka svira jednom
	{
		const FIntVector A = Base;
		const FIntVector B = Base + East;
		Place(A, EItemType::Chest, Up, LookNorth);
		Place(B, EItemType::Chest, Up, LookNorth);
		TArray<FIntVector> Positions;
		GetContainerPositions(A, Positions);
		const int32 SoundsBefore = UseSoundsPlayed;
		StartOpenContainer(Positions);
		const int32 OpenSounds = UseSoundsPlayed - SoundsBefore;
		const FVector SoundAt = LastUseSoundLocation;
		Ticks(1);
		const float AfterOne = GetChestLidOpenness(A);
		const FString StateOne = Describe(A);
		ABlockPartActor* LidActor = GetChestLidActor(A);
		Ticks(9);
		const float AfterTen = GetChestLidOpenness(A);
		// Prednji gornji brid poklopca je kod otvorenog poklopca iznad sarke za skoro cijelu duzinu poklopca (14 piksela)
		LidActor = GetChestLidActor(A);
		const FBox LidBox = LidActor && LidActor->GetPartComponent() ? LidActor->GetPartComponent()->Bounds.GetBox() : FBox(ForceInit);
		const float HingeZ = GridToWorld(A.X, A.Y, A.Z).Z + (ChestDef->ChestLidPivot.Y - 8.f) / 16.f * BlockSize;
		const float RaisedPixels = (LidBox.Max.Z - HingeZ) / BlockSize * 16.f;
		const FVector Middle = (GridToWorld(A.X, A.Y, A.Z) + GridToWorld(B.X, B.Y, B.Z)) * 0.5;
		Check(FMath::IsNearlyEqual(AfterOne, 0.1f) && FMath::IsNearlyEqual(AfterTen, 1.f) && StateOne == TEXT("south right open")
			&& GetChestLidActor(B) != nullptr,
			FString::Printf(TEXT("otvaranje: nakon 1 ticka %.2f (0.10) i stanje %s, nakon 10 %.2f (1.00), actor lijeve polovice %s"),
				AfterOne, *StateOne, AfterTen, GetChestLidActor(B) ? TEXT("da") : TEXT("ne")));
		Check(RaisedPixels > 13.f && RaisedPixels < 16.f, FString::Printf(TEXT("otvoren poklopac seze %.1f piksela iznad sarke (~15)"), RaisedPixels));
		Check(OpenSounds == 1 && FVector::Dist(SoundAt, Middle) < 1., FString::Printf(TEXT("zvuk otvaranja dvostruke: %d (1), %.0f od sredine (0)"),
			OpenSounds, FVector::Dist(SoundAt, Middle)));

		const int32 CloseBefore = UseSoundsPlayed;
		StopOpenContainer(Positions);
		const int32 CloseSounds = UseSoundsPlayed - CloseBefore;
		Ticks(5);
		const float Half = GetChestLidOpenness(A);
		Ticks(6);
		Check(FMath::IsNearlyEqual(Half, 0.5f, 1e-4f) && Describe(A) == TEXT("south right closed") && !GetChestLidActor(A) && !GetChestLidActor(B)
			&& CloseSounds == 1,
			FString::Printf(TEXT("zatvaranje: nakon 5 tickova %.2f (0.50), nakon 11 %s bez actora %s, zvukova %d (1)"), Half, *Describe(A),
				!GetChestLidActor(A) ? TEXT("da") : TEXT("ne"), CloseSounds));
		Clear();
	}

	// 6. Polja: dvostruka ima 54 polja (prvo desna polovica), Shift+klik po ChestMenu.quickMoveStack, sadrzaj ispadne
	{
		const FIntVector A = Base;
		const FIntVector B = Base + East;
		Place(A, EItemType::Chest, Up, LookNorth);
		Place(B, EItemType::Chest, Up, LookNorth);
		TArray<FIntVector> Positions;
		GetContainerPositions(B, Positions);

		TArray<FInventorySlot> Saved;
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Saved.Add(Inventory->GetSlot(Index));
			Inventory->SetSlot(Index, EItemType::None, 0);
		}
		Inventory->OpenContainer(this, Positions);
		const int32 Count = Inventory->GetOpenContainerSlotCount();
		Inventory->SetSlot(UInventoryComponent::ContainerSlotStartIndex + 27, EItemType::Dirt, 5);
		const FBlockEntity* LeftEntity = GetBlockEntity(B, false);
		const bool bSecondHalf = LeftEntity && LeftEntity->Slots[0].ItemType == EItemType::Dirt && LeftEntity->Slots[0].Quantity == 5;

		// Iz inventara u skrinju: dopuna hrpe iste vrste, ostatak u prvo prazno polje
		Inventory->SetSlot(0, EItemType::Dirt, 64);
		Inventory->QuickMove(0);
		const FInventorySlot First = Inventory->GetSlot(UInventoryComponent::ContainerSlotStartIndex);
		const FInventorySlot Merged = Inventory->GetSlot(UInventoryComponent::ContainerSlotStartIndex + 27);
		Check(Count == 54 && bSecondHalf && Merged.Quantity == 64 && First.ItemType == EItemType::Dirt && First.Quantity == 5
			&& Inventory->GetSlot(0).IsEmpty(),
			FString::Printf(TEXT("dvostruka: polja %d (54), polje 27 u lijevoj polovici %s, Shift+klik 64 zemlje: polje 27 %d (64), polje 0 %d (5)"),
				Count, bSecondHalf ? TEXT("da") : TEXT("ne"), Merged.Quantity, First.Quantity));

		// Iz skrinje u inventar od kraja: zadnje polje hotbara prvo
		Inventory->QuickMove(UInventoryComponent::ContainerSlotStartIndex);
		const FInventorySlot LastHotbar = Inventory->GetSlot(UInventoryComponent::TotalSlots - 1);
		Check(LastHotbar.ItemType == EItemType::Dirt && LastHotbar.Quantity == 5 && Inventory->GetSlot(UInventoryComponent::ContainerSlotStartIndex).IsEmpty(),
			FString::Printf(TEXT("Shift+klik iz skrinje: zadnje polje hotbara %d zemlje (5)"), LastHotbar.Quantity));
		Inventory->CloseContainer();
		const bool bClosedInvalid = !Inventory->IsValidSlotIndex(UInventoryComponent::ContainerSlotStartIndex);
		for (int32 Index = 0; Index < UInventoryComponent::TotalSlots; Index++)
		{
			Inventory->SetSlot(Index, Saved[Index].ItemType, Saved[Index].Quantity);
		}

		TSet<AItemDrop*> Seen;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			Seen.Add(*It);
		}
		DestroyBlockAt(B, /*bDropItems=*/true);
		int32 DroppedDirt = 0;
		int32 DroppedChests = 0;
		for (TActorIterator<AItemDrop> It(GetWorld()); It; ++It)
		{
			if (!Seen.Contains(*It))
			{
				DroppedDirt += It->ItemType == EItemType::Dirt ? 1 : 0;
				DroppedChests += It->ItemType == EItemType::Chest ? 1 : 0;
				It->Destroy();
			}
		}
		Check(bClosedInvalid && DroppedChests == 1 && DroppedDirt > 0 && !GetBlockEntity(B, false),
			FString::Printf(TEXT("lom lijeve polovice: skrinja %d (1), ispala zemlja %s, polja nakon zatvaranja %s"),
				DroppedChests, DroppedDirt > 0 ? TEXT("da") : TEXT("ne"), bClosedInvalid ? TEXT("ne vrijede") : TEXT("JOS VRIJEDE")));
		Clear();
	}

	// 7. Bacva: gleda suprotno od pogleda u svih sest smjerova, open dok je otvorena, zvuk na prednjoj stranici
	{
		const FIntVector A = Base;
		Place(A, EItemType::Barrel, Up, FVector(0.2, 0.1, -1.));
		const FString Down = Property(A, TEXT("facing"));
		DestroyBlockAt(A, false);
		Place(A, EItemType::Barrel, Up, LookNorth);
		const FString Level = Property(A, TEXT("facing"));
		TArray<FIntVector> Positions;
		const bool bOpens = GetContainerPositions(A, Positions);
		const int32 SoundsBefore = UseSoundsPlayed;
		StartOpenContainer(Positions);
		const FString Open = Property(A, TEXT("open"));
		const float SoundOffset = FVector::Dist(LastUseSoundLocation, GridToWorld(A.X, A.Y, A.Z) + FVector(0., BlockSize * 0.5, 0.));
		StopOpenContainer(Positions);
		const FString Closed = Property(A, TEXT("open"));
		Check(Down == TEXT("up") && Level == TEXT("south") && bOpens && Open == TEXT("true") && Closed == TEXT("false")
			&& UseSoundsPlayed - SoundsBefore == 2 && SoundOffset < 1.f,
			FString::Printf(TEXT("bacva: pogled dolje %s (up), prema sjeveru %s (south), otvorena %s, zatvorena %s, zvukova %d (2) na prednjoj stranici %s"),
				*Down, *Level, *Open, *Closed, UseSoundsPlayed - SoundsBefore, SoundOffset < 1.f ? TEXT("da") : TEXT("ne")));
		Clear();
	}

	// 8. Lik: desni klik otvara prozor spremnika i dize poklopac; zatvaranje ga spusta
	{
		const FIntVector A = Base;
		Place(A, EItemType::Chest, Up, LookNorth);
		const bool bOpened = Player->OpenContainerAt(A);
		const bool bScreen = Player->GetOpenScreen() == EOpenScreen::Container && Inventory->GetOpenContainerSlotCount() == 27;
		Ticks(10);
		const float Raised = GetChestLidOpenness(A);
		Player->CloseCurrentScreen();
		Ticks(11);
		Check(bOpened && bScreen && FMath::IsNearlyEqual(Raised, 1.f) && GetChestLidOpenness(A) == 0.f && Property(A, TEXT("lid")) == TEXT("closed"),
			FString::Printf(TEXT("lik: prozor %s s 27 polja, poklopac %.2f (1.00), nakon zatvaranja %s"),
				bScreen ? TEXT("otvoren") : TEXT("NIJE otvoren"), Raised, *Property(A, TEXT("lid"))));
		Clear();
	}

	UE_LOG(LogTemp, Log, TEXT("[CHEST] test GOTOVO: neuspjelih provjera %d -> %s"), Failures, Failures == 0 ? TEXT("OK") : TEXT("FAIL"));
	return 1.f;
}
