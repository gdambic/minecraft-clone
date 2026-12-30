// Biljke koje rastu bez neba (Docs/PLAN_AllBlocks.md, korak 6, dio 6f): kakao (CocoaBlock), spiljske vrijeze
// (CaveVinesBlock, CaveVinesPlantBlock s GrowingPlantHeadBlock i GrowingPlantBodyBlock), bambus i mladica bambusa
// (BambooStalkBlock, BambooSaplingBlock), veliki kapljicasti list i stabljika (BigDripleafBlock, BigDripleafStemBlock)
// te mali kapljicasti list (SmallDripleafBlock). Prepisano iz bytecodea 1.21.11. Ponasanja su u CavePlantBlock.cpp, a
// ovdje su kostano brasno i nagib lista pod likom (entityInside). Dio AVoxelWorld-a izdvojen u zasebnu datoteku; test
// je u Tests/CavePlantTest.cpp.

#include "VoxelWorld.h"
#include "BlockLightEngine.h"
#include "CavePlantBlock.h"
#include "Block.h"
#include "BlockRegistry.h"
#include "Components/CapsuleComponent.h"
#include "EngineUtils.h"
#include "GameFramework/Character.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "ItemDrop.h"
#include "Kismet/GameplayStatics.h"
#include "LootTable.h"
#include "Sound/SoundBase.h"
#include "MinecraftClone.h"

using namespace VoxelGrid;

namespace BSP = BlockStateProperties;

namespace
{
	/** BambooStalkBlock.MAX_HEIGHT */
	constexpr int32 GBambooMaxHeight = 16;

	/** BigDripleafBlock.canEntityTilt: lik stoji iznad 11 / 16 bloka */
	constexpr double GDripleafTiltHeight = 0.6875;

}

int32 AVoxelWorld::GetBambooHeight(const FIntVector& Pos, int32 Direction) const
{
	// getHeightAboveUpToMax / getHeightBelowUpToMax: i < 16 i blok na pos +- (i + 1) je bambus
	int32 Height = 0;
	while (Height < GBambooMaxHeight && GetBlockTypeAt(Pos + FIntVector(0, 0, Direction * (Height + 1))) == EBlockType::Bamboo)
	{
		Height++;
	}
	return Height;
}

void AVoxelWorld::GrowBamboo(const FIntVector& Pos, uint16 State, int32 Age)
{
	// BambooStalkBlock.growBamboo (Age je visina stabljike): lisce novog vrha je malo iznad bambusa bez lisca, a
	// veliko iznad bambusa s liscem; tada blok ispod dobije malo, a dva ispod nikakvo. Novi vrh je star ako je
	// ovaj star ili je dva ispod bambus; stage 1 (prestaje rasti) od visine 11 u cetvrtini slucajeva i na 15
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::Bamboo) : nullptr;
	if (!Def)
	{
		return;
	}
	const FIntVector Up(0, 0, 1);
	const FIntVector Below = Pos - Up;
	const FIntVector Below2 = Pos - Up * 2;
	const bool bBelowBamboo = GetBlockTypeAt(Below) == EBlockType::Bamboo;
	const bool bBelow2Bamboo = GetBlockTypeAt(Below2) == EBlockType::Bamboo;
	const uint16 BelowState = GetBlockStateAt(Below);
	const uint16 Below2State = GetBlockStateAt(Below2);
	EBambooLeaves Leaves = EBambooLeaves::None;
	if (Age >= 1)
	{
		if (!bBelowBamboo || Def->GetValue(BelowState, BSP::BambooLeaves) == EBambooLeaves::None)
		{
			Leaves = EBambooLeaves::Small;
		}
		else
		{
			Leaves = EBambooLeaves::Large;
			if (bBelow2Bamboo)
			{
				// setBlock s flagom 3: stanje i obavijest susjedima
				if (SetBlockStateAt(Below, Def->SetValue(BelowState, BSP::BambooLeaves, EBambooLeaves::Small)))
				{
					NotifyNeighborsChanged(Below);
				}
				if (SetBlockStateAt(Below2, Def->SetValue(Below2State, BSP::BambooLeaves, EBambooLeaves::None)))
				{
					NotifyNeighborsChanged(Below2);
				}
			}
		}
	}
	const bool bOld = Def->GetValue(State, BSP::Age) == 1 || bBelow2Bamboo;
	const bool bMature = (Age >= 11 && BoneMealRandom.FRand() < 0.25f) || Age == 15;
	uint16 Grown = Def->SetValue(0, BSP::Age, bOld ? 1 : 0);
	Grown = Def->SetValue(Grown, BSP::BambooLeaves, Leaves);
	Grown = Def->SetValue(Grown, BSP::Stage, bMature ? 1 : 0);
	SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, EBlockType::Bamboo, Grown);
}

