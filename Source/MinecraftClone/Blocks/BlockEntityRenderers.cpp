// Rendereri sadrzaja blokova prepisani iz bytecodea 1.21.11: SignRenderer i AbstractSignRenderer, ShelfRenderer,
// SpawnerRenderer, ChestRenderer i ChestModel, BellRenderer i BellModel, DecoratedPotRenderer.

#include "BlockEntityRenderers.h"
#include "BlockModel.h"
#include "BlockPartActor.h"
#include "BlockRegistry.h"
#include "ContainerBlock.h"
#include "CreatureBase.h"
#include "MinecraftClone.h"
#include "MinecraftCloneSettings.h"
#include "MinecraftFont.h"
#include "ShelfItemsActor.h"
#include "SignTextActor.h"
#include "SpawnerDisplayActor.h"
#include "VoxelChunkRenderer.h"
#include "VoxelConstants.h"
#include "VoxelWorld.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInterface.h"

using namespace VoxelGrid;
namespace BSP = BlockStateProperties;

namespace
{
	/** Zakret oko Minecraftove osi y (gore), desno pravilo kao Axis.YP.rotationDegrees */
	FVector3f RotateMcY(const FVector3f& V, float Degrees)
	{
		const float Rad = FMath::DegreesToRadians(Degrees);
		const float C = FMath::Cos(Rad);
		const float S = FMath::Sin(Rad);
		return FVector3f(V.X * C + V.Z * S, V.Y, -V.X * S + V.Z * C);
	}

	/**
	 * Vektor u nasim osima zakrenut Minecraftovim zakretom oko osi (0 = x, 1 = y gore, 2 = z jug) za kut u
	 * radijanima (Axis.rotation, desna ruka). Minecraftov y je nas Z, a z nas Y.
	 */
	FVector RotateMcAxis(int32 McAxis, float Angle, const FVector& Ours)
	{
		const double C = FMath::Cos(Angle);
		const double S = FMath::Sin(Angle);
		double X = Ours.X, Y = Ours.Z, Z = Ours.Y;
		double RX = X, RY = Y, RZ = Z;
		if (McAxis == 0)
		{
			RY = Y * C - Z * S;
			RZ = Y * S + Z * C;
		}
		else if (McAxis == 1)
		{
			RX = X * C + Z * S;
			RZ = -X * S + Z * C;
		}
		else
		{
			RX = X * C - Y * S;
			RY = X * S + Y * C;
		}
		return FVector(RX, RZ, RY);
	}

	/** Minecraftov zakret oko osi kao nas kvaternion (redovi matrice su slike baznih vektora) */
	FQuat McQuat(int32 McAxis, float Angle)
	{
		return FQuat(FMatrix(RotateMcAxis(McAxis, Angle, FVector(1., 0., 0.)), RotateMcAxis(McAxis, Angle, FVector(0., 1., 0.)),
			RotateMcAxis(McAxis, Angle, FVector(0., 0., 1.)), FVector::ZeroVector));
	}

	/** Direction.toYRot u stupnjevima po smjeru u nasim osima (jug 0, zapad 90, sjever 180, istok 270) */
	float ToYRot(const FIntVector& Facing)
	{
		return Facing.Y > 0 ? 0.f : Facing.X < 0 ? 90.f : Facing.Y < 0 ? 180.f : 270.f;
	}

