// Pravila blokova po Minecraftu (Docs/PLAN_Torches.md): oslonac, opstanak,
// postavljanje iz predmeta i reakcija na promjenu susjeda. Testovi su u
// Tests/TorchTest.cpp, Tests/PickaxeTest.cpp i Tests/ToolTest.cpp.
// Dio AVoxelWorld-a izdvojen u zasebnu datoteku.

#include "VoxelWorld.h"
#include "Block.h"
#include "BlockRegistry.h"
#include "BlockSoundLibrary.h"
#include "ItemDrop.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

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