bool AVoxelWorld::CanPlaceBigDripleafAt(const FIntVector& Pos) const
{
	// BigDripleafBlock.canPlaceAt -> canReplace: zrak, voda (nije blok u igri) ili mali kapljicasti list
	const EBlockType Type = GetBlockTypeAt(Pos);
	return IsValidZ(Pos.Z) && (Type == EBlockType::Air || Type == EBlockType::SmallDripleaf);
}

void AVoxelWorld::PlaceBigDripleafWithRandomHeight(const FIntVector& Pos, const FIntVector& Direction)
{
	// BigDripleafBlock.placeWithRandomHeight: visina Mth.nextInt(random, 2, 5) koliko celija od Pos prema gore ima
	// mjesta, stabljike do predzadnje, list na vrhu (BigDripleafStemBlock.place i BigDripleafBlock.place, flag 3)
	const FBlockDefinition* Leaf = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleaf) : nullptr;
	const FBlockDefinition* Stem = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleafStem) : nullptr;
	if (!Leaf || !Stem)
	{
		return;
	}
	const int32 Wanted = BoneMealRandom.RandRange(2, 5);
	int32 Free = 0;
	while (Free < Wanted && CanPlaceBigDripleafAt(Pos + FIntVector(0, 0, Free)))
	{
		Free++;
	}
	const int32 TopZ = Pos.Z + Free - 1;
	FIntVector Cursor = Pos;
	for (; Cursor.Z < TopZ; Cursor.Z++)
	{
		SetBlockType(Cursor.X, Cursor.Y, Cursor.Z, EBlockType::BigDripleafStem, Stem->SetValue(0, BSP::Facing, Direction));
	}
	SetBlockType(Cursor.X, Cursor.Y, Cursor.Z, EBlockType::BigDripleaf, Leaf->SetValue(0, BSP::Facing, Direction));
}

bool AVoxelWorld::IsValidCavePlantBoneMeal(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State) const
{
	const FIntVector Up(0, 0, 1);
	switch (Def.BoneMeal.Type)
	{
	case EBoneMealType::Cocoa:
		// CocoaBlock.isValidBonemealTarget: age < 2
		return Def.GetValue(State, BSP::Age) < 2;

	case EBoneMealType::CaveVines:
		// CaveVinesBlock i CaveVinesPlantBlock.isValidBonemealTarget: jos nema bobica
		return !Def.GetValue(State, BSP::Berries);

	case EBoneMealType::Bamboo:
	{
		// BambooStalkBlock.isValidBonemealTarget: stabljika niza od 16 i vrh jos raste (stage 0)
		const int32 Above = GetBambooHeight(Pos, 1);
		const int32 Below = GetBambooHeight(Pos, -1);
		return Above + Below + 1 < GBambooMaxHeight && Def.GetValue(GetBlockStateAt(Pos + Up * Above), BSP::Stage) != 1;
	}

	case EBoneMealType::BambooSapling:
		// BambooSaplingBlock.isValidBonemealTarget: iznad je zrak
		return GetBlockTypeAt(Pos + Up) == EBlockType::Air;

	case EBoneMealType::BigDripleaf:
		// BigDripleafBlock.isValidBonemealTarget: list moze narasti u celiju iznad
		return CanPlaceBigDripleafAt(Pos + Up);

	case EBoneMealType::BigDripleafStem:
	{
		// BigDripleafStemBlock.isValidBonemealTarget: BlockUtil.getTopConnectedBlock - stabljikama gore do lista,
		// a list moze narasti iznad sebe
		FIntVector Top = Pos;
		while (GetBlockTypeAt(Top) == EBlockType::BigDripleafStem)
		{
			Top += Up;
		}
		return GetBlockTypeAt(Top) == EBlockType::BigDripleaf && CanPlaceBigDripleafAt(Top + Up);
	}

	case EBoneMealType::SmallDripleaf:
		// SmallDripleafBlock.isValidBonemealTarget: uvijek
		return true;

	default:
		return false;
	}
}