	/**
	 * BellModel.setupAnim: kut sin(t / pi) / (4 + t / 3); udarac sa sjevera xRot = -kut, s juga xRot = kut, s istoka
	 * zRot = -kut, sa zapada zRot = kut (ModelPart.translateAndRotate, rotationZYX). Minecraftove osi u nasima: x je X,
	 * y je Z, z je Y.
	 */
	FQuat BellBodyRotation(const FIntVector& Direction, float Ticks)
	{
		const float Angle = FMath::Sin(Ticks / UE_PI) / (4.f + Ticks / 3.f);
		float XRot = 0.f;
		float ZRot = 0.f;
		if (Direction == FIntVector(0, -1, 0))
		{
			XRot = -Angle;
		}
		else if (Direction == FIntVector(0, 1, 0))
		{
			XRot = Angle;
		}
		else if (Direction == FIntVector(1, 0, 0))
		{
			ZRot = -Angle;
		}
		else if (Direction == FIntVector(-1, 0, 0))
		{
			ZRot = Angle;
		}
		if (XRot != 0.f)
		{
			// Oko Minecraftove osi x: y' = cy - sz, z' = sy + cz; nasi Y' = cY + sZ, Z' = -sY + cZ
			const float C = FMath::Cos(XRot), S = FMath::Sin(XRot);
			return FQuat(FMatrix(FVector(1., 0., 0.), FVector(0., C, -S), FVector(0., S, C), FVector::ZeroVector));
		}
		if (ZRot != 0.f)
		{
			// Oko Minecraftove osi z: x' = cx - sy, y' = sx + cy; nasi X' = cX - sZ, Z' = sX + cZ
			const float C = FMath::Cos(ZRot), S = FMath::Sin(ZRot);
			return FQuat(FMatrix(FVector(C, 0., S), FVector(0., 1., 0.), FVector(-S, 0., C), FVector::ZeroVector));
		}
		return FQuat::Identity;
	}

	/** Model dijela bloka (poklopac, tijelo zvona) pomaknut tako da je Pivot u ishodistu, kao mesh */
	UStaticMesh* BuildPartMesh(UObject* Outer, const FString& Name, const FBlockModel& Source, const FVector3f& Pivot, UMaterialInterface* Material)
	{
		FBlockModel Model = Source;
		const FVector3f Shift = FVector3f(8.f) - Pivot;
		for (FBlockModelQuad& Quad : Model.Quads)
		{
			for (FVector3f& Position : Quad.Positions)
			{
				Position += Shift;
			}
		}
		return BlockModel::BuildStaticMesh(Outer, FName(*Name), Model, Material, FBox(FVector(-VoxelConstants::BlockSize), FVector(VoxelConstants::BlockSize)), VoxelConstants::BlockSize);
	}

	template <typename TActor>
	TActor* SpawnDisplayActor(UWorld* World, const FVector& Location)
	{
		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		return World->SpawnActor<TActor>(TActor::StaticClass(), FTransform(Location), Params);
	}
}

// === OSNOVA ===

FBlockEntity* FBlockEntityRenderer::FindEntityBase(const FIntVector& Pos) const
{
	const TUniquePtr<FBlockEntity>* Found = World.BlockEntities.Find(Pos);
	return Found ? Found->Get() : nullptr;
}

bool FBlockEntityRenderer::HasVisuals(const FIntVector& Pos) const
{
	return World.Renderer->HasVisuals(GridToChunk(Pos));
}

const FBlockAssets* FBlockEntityRenderer::FindAssets(EBlockType Type) const
{
	return World.BlockAssetCache.Find(Type);
}

FTransform FBlockEntityRenderer::GetInstanceTransform(const FIntVector& Pos, EBlockType Type, uint16 State) const
{
	return World.GetBlockInstanceTransform(Pos, Type, State);
}

void FBlockEntityRenderer::SetVisualTransform(const FIntVector& Pos, const FTransform& Transform) const
{
	World.SetBlockVisualTransform(Pos, Transform);
}

// === ZNAK ===

ASignTextActor* FSignRenderer::GetActor(const FIntVector& Pos) const
{
	const TObjectPtr<ASignTextActor>* Actor = Actors.Find(Pos);
	return Actor && IsValid(*Actor) ? Actor->Get() : nullptr;
}

