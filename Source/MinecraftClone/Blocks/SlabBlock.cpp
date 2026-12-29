#include "SlabBlock.h"

namespace BSP = BlockStateProperties;

bool FSlabBlock::CanBeReplaced(uint16 State, const FBlockReplaceContext& Context) const
{
	// SlabBlock.canBeReplaced: polovica prima drugu polovicu iste ploce. Kliknuta donja je prima odozgo (ili sa strane
	// u gornju polovicu), gornja odozdo (ili sa strane u donju); polovica u susjednoj celiji uvijek
	const ESlabType Type = GetDefinition().GetValue(State, BSP::SlabType);
	if (Type == ESlabType::Double || GetDefinition().PlaceableFromItem != Context.Item)
	{
		return false;
	}
	if (!Context.bReplacingClicked)
	{
		return true;
	}
	const bool bSide = Context.ClickedFace.Z == 0;
	return Type == ESlabType::Bottom ? Context.ClickedFace.Z > 0 || (bSide && Context.bClickUpperHalf)
		: Context.ClickedFace.Z < 0 || (bSide && !Context.bClickUpperHalf);
}

TOptional<uint16> FSlabBlock::GetStateForPlacement(const FBlockPlaceContext& Context) const
{
	// SlabBlock.getStateForPlacement: ista ploca na mjestu postojece daje dvostruku; inace gornja za klik na donju
	// stranicu bloka iznad ili u gornju polovicu bocne stranice
	if (Context.Level.GetBlockTypeAt(Context.Pos) == GetDefinition().BlockType)
	{
		return GetDefinition().SetValue(Context.Level.GetBlockStateAt(Context.Pos), BSP::SlabType, ESlabType::Double);
	}
	const bool bTop = Context.ClickedFace.Z < 0 || (Context.ClickedFace.Z == 0 && Context.bClickUpperHalf);
	return GetDefinition().SetValue(0, BSP::SlabType, bTop ? ESlabType::Top : ESlabType::Bottom);
}
