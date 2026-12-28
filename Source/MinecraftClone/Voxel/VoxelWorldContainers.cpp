// Spremnici (Docs/PLAN_AllBlocks.md, korak 7, dio 7a): skrinja (ChestBlock, ChestBlockEntity, ChestLidController)
// i bacva (BarrelBlock, BarrelBlockEntity). Prepisano iz bytecodea 1.21.11. Ovdje su postavljanje i spajanje u
// dvostruku skrinju (getStateForPlacement, updateShape), blokovi ciji se sadrzaj otvara, otvaranje i zatvaranje
// (ContainerOpenersCounter: zvuk, poklopac, svojstvo open bacve) i poklopac skrinje; test je u Tests/ChestTest.cpp.
// Polja otvorenog spremnika su u UInventoryComponent, a prozor je UContainerScreenWidget.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "BlockModel.h"
#include "BlockPartActor.h"
#include "BlockRegistry.h"
#include "Components/StaticMeshComponent.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;
using BlockFacing::ClockWise;
using BlockFacing::CounterClockWise;

namespace
{
	/** ChestLidController.tickLid: poklopac se po ticku pomakne za 0.1 prema otvorenom ili zatvorenom */
	constexpr float GLidStep = 0.1f;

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