void FSignRenderer::BuildTextQuads(const FBlockDefinition& Def, uint16 State, const FSignText& Text, bool bFront, TArray<FBlockModelQuad>& Out)
{
	// AbstractSignRenderer.renderSignText: translateSign (pomak, zakret -getYRotationDegrees,
	// pomak), za straznju stranu pola kruga, pa translate(TEXT_OFFSET) i scale(s, -s, s).
	// Redak i: x = -sirina / 2, y = i * visina retka - 4 * visina retka / 2 (cijeli brojevi).
	const FSignTextParams& Params = Def.Sign;
	const float Yaw = Def.GetStateBakedYaw(State);
	const float S = Params.TextScale;
	const auto ToCell = [&](float X, float Y)
	{
		FVector3f P = FVector3f(X * S, -Y * S, 0.f) + Params.TextOffset;
		if (!bFront)
		{
			P = RotateMcY(P, 180.f);
		}
		P = RotateMcY(P + Params.RenderOffset, -Yaw) + Params.RenderOrigin;
		return P * 16.f;
	};
	const FVector3f Normal = RotateMcY(RotateMcY(FVector3f(0.f, 0.f, 1.f), bFront ? 0.f : 180.f), -Yaw);

	const FMinecraftFont& Font = FMinecraftFont::Get();
	const FColor Color = Text.GetRenderColor();
	const int32 Half = 4 * Params.LineHeight / 2;
	for (int32 Line = 0; Line < FSignText::NumLines; Line++)
	{
		const FString& String = Text.Lines[Line];
		float Pen = (float)(-Font.GetWidth(String) / 2);
		const float Y = (float)(Line * Params.LineHeight - Half);
		for (const TCHAR Char : String)
		{
			if (const FMinecraftGlyph* Glyph = Font.FindGlyph(Char))
			{
				FBlockModelQuad Quad;
				Quad.Positions[0] = ToCell(Pen, Y + Glyph->Top);
				Quad.Positions[1] = ToCell(Pen + Glyph->Right, Y + Glyph->Top);
				Quad.Positions[2] = ToCell(Pen + Glyph->Right, Y + Glyph->Bottom);
				Quad.Positions[3] = ToCell(Pen, Y + Glyph->Bottom);
				Quad.UVs[0] = Glyph->UV;
				Quad.UVs[1] = Glyph->UV + FVector2f(Glyph->CellSize.X, 0.f);
				Quad.UVs[2] = Glyph->UV + Glyph->CellSize;
				Quad.UVs[3] = Glyph->UV + FVector2f(0.f, Glyph->CellSize.Y);
				Quad.Normal = Normal;
				Quad.Color = Color;
				Out.Add(Quad);
			}
			Pen += Font.GetAdvance(Char);
		}
	}
}

void FSignRenderer::Refresh(const FIntVector& Pos)
{
	const UBlockRegistry* Registry = World.GetRegistry();
	const FSignBlockEntity* Entity = FindEntity<FSignBlockEntity>(Pos);
	const bool bShow = Registry && HasVisuals(Pos) && Entity && Entity->Type == World.GetBlockTypeAt(Pos)
		&& (Entity->Front.HasMessage() || Entity->Back.HasMessage());
	ASignTextActor* Actor = GetActor(Pos);
	if (!bShow)
	{
		if (Actor)
		{
			Actor->Destroy();
		}
		Actors.Remove(Pos);
		return;
	}
	if (!Actor)
	{
		Actor = SpawnDisplayActor<ASignTextActor>(World.GetWorld(), World.GridToWorld(Pos.X, Pos.Y, Pos.Z));
		if (!Actor)
		{
			return;
		}
		Actors.Add(Pos, Actor);
	}

	const uint16 State = World.GetBlockStateAt(Pos);
	const FBlockDefinition* Def = Registry->GetBlockDefinition(Entity->Type);
	FBlockModel Model;
	Model.TextureSize = FMinecraftFont::Get().GetAtlasSize();
	if (Def && Def->Sign.bValid)
	{
		BuildTextQuads(*Def, State, Entity->Front, true, Model.Quads);
		BuildTextQuads(*Def, State, Entity->Back, false, Model.Quads);
	}
	static TWeakObjectPtr<UMaterialInterface> Material;
	if (!Material.IsValid())
	{
		Material = GetDefault<UMinecraftCloneSettings>()->SignTextMaterial.LoadSynchronous();
		if (!Material.IsValid())
		{
			UE_LOG(LogVoxelBlocks, Error, TEXT("SignText: nema %s - pokreni Tools > MinecraftClone > Import Block Textures"),
				*GetDefault<UMinecraftCloneSettings>()->SignTextMaterial.ToString());
		}
	}
	UStaticMesh* Mesh = Model.Quads.Num() > 0
		? BlockModel::BuildStaticMesh(Actor, TEXT("SignText"), Model, Material.Get(), FBox(FVector(-1.f), FVector(1.f)), VoxelConstants::BlockSize)
		: nullptr;
	Actor->SetTextMesh(Mesh);
	Actor->GlyphCount = Model.Quads.Num();
}

