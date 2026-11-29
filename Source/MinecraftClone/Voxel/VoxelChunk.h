#pragma once

#include "CoreMinimal.h"
#include "BlockType.h"
#include "BiomeDefinition.h"

class UInstancedStaticMeshComponent;
class UProceduralMeshComponent;

/**
 * Konstante i koordinatni helperi chunk sustava (vidi Docs/PLAN_Chunks.md).
 *
 * Chunk je stupac 16x16 blokova kroz CIJELU visinu svijeta (Minecraftov
 * model: jedinica ucitavanja je stupac; sekcije po visini se dodaju tek s
 * visokim svjetovima). Streaming je zato 2D - chunkovi se adresiraju samo
 * po (X,Y).
 *
 * PRAVILA SPREMNOSTI ZA SUBCHUNKOVE (iz plana, sekcija 3.1):
 *  1. Formulu indeksiranja Blocks arraya zna SAMO ovaj header - sav pristup
 *     ide kroz FVoxelChunk::GetBlock/SetBlock ili VoxelGrid helpere.
 *  2. WorldHeight je jedina konstanta visine - nikad hardkodirana brojka.
 */
namespace VoxelGrid
{
	/** log2 stranice chunka - stranica MORA biti potencija dvojke (bit-shift/maska za floor-division) */
	constexpr int32 ChunkSizeLog2 = 4;
	constexpr int32 ChunkSize = 1 << ChunkSizeLog2;   // 16
	constexpr int32 ChunkSizeMask = ChunkSize - 1;    // 15

	/**
	 * Visina svijeta = zbroj tri komponente (plan 3.1): dubina za kopanje
	 * + njihaj terena 2*HeightAmplitude + zrak iznad najviseg vrha za stabla,
	 * planine (PLAN_StonyPeaks.md) i gradnju. Razina mora je Z=0 (SeaLevel),
	 * kopno je iznad nje, dno oceana do ~25 blokova ispod (PLAN_Oceans.md);
	 * kopanje ide u minus do WorldMinZ, gradnja u plus do
	 * WorldMaxZ. Blokovi zive na Z = WorldMinZ..WorldMaxZ (256 slojeva, kao
	 * Minecraft prije 1.18).
	 */
	constexpr int32 WorldHeight = 256;
	constexpr int32 WorldMinZ = -128;
	constexpr int32 WorldMaxZ = WorldMinZ + WorldHeight - 1;   // 127

	constexpr int32 BlocksPerChunk = ChunkSize * ChunkSize * WorldHeight;

	/**
	 * Velicina tablica svojstava po vrsti bloka (AVoxelWorld). Vrijednosti
	 * EBlockType moraju biti manje od ovoga; provjerava se na startu svijeta.
	 */
	constexpr int32 MaxBlockTypes = 2048;

	/**
	 * Odsjecak chunka po visini za vizuale podzemlja (AVoxelWorld, BACKLOG 0e):
	 * 16 blokova, kao stranica chunka, pa je odsjecak kocka 16x16x16.
	 */
	constexpr int32 SectionSizeLog2 = 4;
	constexpr int32 SectionsPerChunk = WorldHeight >> SectionSizeLog2;   // 16

	/** Indeks odsjecka (0 = dno svijeta) za grid Z. */
	FORCEINLINE int32 SectionIndex(int32 Z)
	{
		return (Z - WorldMinZ) >> SectionSizeLog2;
	}

	/** Broj stupaca (X,Y) u chunku - velicina per-stupac podataka poput bioma. */
	constexpr int32 ColumnsPerChunk = ChunkSize * ChunkSize;

	/**
	 * Grid -> chunk koordinata. Aritmeticki shift radi floor-division i za
	 * negativne koordinate: (-1 >> 4) == -1. Integer '/' bi dao 0 (bug:
	 * "zrcaljeni" teren oko origina) - zato NIKAD X / ChunkSize.
	 */
	FORCEINLINE FIntPoint GridToChunk(int32 X, int32 Y)
	{
		return FIntPoint(X >> ChunkSizeLog2, Y >> ChunkSizeLog2);
	}

