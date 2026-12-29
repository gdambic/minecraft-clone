// Oksidacija bakra po Minecraftovim WeatheringCopper i ChangeOverTimeBlock (Docs/PLAN_AllBlocks.md, korak 9, dio 9a).
// Svaki blok koji ima "weathering" u Blocks.json oksidira kroz zadani RandomTick osnove ponasanja; vrata i skrinja
// ogranicavaju to kroz CanChangeOverTime. Sjekira i sace su u VoxelWorldCopper.cpp. Testovi su Tests/CopperTest.cpp i
// Tests/CopperShapeTest.cpp.

#pragma once

#include "BlockBehavior.h"

namespace WeatheringCopper
{
	/**
	 * ChangeOverTimeBlock.changeOverTime: s vjerojatnoscu 0.0569 getNextState; manje oksidiran susjed do Manhattanove
	 * udaljenosti 4 zaustavlja promjenu, vise oksidirani je ubrzavaju
	 */
	void ChangeOverTime(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FBlockDefinition& Def, FRandomStream& Random);

	/**
	 * Bakreni blok postane NewType sa svojstvima istog imena (Block.withPropertiesOf). Sadrzaj bakrene skrinje ostaje
	 * (CopperChestBlock.shouldChangedStateKeepBlockEntity), a druga polovica dvostruke postane isti blok
	 */
	void ChangeBlock(IVoxelLevelAccessor& Level, const FIntVector& Pos, const FBlockDefinition& Def, EBlockType NewType);
}