// === POLICA ===

void FShelfRenderer::Refresh(const FIntVector& Pos)
{
	const UBlockRegistry* Registry = World.GetRegistry();
	const FContainerBlockEntity* Entity = FindEntity<FContainerBlockEntity>(Pos);
	const EBlockType Type = World.GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	const bool bShow = Def && HasVisuals(Pos) && Entity && Entity->Type == Type && Def->Behavior == EBlockBehavior::Shelf
		&& Entity->Slots.ContainsByPredicate([](const FInventorySlot& Slot) { return !Slot.IsEmpty(); });
	TObjectPtr<AShelfItemsActor>* Existing = Actors.Find(Pos);
	AShelfItemsActor* Actor = Existing && IsValid(*Existing) ? Existing->Get() : nullptr;
	if (!bShow)
	{
		if (Actor)
		{
			Actor->Destroy();
		}
		Actors.Remove(Pos);
		return;
	}
	if (!Actor)
	{
		Actor = SpawnDisplayActor<AShelfItemsActor>(World.GetWorld(), World.GridToWorld(Pos.X, Pos.Y, Pos.Z));
		if (!Actor)
		{
			return;
		}
		Actors.Add(Pos, Actor);
	}

	const uint16 State = World.GetBlockStateAt(Pos);
	// ShelfRenderer.submit: zakret oko y za -facing.toYRot; submitItem: pomak ((polje - 1) * 0.3125, 0, -0.25)
	// od sredine bloka, mjerilo 0.25, predmet centriran po visini; ON_SHELF zakret modela predmeta (block.json
	// 180 oko y, ravna slika bez zakreta)
	const float FrameAngle = FMath::DegreesToRadians(-ToYRot(Def->GetFacing(State)));
	for (int32 Slot = 0; Slot < AShelfItemsActor::NumSlots; Slot++)
	{
		const FInventorySlot Item = Entity->Slots.IsValidIndex(Slot) ? Entity->Slots[Slot] : FInventorySlot();
		const FItemDefinition* ItemDef = !Item.IsEmpty() ? Registry->GetItemDefinition(Item.ItemType) : nullptr;
		const bool bFlat = ItemDef && ItemDef->Display.Type == TEXT("sprite");
		const FVector Offset = RotateMcAxis(1, FrameAngle, FVector((Slot - 1) * 0.3125, -0.25, 0.)) * VoxelConstants::BlockSize;
		const FQuat Rotation = McQuat(1, FrameAngle + (bFlat ? 0.f : UE_PI));
		Actor->SetSlotItem(Slot, Item.IsEmpty() ? EItemType::None : Item.ItemType, Offset, Rotation.Rotator());
	}
}

// === STVARATELJ ===

