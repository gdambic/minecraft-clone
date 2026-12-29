#include "BellBlock.h"

namespace BSP = BlockStateProperties;

namespace
{
	/** FaceAttachedHorizontalDirectionalBlock.canAttach: cvrsta stranica susjeda u smjeru Direction, okrenuta prema zvonu */
	bool CanAttach(const IVoxelLevelReader& Level, const FIntVector& Pos, const FIntVector& Direction)
	{
		return Level.IsFaceSturdy(Pos + Direction, Direction * -1);
	}
}

bool FBellBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// BellBlock.canSurvive: pod (getConnectedDirection UP) - cvrsta gornja stranica bloka ispod; strop - Block.canSupportCenter
	// donje stranice bloka iznad; zid - cvrsta stranica bloka u smjeru facing (FaceAttachedHorizontalDirectionalBlock.canAttach).
	// Zvono na dva zida updateShape nikad ne rusi (svede ga na jedan zid), pa ovdje opstaje; postavlja se samo kad oba
	// zida drze
	const FBlockDefinition& Def = GetDefinition();
	const EBellAttachType Attachment = Def.GetValue(State, BSP::BellAttachment);
	if (Attachment == EBellAttachType::Floor)
	{
		return Level.IsFaceSturdy(Pos + FIntVector(0, 0, -1), FIntVector(0, 0, 1));
	}
	if (Attachment == EBellAttachType::Ceiling)
	{
		return Level.CanSupportCenter(Pos + FIntVector(0, 0, 1), /*bTop=*/false);
	}
	if (Attachment == EBellAttachType::DoubleWall)
	{
		return true;
	}
	const FIntVector Facing = Def.GetFacing(State);
	return Facing != FIntVector::ZeroValue && CanAttach(Level, Pos, Facing);
}

TOptional<uint16> FBellBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// BellBlock.getStateForPlacement: klik na gornju ili donju stranicu daje pod ili strop (facing = vodoravni pogled);
	// klik na bok daje zid (facing prema kliknutom bloku), dva zida kad drze oba susjeda na toj osi. Zid koji ne drzi:
	// pod ako je ispod cvrsta gornja stranica, inace strop, s istim facing
	const FBlockDefinition& Def = GetDefinition();
	const FIntVector& ClickedFace = Context.ClickedFace;
	if (ClickedFace.Z != 0)
	{
		uint16 Candidate = Def.SetValue(0, BSP::BellAttachment, ClickedFace.Z < 0 ? EBellAttachType::Ceiling : EBellAttachType::Floor);
		Candidate = Def.SetValue(Candidate, BSP::Facing, Context.HorizontalDirection);
		return CanSurvive(Context.Level, Context.Pos, Candidate) ? TOptional<uint16>(Candidate) : TOptional<uint16>();
	}
	if (ClickedFace == FIntVector::ZeroValue)
	{
		return {};
	}
	const FIntVector Facing = ClickedFace * -1;
	const bool bAttached = CanAttach(Context.Level, Context.Pos, Facing);
	const bool bDouble = bAttached && CanAttach(Context.Level, Context.Pos, ClickedFace);
	uint16 Candidate = Def.SetValue(0, BSP::Facing, Facing);
	Candidate = Def.SetValue(Candidate, BSP::BellAttachment, bDouble ? EBellAttachType::DoubleWall : EBellAttachType::SingleWall);
	if (bAttached)
	{
		return Candidate;
	}
	const bool bFloor = Context.Level.IsFaceSturdy(Context.Pos + FIntVector(0, 0, -1), FIntVector(0, 0, 1));
	Candidate = Def.SetValue(Candidate, BSP::BellAttachment, bFloor ? EBellAttachType::Floor : EBellAttachType::Ceiling);
	return CanSurvive(Context.Level, Context.Pos, Candidate) ? TOptional<uint16>(Candidate) : TOptional<uint16>();
}

FBlockCellState FBellBlock::UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// BellBlock.updateShape za susjede na osi facing. Zvono na dva zida: susjed u smjeru direction kojem stranica direction
	// (ne ona prema zvonu, kao u jaru) nije cvrsta -> jedan zid, facing suprotno od direction. Zvono na jednom zidu: susjed
	// nasuprot zidu sa cvrstom stranicom facing -> dva zida
	const FBlockDefinition& Def = GetDefinition();
	const EBellAttachType Attachment = Def.GetValue(State, BSP::BellAttachment);
	const FIntVector Facing = Def.GetFacing(State);
	if (Facing == FIntVector::ZeroValue)
	{
		return { Def.BlockType, State };
	}
	if (Attachment == EBellAttachType::DoubleWall)
	{
		for (const FIntVector& Direction : { Facing, Facing * -1 })
		{
			if (!Level.IsFaceSturdy(Pos + Direction, Direction))
			{
				const uint16 Single = Def.SetValue(State, BSP::BellAttachment, EBellAttachType::SingleWall);
				return { Def.BlockType, Def.SetValue(Single, BSP::Facing, Direction * -1) };
			}
		}
	}
	else if (Attachment == EBellAttachType::SingleWall && Level.IsFaceSturdy(Pos - Facing, Facing))
	{
		return { Def.BlockType, Def.SetValue(State, BSP::BellAttachment, EBellAttachType::DoubleWall) };
	}
	return { Def.BlockType, State };
}