	FORCEINLINE FIntPoint GridToChunk(const FIntVector& Pos)
	{
		return GridToChunk(Pos.X, Pos.Y);
	}

	/** Grid -> lokalna pozicija unutar chunka. Maska radi i za negativne koordinate ((-1 & 15) == 15). */
	FORCEINLINE FIntVector GridToLocal(const FIntVector& Pos)
	{
		return FIntVector(Pos.X & ChunkSizeMask, Pos.Y & ChunkSizeMask, Pos.Z);
	}

	/**
	 * Lokalna pozicija -> indeks u Blocks arrayu. Jedino mjesto koje zna
	 * formulu - ukljucivo offset kojim grid Z (WorldMinZ..WorldMaxZ) postaje
	 * 0-bazirani storage Z. Lokalni Z je dakle UVIJEK grid Z, nikad 0..47.
	 */
	FORCEINLINE int32 LocalIndex(const FIntVector& Local)
	{
		return ((Local.Z - WorldMinZ) * ChunkSize + Local.Y) * ChunkSize + Local.X;
	}

	/** Lokalni stupac (X,Y) -> indeks u per-stupac arrayu (ColumnsPerChunk elemenata). */
	FORCEINLINE int32 ColumnIndex(int32 LocalX, int32 LocalY)
	{
		return LocalY * ChunkSize + LocalX;
	}

	/** Grid pozicija prvog (jugozapadnog) stupca chunka. */
	FORCEINLINE FIntVector ChunkOrigin(const FIntPoint& Coord)
	{
		return FIntVector(Coord.X << ChunkSizeLog2, Coord.Y << ChunkSizeLog2, 0);
	}

	FORCEINLINE bool IsValidZ(int32 Z)
	{
		return Z >= WorldMinZ && Z <= WorldMaxZ;
	}

	/** Chebyshev udaljenost chunk koordinata - metrika svih streaming radijusa. */
	FORCEINLINE int32 ChunkDistance(const FIntPoint& A, const FIntPoint& B)
	{
		return FMath::Max(FMath::Abs(A.X - B.X), FMath::Abs(A.Y - B.Y));
	}

	/**
	 * Deterministicki seed chunka - jedini legalan izvor slucajnosti u
	 * generaciji (globalni RNG bi ovisio o redoslijedu ucitavanja chunkova).
	 * Salt razdvaja neovisne potrosace (stabla, buduci mob spawn...) da ne
	 * dijele isti niz.
	 */
	FORCEINLINE int32 ChunkSeed(int32 WorldSeed, const FIntPoint& Coord, uint32 Salt = 0)
	{
		return (int32)HashCombine(HashCombine(HashCombine(
			GetTypeHash(WorldSeed), GetTypeHash(Coord.X)), GetTypeHash(Coord.Y)), Salt);
	}
}

/**
 * Kljuc ISM seta u chunku: vrsta bloka i model. Stanja iste vrste koja imaju
 * razlicit model (donja, gornja i dvostruka ploca; ograda s razlicitim
 * spojevima) idu u razlicite setove, jer ISM komponenta crta jedan mesh.
 * Vrsta s jednim modelom ima samo kljuc s modelom 0, pa se EBlockType
 * pretvara u kljuc sam.
 */
struct FBlockVisualKey
{
	EBlockType Type = EBlockType::Air;
	uint16 Model = 0;

	FBlockVisualKey() = default;
	FBlockVisualKey(EBlockType InType, uint16 InModel = 0) : Type(InType), Model(InModel) {}

	bool operator==(const FBlockVisualKey& Other) const { return Type == Other.Type && Model == Other.Model; }
	friend uint32 GetTypeHash(const FBlockVisualKey& Key) { return (uint32)Key.Type | ((uint32)Key.Model << 16); }
};

/**
 * Instance set jednog tipa bloka UNUTAR jednog chunka: ISM komponenta +
 * dvosmjerni bookkeeping grid pozicija <-> indeks instance. Komponenta radi
 * RemoveAtSwap pri uklanjanju (SetRemoveSwap) pa se indeksi mijenjaju -
 * NIKAD ih ne cuvati izvan ove strukture, uvijek ici kroz GridToInstance u
 * trenutku koristenja (PLAN_InstancedStaticMesh.md 5.1).
 *
 * GC napomena: komponenta je registrirana na AVoxelWorld pa je ziva drzi
 * njegov OwnedComponents - ovoj strukturi ne treba UPROPERTY.
 */