void FSpawnerRenderer::Refresh(const FIntVector& Pos)
{
	const FSpawnerBlockEntity* Entity = FindEntity<FSpawnerBlockEntity>(Pos);
	const FEntityTypeDefinition* Type = Entity && !Entity->Spawner.Entity.IsNone() ? World.GetEntityType(Entity->Spawner.Entity) : nullptr;
	const TSubclassOf<ACreatureBase> Class = Type ? World.GetCreatureClass(Entity->Spawner.Entity) : nullptr;
	const bool bShow = HasVisuals(Pos) && Entity && Entity->Type == World.GetBlockTypeAt(Pos) && Class;
	TObjectPtr<ASpawnerDisplayActor>* Existing = Actors.Find(Pos);
	ASpawnerDisplayActor* Actor = Existing && IsValid(*Existing) ? Existing->Get() : nullptr;
	if (!bShow)
	{
		if (Actor)
		{
			Actor->Destroy();
		}
		Actors.Remove(Pos);
		return;
	}
	if (!Actor)
	{
		Actor = SpawnDisplayActor<ASpawnerDisplayActor>(World.GetWorld(), World.GridToWorld(Pos.X, Pos.Y, Pos.Z));
		if (!Actor)
		{
			return;
		}
		Actors.Add(Pos, Actor);
	}
	if (Actor->GetEntity() != Entity->Spawner.Entity)
	{
		Actor->SetCreature(Entity->Spawner.Entity, Class, Type->Width, Type->Height, VoxelConstants::BlockSize);
	}
}

void FSpawnerRenderer::Animate(float Partial)
{
	// SpawnerRenderState.spin = lerp(partial, oSpin, spin) * 10
	for (const TPair<FIntVector, TObjectPtr<ASpawnerDisplayActor>>& Pair : Actors)
	{
		const FSpawnerBlockEntity* Entity = FindEntity<FSpawnerBlockEntity>(Pair.Key);
		if (Entity && IsValid(Pair.Value))
		{
			Pair.Value->SetSpinDegrees((float)(FMath::Lerp(Entity->Spawner.OSpin, Entity->Spawner.Spin, (double)Partial) * 10.0));
		}
	}
}

// === SKRINJA ===

ABlockPartActor* FChestRenderer::GetActor(const FIntVector& Pos) const
{
	const TWeakObjectPtr<ABlockPartActor>* Actor = Actors.Find(Pos);
	return Actor ? Actor->Get() : nullptr;
}

void FChestRenderer::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObjects(Meshes);
}

void FChestRenderer::Refresh(const FIntVector& Pos)
{
	const UBlockRegistry* Registry = World.GetRegistry();
	const FChestBlockEntity* Chest = FindEntity<FChestBlockEntity>(Pos);
	const EBlockType Type = World.GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && Chest && Chest->Type == Type && HasVisuals(Pos) ? Registry->GetBlockDefinition(Type) : nullptr;
	const uint16 State = World.GetBlockStateAt(Pos);
	TWeakObjectPtr<ABlockPartActor>* Existing = Actors.Find(Pos);
	// Podignut poklopac (stanje lid=open) crta zaseban mesh, a instanca bloka tada ima samo donji dio
	if (!Def || !Def->HasProperty(BSP::ChestLid) || Def->GetValue(State, BSP::ChestLid) != EChestLid::Open)
	{
		if (Existing && Existing->IsValid())
		{
			(*Existing)->Destroy();
		}
		Actors.Remove(Pos);
		return;
	}

	// Mesh poklopca po vrsti skrinje (jednostruka, lijeva, desna), u prostoru sarke
	const FString Kind = BSP::GetValueName(BSP::ChestType, Def->GetValue(State, BSP::ChestType));
	const FName MeshKey(*FString::Printf(TEXT("%s_%s"), *StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type), *Kind));
	UStaticMesh* Mesh = Meshes.FindRef(MeshKey);
	const int32* ModelIndex = Def->ModelIndexByName.Find(Kind + TEXT("_lid"));
	const FBlockAssets* Assets = FindAssets(Type);
	if (!Mesh && ModelIndex && Def->Models.IsValidIndex(*ModelIndex) && Assets)
	{
		Mesh = BuildPartMesh(&World, FString::Printf(TEXT("SM_ChestLid_%s"), *MeshKey.ToString()), *Def->Models[*ModelIndex],
			Def->ChestLidPivot, Assets->Material);
		Meshes.Add(MeshKey, Mesh);
	}
	ABlockPartActor* Actor = Existing ? Existing->Get() : nullptr;
	if (!Actor)
	{
		Actor = SpawnDisplayActor<ABlockPartActor>(World.GetWorld(), World.GridToWorld(Pos.X, Pos.Y, Pos.Z));
		Actors.Add(Pos, Actor);
	}
	if (Actor && Actor->GetPartComponent()->GetStaticMesh() != Mesh)
	{
		Actor->SetPartMesh(Mesh);
	}
}

