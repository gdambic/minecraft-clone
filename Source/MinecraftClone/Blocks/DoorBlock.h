// Vrata, poklopci i vrata ograde po Minecraftovim DoorBlock, TrapDoorBlock i FenceGateBlock. Test je
// Tests/DoorTest.cpp, bakrena vrata Tests/CopperShapeTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** DoorBlock: dva bloka (half), sarka po susjedima, desni klik otvara (openByHand) */
class FDoorBlock : public FBlockBehavior
{
public:
	explicit FDoorBlock(const TSharedPtr<FJsonObject>& Entry);

	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual void SetPlacedBy(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;

	/** WeatheringCopperDoorBlock: oksidira donja polovica, gornja je slijedi (UpdateShape) */
	virtual bool CanChangeOverTime(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;

	/** BlockSetType.canOpenByHand (JSON "openByHand"); zeljezna vrata ne */
	bool CanOpenByHand() const { return bOpenByHand; }

private:
	/** DoorBlock.getHinge: je li sarka desno */
	static bool IsHingeRight(const FBlockPlaceContext& Context);

	bool bOpenByHand = true;
};

/** TrapDoorBlock: facing i half po kliknutoj stranici, desni klik otvara (openByHand) */
class FTrapDoorBlock : public FBlockBehavior
{
public:
	explicit FTrapDoorBlock(const TSharedPtr<FJsonObject>& Entry);

	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;

	/** BlockSetType.canOpenByHand (JSON "openByHand") */
	bool CanOpenByHand() const { return bOpenByHand; }

private:
	bool bOpenByHand = true;
};

/** FenceGateBlock: otvara se prema igracu, in_wall izmedu zidova */
class FFenceGateBlock : public FBlockBehavior
{
public:
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
	virtual FBlockCellState UpdateShape(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual bool UseWithoutItem(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, const FBlockUseContext& Context) const override;
};
