// Zvono po Minecraftovom BellBlock (Docs/PLAN_AllBlocks.md, korak 9, dio 9e): oslonac, postavljanje, prijelaz izmedu
// jednog i dva zida i zvonjava (onHit, isProperHit, attemptToRing). Ljuljanje je u sadrzaju bloka (FBellBlockEntity,
// BlockEntity.cpp), a tijelo crta VoxelWorldBell.cpp. Test je Tests/BellTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** BellBlock: pod, strop, jedan ili dva zida (attachment) */
class FBellBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TUniquePtr<FBlockEntity> NewBlockEntity() const override { return MakeUnique<FBellBlockEntity>(); }

	/** BellBlock.useWithoutItem -> onHit: zazvoni samo klik po pravoj strani (isProperHit) */
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;

	/** BellBlock.attemptToRing: ljuljanje u smjeru Direction (stranica pogotka) i zvuk; false = na Pos nije zvono */
	static bool AttemptToRing(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FIntVector& Direction);
};