void FChestRenderer::Animate(float Partial)
{
	const UBlockRegistry* Registry = World.GetRegistry();
	if (!Registry || Actors.Num() == 0)
	{
		return;
	}
	const auto LerpOpenness = [this, Partial](const FIntVector& At)
	{
		const FChestBlockEntity* Chest = FindEntity<FChestBlockEntity>(At);
		return Chest ? FMath::Lerp(Chest->PrevOpenness, Chest->Openness, Partial) : 0.f;
	};
	for (const TPair<FIntVector, TWeakObjectPtr<ABlockPartActor>>& Pair : Actors)
	{
		ABlockPartActor* Actor = Pair.Value.Get();
		const EBlockType Type = World.GetBlockTypeAt(Pair.Key);
		const FBlockDefinition* Def = Actor ? Registry->GetBlockDefinition(Type) : nullptr;
		if (!Def || Def->Behavior != EBlockBehavior::Chest)
		{
			continue;
		}
		const uint16 State = World.GetBlockStateAt(Pair.Key);
		// ChestBlock.opennessCombiner: dvostruka skrinja uzima vecu otvorenost polovica
		float Open = LerpOpenness(Pair.Key);
		if (Def->GetValue(State, BSP::ChestType) != EChestType::Single)
		{
			Open = FMath::Max(Open, LerpOpenness(Pair.Key + FChestBlock::GetConnectedDirection(*Def, State)));
		}
		// ChestRenderer.submit: 1 - (1 - o)^3; ChestModel.setupAnim: poklopac i brava xRot = -o * pi/2
		Open = 1.f - (1.f - Open) * (1.f - Open) * (1.f - Open);
		const float Angle = -Open * UE_HALF_PI;
		const float C = FMath::Cos(Angle);
		const float S = FMath::Sin(Angle);
		// Zakret oko Minecraftove osi x (istok) u nasim osima, gdje je Minecraftov y nas Z, a z nas Y:
		// Y' = cY + sZ, Z' = -sY + cZ
		const FQuat LidRotation(FMatrix(FVector(1., 0., 0.), FVector(0., C, -S), FVector(0., S, C), FVector::ZeroVector));
		const FTransform Instance = GetInstanceTransform(Pair.Key, Type, State);
		const FVector Pivot = BlockModel::McToLocal(Def->ChestLidPivot, VoxelConstants::BlockSize);
		Actor->SetActorLocationAndRotation(Instance.GetLocation() + Instance.GetRotation().RotateVector(Pivot),
			Instance.GetRotation() * LidRotation);
	}
}

// === ZVONO ===

ABlockPartActor* FBellRenderer::GetActor(const FIntVector& Pos) const
{
	const TWeakObjectPtr<ABlockPartActor>* Actor = Actors.Find(Pos);
	return Actor ? Actor->Get() : nullptr;
}

void FBellRenderer::AddReferencedObjects(FReferenceCollector& Collector)
{
	Collector.AddReferencedObjects(Meshes);
}

