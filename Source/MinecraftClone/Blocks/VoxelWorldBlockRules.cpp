// Pravila blokova po Minecraftu (Docs/PLAN_Torches.md): oslonac, opstanak,
// postavljanje iz predmeta i reakcija na promjenu susjeda. Pravila pojedinih blokova
// su u klasama ponasanja (BlockBehavior.h); ovdje je opci tok BlockItem.place. Testovi su u
// Tests/TorchTest.cpp, Tests/PickaxeTest.cpp i Tests/ToolTest.cpp.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "StargateComponent.h"
#include "VoxelChunkRenderer.h"
#include "BlockBehavior.h"
#include "GroundBlock.h"
#include "BlockRegistry.h"
#include "BlockSoundLibrary.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace BSP = BlockStateProperties;

namespace
{
	const FIntVector GBlockDirections[6] = {
		FIntVector(1, 0, 0), FIntVector(-1, 0, 0),
		FIntVector(0, 1, 0), FIntVector(0, -1, 0),
		FIntVector(0, 0, 1), FIntVector(0, 0, -1)
	};
}

void AVoxelWorld::SpawnShowcaseItems()
{
	// Showcase je u chunku (0,0); bez njegovih vizuala dropovi ne bi imali na sto pasti
	if (!Renderer->HasVisuals(FIntPoint::ZeroValue))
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
	if (Registry)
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
		if (const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr)
		{
			FTransform Result = Def->GetStateTransform(State, BlockSize);
			Result.AddToTranslation(Location + GetBlockOffset(*Def, Pos));
			return Result;
		}
	}
	return FTransform(Location);
}

bool AVoxelWorld::IsCollisionFaceFull(const FIntVector& Pos, const FIntVector& Face) const
{
	// Block.isFaceFull(getCollisionShape, Face): kolizija stanja pokriva cijelu stranicu celije. Blok s
	// Minecraftovom kolizijom po stanju gleda svoje kutije, ostali obris stanja; blok bez kolizije nema stranicu
	const EBlockType Type = GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && Type != EBlockType::Air ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def || !Def->bHasCollision)
	{
		return false;
	}
	const uint16 State = GetBlockStateAt(Pos);
	const auto Covers = [&Face](const FBox& Box, double Half)
	{
		for (int32 Axis = 0; Axis < 3; Axis++)
		{
			const bool bReachesMin = Box.Min[Axis] <= -Half + 0.001;
			const bool bReachesMax = Box.Max[Axis] >= Half - 0.001;
			if (Face[Axis] > 0 ? !bReachesMax : Face[Axis] < 0 ? !bReachesMin : !(bReachesMin && bReachesMax))
			{
				return false;
			}
		}
		return true;
	};
	if (Def->StateCollision.IsValidIndex(State) && Def->StateCollision[State].Num() > 0)
	{
		const FQuat Rotation = Def->GetStateTransform(State, 1.f).GetRotation();
		for (const FBox& Box : Def->StateCollision[State])
		{
			if (Covers(Box.TransformBy(FTransform(Rotation)), 0.5))
			{
				return true;
			}
		}
		return false;
	}
	if (Def->StateCollision.IsValidIndex(State))
	{
		return false;
	}
	return Def->bFullCube || Covers(const_cast<AVoxelWorld*>(this)->GetBlockOutlineBox(Type, State), BlockSize * 0.5);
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
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	return Def && Def->bHasCollision && Def->bSturdy;
}

bool AVoxelWorld::CanSupportCenter(const FIntVector& GridPosition, bool bTop) const
{
	const EBlockType Type = GetBlockTypeAt(GridPosition);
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
	return BlockBehaviorByType[(uint16)Type]->CanSurvive(*this, GridPosition, State);
}

