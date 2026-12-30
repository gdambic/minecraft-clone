// Znakovi po Minecraftovim StandingSignBlock, WallSignBlock, CeilingHangingSignBlock i WallHangingSignBlock
// (Docs/PLAN_AllBlocks.md, dio 4f): oslonac, postavljanje i desni klik. Tekst znaka je u VoxelWorldSignText.cpp. Testovi su
// Tests/SignTest.cpp i Tests/SignTextTest.cpp.

#pragma once

#include "BlockBehavior.h"

namespace SignBlock
{
	/**
	 * RotationSegment.convertToSegment(float) = SegmentedAnglePrecision(4).fromDegrees: Math.round(stupnjevi * 16 / 360) & 15
	 * (provjereno u bytecodeu)
	 */
	int32 RotationSegment(float Degrees);
}

/** SignBlock (i HangingSign blokovi): sadrzaj je tekst znaka */
class FSignBlock : public FBlockBehavior
{
public:
	virtual TUniquePtr<FBlockEntity> NewBlockEntity() const override { return MakeUnique<FSignBlockEntity>(); }

	/** SignBlock.useItemOn: boja na tekst strane okrenute igracu trosi jedan predmet; inace TRY_WITH_EMPTY_HAND */
	virtual EBlockUseResult UseItemOn(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FInventorySlot& InOutHeld,
		const FBlockUseContext& Context) const override;

	/** SignBlock.useWithoutItem: prozor za upis strane okrenute igracu (Player.openTextEdit); znak s voskom ne */
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;
};

/** StandingSignBlock: rotation (16 smjerova) po pogledu, na cvrstoj tvari ispod sebe (isSolid) */
class FStandingSignBlock : public FSignBlock
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** WallSignBlock: na cvrstoj tvari iza sebe (isSolid, oznaka legacy_solid); facing gleda od nje */
class FWallSignBlock : public FSignBlock
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** CeilingHangingSignBlock: rotation i attached, visi o sredini donje stranice bloka iznad */
class FCeilingHangingSignBlock : public FSignBlock
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};

/** WallHangingSignBlock: greda uz blok ili viseci znak lijevo ili desno; ne otpada */
class FWallHangingSignBlock : public FSignBlock
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;

	/** WallHangingSignBlock.canPlace: greda ima oslonac lijevo ili desno od znaka */
	bool CanPlace(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const;
};