struct FChunkInstanceSet
{
	TObjectPtr<UInstancedStaticMeshComponent> Component = nullptr;

	/** Biome tint tipa (cache iz registry definicije). != None => komponenta ima 3 custom data floata (RGB). */
	EBiomeTintType BiomeTint = EBiomeTintType::None;

	/** GLOBALNA grid pozicija -> indeks instance u komponenti */
	TMap<FIntVector, int32> GridToInstance;

	/** Indeks instance -> globalna grid pozicija (paralelan s nizom instanci u komponenti) */
	TArray<FIntVector> InstanceToGrid;
};

/** Podaci izmijenjenog chunka sacuvani pri unloadu (AVoxelWorld::RetainedModifiedChunks). */
struct FRetainedChunkData
{
	TArray<EBlockType> Blocks;
	TArray<uint16> States;
};

/** Zivotni ciklus chunka: podaci se generiraju (worker), pa primjenjuju (game thread = vizuali). */
enum class EChunkState : uint8
{
	Generating,   // worker racuna Blocks array
	DataReady,    // podaci gotovi, vizuali jos ne postoje
	Applied       // podaci + vizuali (ako je u visual ringu) - jedini editabilan
};

/** Gotov rezultat workera - putuje kroz thread-safe queue natrag na game thread. */
struct FCompletedChunkData
{
	FIntPoint Coord = FIntPoint::ZeroValue;
	uint64 RequestId = 0;
	double GenMs = 0.0;
	TArray<EBlockType> Blocks;

	/** Prazno ako su sva stanja pocetna (FChunkGenerator::GenerateChunkData) */
	TArray<uint16> States;
	TArray<uint8> Biomes;
};

/**
 * Jedan chunk: izvor istine (Blocks) + vizuali (InstanceSets).
 * Zivi u AVoxelWorld::Chunks; nikad ne postoji bez unosa u toj mapi.
 */
struct FVoxelChunk
{
	FIntPoint Coord = FIntPoint::ZeroValue;
	EChunkState State = EChunkState::Generating;

	/** Izvor istine: flat array BlocksPerChunk celija, Air = odsutnost bloka. Indeksira SAMO VoxelGrid::LocalIndex. */
	TArray<EBlockType> Blocks;

	/**
	 * Stanje bloka po celiji, paralelno s Blocks (Docs/PLAN_Torches.md): indeks
	 * stanja unutar vrste bloka, npr. smjer zidne baklje. Kao u Minecraftu,
	 * celija = vrsta bloka + vrijednosti njezinih svojstava. Generator pise
	 * samo Blocks, pa generirani teren ima pocetno stanje 0.
	 */
	TArray<uint16> States;

	/**
	 * Razina svjetla blokova po celiji, 0..15 (Minecraft block light). Prazno =
	 * u chunku nema svjetla (sve nule); niz nastaje kad prva celija dobije svjetlo.
	 */
	TArray<uint8> BlockLight;

	/**
	 * Indeks bioma po stupcu (VoxelGrid::ColumnIndex, ColumnsPerChunk elemenata)
	 * - zapisuje ga generator, svi ostali samo citaju. Prazno dok podaci nisu gotovi.
	 */
	TArray<uint8> Biomes;

	/**
	 * Vizuali povrsine - ISM set SAMO za tipove prisutne u chunku (lazy
	 * kreiranje). Sadrze izlozene blokove na ili iznad DeepThreshold stupca.
	 */
	TMap<FBlockVisualKey, FChunkInstanceSet> InstanceSets;