void FBellRenderer::Refresh(const FIntVector& Pos)
{
	const UBlockRegistry* Registry = World.GetRegistry();
	const FBellBlockEntity* Bell = FindEntity<FBellBlockEntity>(Pos);
	const EBlockType Type = World.GetBlockTypeAt(Pos);
	const FBlockDefinition* Def = Registry && Bell && Bell->bShaking && Bell->Type == Type && HasVisuals(Pos)
		? Registry->GetBlockDefinition(Type) : nullptr;
	TWeakObjectPtr<ABlockPartActor>* Existing = Actors.Find(Pos);
	if (!Def)
	{
		if (Existing && Existing->IsValid())
		{
			(*Existing)->Destroy();
		}
		Actors.Remove(Pos);
		return;
	}
	// Okvir bez tijela; tijelo je zaseban mesh u prostoru tocke ljuljanja
	UStaticMesh* Mesh = Meshes.FindRef(Type);
	const int32* ModelIndex = Def->ModelIndexByName.Find(TEXT("body"));
	const FBlockAssets* Assets = FindAssets(Type);
	if (!Mesh && ModelIndex && Def->Models.IsValidIndex(*ModelIndex) && Assets)
	{
		Mesh = BuildPartMesh(&World, FString::Printf(TEXT("SM_BellBody_%s"), *StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type)),
			*Def->Models[*ModelIndex], Def->BellPivot, Assets->Material);
		Meshes.Add(Type, Mesh);
	}
	ABlockPartActor* Actor = Existing ? Existing->Get() : nullptr;
	if (!Actor)
	{
		const FVector Pivot = World.GridToWorld(Pos.X, Pos.Y, Pos.Z) + BlockModel::McToLocal(Def->BellPivot, VoxelConstants::BlockSize);
		Actor = SpawnDisplayActor<ABlockPartActor>(World.GetWorld(), Pivot);
		Actors.Add(Pos, Actor);
	}
	if (Actor && Actor->GetPartComponent()->GetStaticMesh() != Mesh)
	{
		Actor->SetPartMesh(Mesh);
	}
}

void FBellRenderer::Animate(float Partial)
{
	const UBlockRegistry* Registry = World.GetRegistry();
	if (!Registry || Actors.Num() == 0)
	{
		return;
	}
	for (const TPair<FIntVector, TWeakObjectPtr<ABlockPartActor>>& Pair : Actors)
	{
		ABlockPartActor* Actor = Pair.Value.Get();
		const FBellBlockEntity* Bell = FindEntity<FBellBlockEntity>(Pair.Key);
		const FBlockDefinition* Def = Actor && Bell ? Registry->GetBlockDefinition(Bell->Type) : nullptr;
		if (!Def)
		{
			continue;
		}
		// BellRenderer.extractRenderState: ticks + partialTick; tijelo se ne okrece po smjeru zvona
		const FVector Pivot = World.GridToWorld(Pair.Key.X, Pair.Key.Y, Pair.Key.Z) + BlockModel::McToLocal(Def->BellPivot, VoxelConstants::BlockSize);
		Actor->SetActorLocationAndRotation(Pivot, BellBodyRotation(Bell->ClickDirection, (float)Bell->Ticks + Partial));
	}
}

// === UKRASNA POSUDA ===

void FDecoratedPotRenderer::Refresh(const FIntVector& Pos)
{
	const FDecoratedPotBlockEntity* Pot = FindEntity<FDecoratedPotBlockEntity>(Pos);
	if (Pot && Pot->WobbleStyle >= 0)
	{
		Wobbling.Add(Pos);
	}
}