void AVoxelWorld::PerformCavePlantBoneMeal(const FIntVector& Pos, const FBlockDefinition& Def, uint16 State)
{
	const FIntVector Up(0, 0, 1);
	switch (Def.BoneMeal.Type)
	{
	case EBoneMealType::Cocoa:
		// CocoaBlock.performBonemeal: age + 1 (flag 2)
		SetBlockStateAt(Pos, Def.SetValue(State, BSP::Age, Def.GetValue(State, BSP::Age) + 1));
		break;

	case EBoneMealType::CaveVines:
		// performBonemeal: berries = true (flag 2)
		SetBlockStateAt(Pos, Def.SetValue(State, BSP::Berries, true));
		break;

	case EBoneMealType::Bamboo:
	{
		// BambooStalkBlock.performBonemeal: 1 + nextInt(2) puta vrh naraste, dok je stabljika ispod 16, vrh u
		// stage 0 i iznad vrha zrak
		int32 Above = GetBambooHeight(Pos, 1);
		int32 Height = Above + GetBambooHeight(Pos, -1) + 1;
		const int32 Times = 1 + BoneMealRandom.RandHelper(2);
		for (int32 Index = 0; Index < Times; Index++)
		{
			const FIntVector Top = Pos + Up * Above;
			const uint16 TopState = GetBlockStateAt(Top);
			if (Height >= GBambooMaxHeight || Def.GetValue(TopState, BSP::Stage) == 1
				|| !IsValidZ(Top.Z + 1) || GetBlockTypeAt(Top + Up) != EBlockType::Air)
			{
				return;
			}
			GrowBamboo(Top, TopState, Height);
			Above++;
			Height++;
		}
		break;
	}

	case EBoneMealType::BambooSapling:
	{
		// BambooSaplingBlock.growBamboo: iznad bambus s malim liscem (flag 3); mladica tada postane bambus (updateShape)
		const FBlockDefinition* Bamboo = Registry ? Registry->GetBlockDefinition(EBlockType::Bamboo) : nullptr;
		if (Bamboo)
		{
			SetBlockType(Pos.X, Pos.Y, Pos.Z + 1, EBlockType::Bamboo, Bamboo->SetValue(0, BSP::BambooLeaves, EBambooLeaves::Small));
		}
		break;
	}

	case EBoneMealType::BigDripleaf:
	case EBoneMealType::BigDripleafStem:
	{
		// BigDripleafBlock.performBonemeal: list postane stabljika, a iznad nastane list istog smjera.
		// BigDripleafStemBlock.performBonemeal isto za list na vrhu stabljike
		FIntVector Top = Pos;
		while (GetBlockTypeAt(Top) == EBlockType::BigDripleafStem)
		{
			Top += Up;
		}
		const FBlockDefinition* Leaf = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleaf) : nullptr;
		const FBlockDefinition* Stem = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleafStem) : nullptr;
		if (!Leaf || !Stem || GetBlockTypeAt(Top) != EBlockType::BigDripleaf || !CanPlaceBigDripleafAt(Top + Up))
		{
			break;
		}
		const FIntVector Facing = Leaf->GetValue(GetBlockStateAt(Top), BSP::Facing);
		SetBlockType(Top.X, Top.Y, Top.Z, EBlockType::BigDripleafStem, Stem->SetValue(0, BSP::Facing, Facing));
		SetBlockType(Top.X, Top.Y, Top.Z + 1, EBlockType::BigDripleaf, Leaf->SetValue(0, BSP::Facing, Facing));
		break;
	}

	case EBoneMealType::SmallDripleaf:
	{
		// SmallDripleafBlock.performBonemeal: na donjoj polovici gornja postane zrak bez obavijesti (flag 18), pa
		// veliki list nasumicne visine od donje; na gornjoj isto za donju
		const FIntVector Lower = Def.GetValue(State, BSP::DoubleBlockHalf) == EDoubleBlockHalf::Upper ? Pos - Up : Pos;
		if (GetBlockTypeAt(Lower) != Def.BlockType)
		{
			break;
		}
		const FIntVector Facing = Def.GetValue(GetBlockStateAt(Lower), BSP::Facing);
		const FIntVector Upper = Lower + Up;
		if (GetBlockTypeAt(Upper) == Def.BlockType)
		{
			SetBlockData(Upper, EBlockType::Air, /*bMarkModified=*/true);
			LightEngine->UpdateForBlockChange(Upper, EBlockType::Air);
			RemoveBlockInstance(Upper);
			if (ABlock* Actor = Blocks.FindRef(Upper))
			{
				Blocks.Remove(Upper);
				Actor->Destroy();
			}
		}
		PlaceBigDripleafWithRandomHeight(Lower, Facing);
		break;
	}

	default:
		break;
	}
}

