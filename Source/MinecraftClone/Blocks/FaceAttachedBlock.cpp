#include "FaceAttachedBlock.h"
#include "Dom/JsonObject.h"

namespace BSP = BlockStateProperties;

bool FFaceAttachedBlock::CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const
{
	// FaceAttachedHorizontalDirectionalBlock.canAttach: cvrsta stranica bloka na koji je gumb ili poluga
	// pricvrscena - ispod (floor), iznad (ceiling) ili iza (wall)
	const FBlockDefinition& Def = GetDefinition();
	const EAttachFace Face = Def.GetOptionalValue(State, BSP::AttachFace).Get(EAttachFace::Wall);
	const FIntVector Outward = Face == EAttachFace::Floor ? FIntVector(0, 0, 1)
		: Face == EAttachFace::Ceiling ? FIntVector(0, 0, -1)
		: Def.GetFacing(State);
	return Outward != FIntVector::ZeroValue && Level.IsFaceSturdy(Pos - Outward, Outward);
}

TOptional<uint16> FFaceAttachedBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// FaceAttachedHorizontalDirectionalBlock.getStateForPlacement: prvi smjer s popisa u kojem blok moze opstati.
	// Okomit smjer daje pod ili strop, a facing je vodoravni pogled igraca; vodoravan smjer daje zid
	const FBlockDefinition& Def = GetDefinition();
	for (const FIntVector& Direction : Context.NearestLookingDirections)
	{
		uint16 Candidate = 0;
		if (Direction.Z != 0)
		{
			Candidate = Def.SetValue(0, BSP::AttachFace, Direction.Z > 0 ? EAttachFace::Ceiling : EAttachFace::Floor);
			Candidate = Def.SetValue(Candidate, BSP::Facing, Context.HorizontalDirection);
		}
		else
		{
			Candidate = Def.SetValue(0, BSP::AttachFace, EAttachFace::Wall);
			Candidate = Def.SetValue(Candidate, BSP::Facing, Direction * -1);
		}
		if (CanSurvive(Context.Level, Context.Pos, Candidate))
		{
			return Candidate;
		}
	}
	return {};
}

bool FLeverBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	// LeverBlock.useWithoutItem: svaki klik prebaci polugu. LeverBlock.playSound: glasnoca 0.3,
	// visina 0.6 kad se ukljuci i 0.5 kad se iskljuci
	const FBlockDefinition& Def = GetDefinition();
	const bool bPowered = !Def.GetValue(State, BSP::Powered);
	Level.SetBlockStateAt(Pos, Def.SetValue(State, BSP::Powered, bPowered));
	Level.PlayUseSound(Pos, Def.BlockType, bPowered, 0.3f, bPowered ? 0.6f : 0.5f);
	return true;
}

FButtonBlock::FButtonBlock(const TSharedPtr<FJsonObject>& Entry)
{
	if (Entry.IsValid())
	{
		Entry->TryGetNumberField(TEXT("pressTicks"), PressTicks);
	}
}

bool FButtonBlock::UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const
{
	// ButtonBlock.useWithoutItem: pritisnut gumb klik potrosi, ali ne radi nista; inace se pritisne i sam vrati
	// nakon PressTicks tickova. ButtonBlock.playSound: glasnoca i visina 1 (ostalo daje sounds.json)
	const FBlockDefinition& Def = GetDefinition();
	if (!Def.GetValue(State, BSP::Powered))
	{
		Level.SetBlockStateAt(Pos, Def.SetValue(State, BSP::Powered, true));
		Level.ScheduleBlockTick(Pos, PressTicks);
		Level.PlayUseSound(Pos, Def.BlockType, true, 1.f, 1.f);
	}
	return true;
}

void FButtonBlock::Tick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const
{
	// ButtonBlock.tick: pritisnut gumb se vraca
	const FBlockDefinition& Def = GetDefinition();
	if (Def.GetValue(State, BSP::Powered))
	{
		Level.SetBlockStateAt(Pos, Def.SetValue(State, BSP::Powered, false));
		Level.PlayUseSound(Pos, Def.BlockType, false, 1.f, 1.f);
	}
}
