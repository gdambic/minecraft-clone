#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "BlockType.h"
#include "FallingBlock.generated.h"

class AVoxelWorld;
class UStaticMesh;
class UStaticMeshComponent;
class UMaterialInterface;

/**
 * Blok koji pada (Minecraftov FallingBlockEntity): pijesak ili sljunak koji je
 * ostao bez oslonca. Nije blok u podacima svijeta nego privremeni objekt; kad
 * dotakne tlo, opet postane blok ili, ako je mjesto zauzeto, predmet.
 *
 * Ne ticka sam: korake mu daje AVoxelWorld u svom ticku blokova (20 puta u
 * sekundi), kao sto Minecraft entitete ticka u ticku razine.
 */
UCLASS()
class MINECRAFTCLONE_API AFallingBlock : public AActor
{
	GENERATED_BODY()

public:
	AFallingBlock();

	/** Postavi blok koji pada iz celije Pos. */
	void Init(const FIntVector& Pos, EBlockType Type, uint16 State, UStaticMesh* Mesh, UMaterialInterface* Material, const FVector& WorldLocation, float BlockSize);

	/**
	 * Jedan tick pada, redom kao FallingBlockEntity.tick: gravitacija, pomak,
	 * provjera tla, otpor zraka. Vraca false kad je pad gotov (blok postavljen,
	 * ispao kao predmet ili nestao) - tada ga svijet unistava.
	 */
	bool StepTick(AVoxelWorld& World);

	/** Polozaj izmedu dva ticka; Partial 0..1. */
	void UpdateVisual(float Partial);

	EBlockType GetBlockType() const { return BlockType; }

	/** Gravitacija i otpor zraka po ticku (FallingBlockEntity.getDefaultGravity, tick), u blokovima */
	static constexpr double Gravity = 0.04;
	static constexpr double Drag = 0.98;

private:
	UPROPERTY()
	TObjectPtr<UStaticMeshComponent> MeshComponent;

	EBlockType BlockType = EBlockType::Air;
	uint16 BlockState = 0;

	/** Stupac u kojem pada */
	int32 GridX = 0;
	int32 GridY = 0;

	/** Visina sredista u blokovima (celija k ima srediste na k) i brzina u blokovima po ticku */
	double CenterZ = 0.0;
	double PreviousCenterZ = 0.0;
	double VelocityZ = 0.0;

	/** Tickova od pocetka pada */
	int32 Time = 0;

	/** Polozaj sredista celije (GridX, GridY, 0) u svijetu i velicina bloka, za prikaz */
	FVector ColumnOrigin = FVector::ZeroVector;
	float BlockSizeUU = 100.f;
};