void AVoxelWorld::NotifyNeighborsChanged(const FIntVector& Pos)
{
	// Svaka promjena bloka prolazi ovuda: prsten Stargatea se moze zatvoriti ili slomiti
	Stargates->OnBlockChanged(Pos);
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
		if (!BlockBehaviorByType[(uint16)Type]->BreaksOnScheduledTick() && !CanBlockSurvive(Type, GetBlockStateAt(Neighbor), Neighbor))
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
	// BlockPlaceContext: kliknuti blok koji se moze zamijeniti (trava) predmet zauzme sam (replaceClicked). Dok se
	// pita kliknuti blok, replacingClickedOnBlock je true
	const FIntVector ClickedPos = GridPosition - ClickedFace;
	FBlockReplaceContext ReplaceContext;
	ReplaceContext.Item = Item;
	ReplaceContext.bSecondaryUse = bSecondaryUse;
	ReplaceContext.bReplacingClicked = true;
	ReplaceContext.ClickedFace = ClickedFace;
	ReplaceContext.bClickUpperHalf = HitLocation && HitLocation->Z > GridToWorld(ClickedPos.X, ClickedPos.Y, ClickedPos.Z).Z;
	const bool bReplacingClicked = ClickedFace != FIntVector::ZeroValue && IsReplaceableFor(ClickedPos, ReplaceContext);
	ReplaceContext.bReplacingClicked = bReplacingClicked;
	if (bReplacingClicked)
	{
		GridPosition = ClickedPos;
	}
	if (!WorldBounds.Contains(GridPosition.X, GridPosition.Y))
	{
		return false;   // izvan granica svijeta (nevidljiv zid)
	}

	// BlockItem.place: zamjenjiv blok na ciljnoj celiji predmet prepise, bez plijena. Podaci se
	// prije pokusaja obrisu bez obavijesti susjedima, pa neuspjelo postavljanje ne mijenja nista.
	// Isti blok koji predmet dopunjuje (komad latica, stranica lisaja) ostaje: getStateForPlacement ga cita.
	const bool bMerging = IsMergingPlacement(GridPosition, ReplaceContext);
	if (!IsReplaceableFor(GridPosition, ReplaceContext) || bMerging)
	{
		return PlaceItemInCell(GridPosition, Item, ClickedFace, LookDirection, HitLocation, bSecondaryUse, bReplacingClicked, bMerging);
	}
	const EBlockType OldType = GetBlockTypeAt(GridPosition);
	const uint16 OldState = GetBlockStateAt(GridPosition);
	SetBlockData(GridPosition, EBlockType::Air, /*bMarkModified=*/true);
	RemoveBlockInstance(GridPosition);
	if (PlaceItemInCell(GridPosition, Item, ClickedFace, LookDirection, HitLocation, bSecondaryUse, bReplacingClicked, /*bMerging=*/false))
	{
		return true;
	}
	SetBlockData(GridPosition, OldType, /*bMarkModified=*/true, OldState);
	AddBlockInstance(GridPosition, OldType);
	return false;
}

FIntVector AVoxelWorld::GetPlacePosition(const FIntVector& Clicked, const FIntVector& ClickedFace, EItemType Item) const
{
	FBlockReplaceContext Context;
	Context.Item = Item;
	Context.bReplacingClicked = true;
	Context.ClickedFace = ClickedFace;
	return IsReplaceableFor(Clicked, Context) ? Clicked : Clicked + ClickedFace;
}

bool AVoxelWorld::IsReplaceableFor(const FIntVector& Pos, EItemType Item, bool bSecondaryUse) const
{
	FBlockReplaceContext Context;
	Context.Item = Item;
	Context.bSecondaryUse = bSecondaryUse;
	return IsReplaceableFor(Pos, Context);
}

bool AVoxelWorld::IsReplaceableFor(const FIntVector& Pos, const FBlockReplaceContext& Context) const
{
	// BlockBehaviour.canBeReplaced(context)
	const EBlockType Type = GetBlockTypeAt(Pos);
	if (Type == EBlockType::Air)
	{
		return false;
	}
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	if (!Def)
	{
		return false;
	}
	return Def->GetBehavior().CanBeReplaced(GetBlockStateAt(Pos), Context);
}