	/**
	 * Vizuali podzemlja po odsjeccima visine (SectionsPerChunk elemenata, prazno
	 * dok nijedan nije izgraden): izlozeni blokovi ISPOD DeepThreshold stupca.
	 * Odsjecak se gradi tek kad mu se igrac priblizi i uklanja kad se udalji,
	 * jer se spilja daleko od igraca ne moze ni vidjeti ni dotaknuti.
	 */
	TArray<TMap<FBlockVisualKey, FChunkInstanceSet>> DeepSets;

	/** Bit po odsjecku: jesu li njegovi vizuali podzemlja izgradeni. */
	uint32 DeepBuiltMask = 0;

	/**
	 * Po stupcu (ColumnIndex): Z ispod kojeg je blok "podzemlje" = najniza
	 * povrsina stupca i njegova 4 susjeda umanjena za SurfaceVisualDepth.
	 * Racuna se pri izgradnji vizuala povrsine; prazno prije toga.
	 */
	TArray<int16> DeepThreshold;

	/** Ploha mora nad stupcima s vodom (Docs/PLAN_Water.md); nullptr = chunk nema mora. Zivi kao InstanceSets. */
	TObjectPtr<UProceduralMeshComponent> WaterMesh = nullptr;

	/** Kutije koje stupce mora upisu u navmesh kao UNavArea_Water (faza 5). Zive kao WaterMesh. */
	TArray<TObjectPtr<class UBoxComponent>> WaterNavBoxes;

	/** Je li igrac mijenjao chunk - odreduje cuva li se sadrzaj pri unloadu (plan 3.1). */
	bool bModified = false;

	/**
	 * Bit po odsjecku: ima li u njemu blok koji reagira na nasumicni tick
	 * (Minecraftov LevelChunkSection.isRandomlyTicking). Racuna se kad zatreba;
	 * svaka izmjena bloka ga ponistava.
	 */
	uint32 RandomTickMask = 0;
	bool bRandomTickMaskValid = false;

	/** Jesu li instance izgradene (chunk je u visual ringu). */
	bool bVisualsBuilt = false;

	/**
	 * Redni broj async zahtjeva generacije (plan, rizik 6): rezultat s workera
	 * se prihvaca samo ako se id poklapa - stiti od zastarjelog rezultata kad
	 * je chunk u meduvremenu unloadan pa ponovno zatrazen.
	 */
	uint64 GenRequestId = 0;

	FVoxelChunk() = default;
	explicit FVoxelChunk(FIntPoint InCoord)
		: Coord(InCoord)
	{
		Blocks.SetNumZeroed(VoxelGrid::BlocksPerChunk);
		States.SetNumZeroed(VoxelGrid::BlocksPerChunk);
		static_assert((int32)EBlockType::Air == 0, "SetNumZeroed pretpostavlja Air == 0");
	}

	EBlockType GetBlock(const FIntVector& Local) const
	{
		if (!VoxelGrid::IsValidZ(Local.Z))
		{
			return EBlockType::Air;
		}
		return Blocks[VoxelGrid::LocalIndex(Local)];
	}

	void SetBlock(const FIntVector& Local, EBlockType Type, uint16 BlockState = 0)
	{
		if (VoxelGrid::IsValidZ(Local.Z))
		{
			bRandomTickMaskValid = false;
			Blocks[VoxelGrid::LocalIndex(Local)] = Type;
			States[VoxelGrid::LocalIndex(Local)] = BlockState;
		}
	}

	uint16 GetState(const FIntVector& Local) const
	{
		return VoxelGrid::IsValidZ(Local.Z) ? States[VoxelGrid::LocalIndex(Local)] : 0;
	}

	uint8 GetLight(const FIntVector& Local) const
	{
		return BlockLight.Num() > 0 && VoxelGrid::IsValidZ(Local.Z) ? BlockLight[VoxelGrid::LocalIndex(Local)] : 0;
	}

	void SetLight(const FIntVector& Local, uint8 Level)
	{
		if (!VoxelGrid::IsValidZ(Local.Z) || (BlockLight.Num() == 0 && Level == 0))
		{
			return;
		}
		if (BlockLight.Num() == 0)
		{
			BlockLight.SetNumZeroed(VoxelGrid::BlocksPerChunk);
		}
		BlockLight[VoxelGrid::LocalIndex(Local)] = Level;
	}
};