void AVoxelWorld::TickDripleafEntities()
{
	// BigDripleafBlock.entityInside za svaki lik (Entity.checkInsideBlocks: celije koje dodiruje njegova kutija,
	// smanjena za 1e-5): list bez nagiba se pocne naginjati kad lik stoji na tlu i stopala su mu iznad 11 / 16
	// celije lista (canEntityTilt). Tick likova i tick blokova su u Minecraftu oba 20 u sekundi.
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(EBlockType::BigDripleaf) : nullptr;
	if (!Def || !GetWorld())
	{
		return;
	}
	for (TActorIterator<ACharacter> It(GetWorld()); It; ++It)
	{
		const UCharacterMovementComponent* Move = It->GetCharacterMovement();
		const UCapsuleComponent* Capsule = It->GetCapsuleComponent();
		if (!Move || !Capsule || !Move->IsMovingOnGround())
		{
			continue;
		}
		const FVector Location = It->GetActorLocation();
		const double Radius = Capsule->GetScaledCapsuleRadius();
		const double HalfHeight = Capsule->GetScaledCapsuleHalfHeight();
		const double Deflate = 1e-5 * BlockSize;
		const FVector Min = Location - FVector(Radius, Radius, HalfHeight) + FVector(Deflate);
		const FVector Max = Location + FVector(Radius, Radius, HalfHeight) - FVector(Deflate);
		const FIntVector From = WorldToGrid(Min);
		const FIntVector To = WorldToGrid(Max);
		const double Feet = Location.Z - HalfHeight;
		for (int32 X = From.X; X <= To.X; X++)
		{
			for (int32 Y = From.Y; Y <= To.Y; Y++)
			{
				for (int32 Z = From.Z; Z <= To.Z; Z++)
				{
					const FIntVector Cell(X, Y, Z);
					if (GetBlockTypeAt(Cell) != EBlockType::BigDripleaf)
					{
						continue;
					}
					const uint16 State = GetBlockStateAt(Cell);
					const double CellBottom = GridToWorld(X, Y, Z).Z - BlockSize * 0.5;
					if (Def->GetValue(State, BSP::Tilt) == ETilt::None && (Feet - CellBottom) / BlockSize > GDripleafTiltHeight)
					{
						static_cast<const FBigDripleafBlock&>(Def->GetBehavior()).SetTilt(*this, Cell, State, ETilt::Unstable, nullptr);
					}
				}
			}
		}
	}
}
