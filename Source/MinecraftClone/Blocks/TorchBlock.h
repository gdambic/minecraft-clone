// Baklje po Minecraftovim BaseTorchBlock, TorchBlock, WallTorchBlock, RedstoneTorchBlock i RedstoneWallTorchBlock
// (Docs/PLAN_Torches.md). Test je Tests/TorchTest.cpp, plamen i dim Tests/ParticleTest.cpp.

#pragma once

#include "BlockBehavior.h"

/** BaseTorchBlock: stoji na sredini gornje stranice bloka ispod */
class FBaseTorchBlock : public FBlockBehavior
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
};

/** TorchBlock: dim i plamen (flameParticle; bakrena baklja copper_fire_flame) */
class FTorchBlock : public FBaseTorchBlock
{
public:
	explicit FTorchBlock(const TSharedPtr<FJsonObject>& Entry);

	virtual bool AnimateTick(IVoxelLevelAccessor& Level, const FIntVector& Pos, uint16 State, FRandomStream& Random) const override;

	/** Cestica plamena (JSON "flameParticle", TorchBlock.flameParticle); None = obicni plamen */
	FName GetFlameParticle() const { return FlameParticle; }

protected:
	/** Gdje plamen i dim nastaju */
	virtual FVector GetFlamePosition(const FIntVector& Pos, uint16 State) const;

private:
	FName FlameParticle;
};

/** WallTorchBlock: na cvrstoj stranici bloka iza sebe (facing gleda od njega) */
class FWallTorchBlock : public FTorchBlock
{
public:
	using FTorchBlock::FTorchBlock;

	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;

	/** WallTorchBlock.canSurvive za bilo koji blok sa svojstvom facing (i RedstoneWallTorchBlock) */
	static bool CanSurviveOnWall(const FBlockDefinition& Def, const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State);

	/** WallTorchBlock.getStateForPlacement: prvi vodoravni smjer s popisa u kojem blok iza nosi baklju */
	static TOptional<uint16> GetWallPlacement(const FBlockBehavior& Block, const FBlockPlaceContext& Context);

protected:
	virtual FVector GetFlamePosition(const FIntVector& Pos, uint16 State) const override;
};

/** RedstoneTorchBlock: oslonac kao baklja; struje nema, pa ni cestica */
class FRedstoneTorchBlock : public FBaseTorchBlock
{
};

/** RedstoneWallTorchBlock: oslonac i postavljanje kao zidna baklja */
class FRedstoneWallTorchBlock : public FRedstoneTorchBlock
{
public:
	virtual bool CanSurvive(const IVoxelLevelReader& Level, const FIntVector& Pos, uint16 State) const override;
	virtual TOptional<uint16> GetStateForPlacement(const FBlockPlaceContext& Context) const override;
};