void FDecoratedPotRenderer::Animate(float Partial)
{
	const UBlockRegistry* Registry = World.GetRegistry();
	if (Wobbling.Num() == 0)
	{
		return;
	}
	using FPot = FDecoratedPotBlockEntity;
	for (auto It = Wobbling.CreateIterator(); It; ++It)
	{
		const FIntVector Pos = *It;
		const EBlockType Type = World.GetBlockTypeAt(Pos);
		const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
		FPot* Entity = Def && Def->Behavior == EBlockBehavior::DecoratedPot ? FindEntity<FPot>(Pos) : nullptr;
		if (!Entity || Entity->Type != Type || Entity->WobbleStyle < 0)
		{
			It.RemoveCurrent();
			continue;
		}
		const FTransform Base = GetInstanceTransform(Pos, Type, World.GetBlockStateAt(Pos));
		// DecoratedPotRenderer.extractRenderState: (gameTime - pocetak + partial) / trajanje
		const float Progress = ((float)(World.GetGameTime() - Entity->WobbleStartTick) + Partial) / (float)FPot::WobbleDurations[Entity->WobbleStyle];
		if (Progress < 0.f || Progress > 1.f)
		{
			Entity->WobbleStyle = -1;
			SetVisualTransform(Pos, Base);
			It.RemoveCurrent();
			continue;
		}
		// DecoratedPotRenderer.submit: zakret oko donje sredine posude (0.5, 0, 0.5) u prostoru modela
		FQuat Wobble = FQuat::Identity;
		if (Entity->WobbleStyle == FPot::WobblePositive)
		{
			const float F = Progress * UE_TWO_PI;
			const float XRot = -1.5f * (FMath::Cos(F) + 0.5f) * FMath::Sin(F / 2.f);
			const float ZRot = FMath::Sin(F);
			Wobble = McQuat(0, XRot * 0.015625f) * McQuat(2, ZRot * 0.015625f);
		}
		else
		{
			const float YRot = FMath::Sin(-Progress * 3.f * UE_PI) * 0.125f;
			Wobble = McQuat(1, YRot * (1.f - Progress));
		}
		const FVector Pivot(0., 0., -VoxelConstants::BlockSize * 0.5f);
		FTransform Result = Base;
		Result.SetRotation(Base.GetRotation() * Wobble);
		Result.SetLocation(Base.GetLocation() + Base.GetRotation().RotateVector(Pivot - Wobble.RotateVector(Pivot)));
		SetVisualTransform(Pos, Result);
	}
}

// === DISPECER ===

UBlockEntityRenderDispatcher::UBlockEntityRenderDispatcher()
{
	PrimaryComponentTick.bCanEverTick = false;
	bWantsInitializeComponent = true;
}

void UBlockEntityRenderDispatcher::InitializeComponent()
{
	Super::InitializeComponent();
	AVoxelWorld& World = *CastChecked<AVoxelWorld>(GetOwner());
	Signs = MakeUnique<FSignRenderer>(World);
	Shelves = MakeUnique<FShelfRenderer>(World);
	Spawners = MakeUnique<FSpawnerRenderer>(World);
	Chests = MakeUnique<FChestRenderer>(World);
	Bells = MakeUnique<FBellRenderer>(World);
	Pots = MakeUnique<FDecoratedPotRenderer>(World);
	Renderers = { Signs.Get(), Shelves.Get(), Spawners.Get(), Chests.Get(), Bells.Get(), Pots.Get() };
}

void UBlockEntityRenderDispatcher::AddReferencedObjects(UObject* InThis, FReferenceCollector& Collector)
{
	Super::AddReferencedObjects(InThis, Collector);
	for (FBlockEntityRenderer* Renderer : CastChecked<UBlockEntityRenderDispatcher>(InThis)->Renderers)
	{
		Renderer->AddReferencedObjects(Collector);
	}
}

void UBlockEntityRenderDispatcher::Update(float Partial)
{
	if (Dirty.Num() > 0)
	{
		const TArray<FIntVector> Cells = Dirty.Array();
		Dirty.Reset();
		for (const FIntVector& Pos : Cells)
		{
			for (FBlockEntityRenderer* Renderer : Renderers)
			{
				Renderer->Refresh(Pos);
			}
		}
	}
	Animate(Partial);
}

void UBlockEntityRenderDispatcher::Animate(float Partial)
{
	for (FBlockEntityRenderer* Renderer : Renderers)
	{
		Renderer->Animate(Partial);
	}
}
