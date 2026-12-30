#pragma once

#include "CoreMinimal.h"

/**
 * Mjere svijeta i vremena zajednicke cijeloj igri.
 * Svaka klasa koja racuna u blokovima, pikselima ili Minecraftovim tickovima cita ih odavde.
 */
namespace VoxelConstants
{
	/** Velicina jednog bloka u UE jedinicama */
	inline constexpr float BlockSize = 100.0f;

	/** Minecraftovih piksela po bloku (tekstura 16x16, koordinate modela 0-16) */
	inline constexpr float PixelsPerBlock = 16.0f;

	/** Minecraftov tick: 20 u sekundi */
	inline constexpr float TicksPerSecond = 20.0f;
	inline constexpr float TickSeconds = 1.0f / TicksPerSecond;

	/** Level.noCollision i AABB.intersects: dodir ploha nije sudar (u blokovima) */
	inline constexpr double TouchEpsilon = 1e-7;
}