bool AVoxelWorld::IsMergingPlacement(const FIntVector& Pos, const FBlockReplaceContext& Context) const
{
	// Na celiji je blok predmeta koji ga dopunjuje (komad latica, stranica lisaja, druga polovica ploce, sloj snijega):
	// getStateForPlacement cita njegovo stanje, a setBlock ga mijenja
	const FBlockDefinition* Def = Registry ? Registry->GetBlockForItem(Context.Item) : nullptr;
	return Def && GetBlockTypeAt(Pos) == Def->BlockType && IsReplaceableFor(Pos, Context);
}

bool AVoxelWorld::PlaceItemInCell(FIntVector GridPosition, EItemType Item, FIntVector ClickedFace, FVector LookDirection,
	const FVector* HitLocation, bool bSecondaryUse, bool bReplacingClicked, bool bMerging)
{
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

	const FIntVector ClickedCell = bReplacingClicked ? GridPosition : GridPosition - ClickedFace;
	const bool bClickUpperHalf = HitLocation && HitLocation->Z > GridToWorld(ClickedCell.X, ClickedCell.Y, ClickedCell.Z).Z;
	TOptional<FVector> ClickLocation;
	if (HitLocation)
	{
		ClickLocation = (*HitLocation - GridToWorld(0, 0, 0)) / BlockSize;
	}
	FBlockPlaceContext Context{ *this, GridPosition, ClickedFace, LookDirection, ClickLocation, Item, bSecondaryUse, bReplacingClicked,
		bClickUpperHalf, Directions, Horizontal };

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
		else if (FScaffoldingBlock::GetDistance(*this, GridPosition) == FScaffoldingBlock::MaxDistance)
		{
			// Skela bez oslonca u dosegu se ne postavlja
			return false;
		}
		// ScaffoldingBlock.getStateForPlacement; predmet ne trazi canSurvive (mustSurvive je false)
		const int32 Distance = FScaffoldingBlock::GetDistance(*this, Target);
		uint16 State = BlockDef->SetValue(0, BSP::Distance, Distance);
		State = BlockDef->SetValue(State, BSP::Bottom, FScaffoldingBlock::IsBottom(*this, Target, Distance));
		return PlaceBlockAt(Target, Type, State);
	}

	const FItemDefinition* ItemDef = Registry->GetItemDefinition(Item);
	const EBlockType WallType = ItemDef ? ItemDef->WallBlock : EBlockType::Air;
	const FBlockDefinition* WallDef = WallType != EBlockType::Air ? Registry->GetBlockDefinition(WallType) : nullptr;
	if (!WallDef)
	{
		const TOptional<FBlockCellState> Placed = BlockDef->GetBehavior().GetBlockForPlacement(Context);
		if (!Placed.IsSet())
		{
			return false;
		}
		if (bMerging)
		{
			// Isti blok dobiva komad, stranicu, polovicu ili sloj vise (setBlock s novim stanjem)
			if (!SetBlockStateAt(GridPosition, Placed->State))
			{
				return false;
			}
			UBlockSoundLibrary::PlayBlockSound(this, BlockDef->BlockType, EBlockSoundEvent::Place, GridToWorld(GridPosition.X, GridPosition.Y, GridPosition.Z));
			NotifyNeighborsChanged(GridPosition);
			return true;
		}
		const EBlockType Type = Placed->Type;
		const uint16 State = Placed->State;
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
		BlockBehaviorByType[(uint16)Type]->SetPlacedBy(*this, GridPosition, State);
		UpdateConnections(GridPosition);
		return true;
	}

	// Zidna inacica: getStateForPlacement zidnog bloka, jednom prije petlje kao u StandingAndWallBlockItem, i stojeca
	// (ili stropna) inacica: getStateForPlacement bloka predmeta
	const TOptional<uint16> WallState = WallDef->GetBehavior().GetStateForPlacement(Context);
	const EBlockType Type = BlockDef->BlockType;
	const TOptional<uint16> State = BlockDef->GetBehavior().GetStateForPlacement(Context);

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
			if (State.IsSet() && CanBlockSurvive(Type, State.GetValue(), GridPosition))
			{
				return PlaceBlockAt(GridPosition, Type, State.GetValue());
			}
		}
		else if (WallState.IsSet())
		{
			return PlaceBlockAt(GridPosition, WallType, WallState.GetValue());
		}
	}
	return false;
}
