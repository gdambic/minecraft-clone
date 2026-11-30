#include "BlockModel.h"
#include "Dom/JsonObject.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInterface.h"
#include "MeshDescription.h"
#include "StaticMeshAttributes.h"
#include "PhysicsEngine/BodySetup.h"

namespace
{
	const TCHAR* GFaceNames[6] = { TEXT("down"), TEXT("up"), TEXT("north"), TEXT("south"), TEXT("west"), TEXT("east") };

	bool ReadVector(const TSharedPtr<FJsonObject>& Json, const TCHAR* Field, FVector3f& Out)
	{
		const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
		if (!Json->TryGetArrayField(Field, Values) || Values->Num() != 3)
		{
			return false;
		}
		Out = FVector3f((float)(*Values)[0]->AsNumber(), (float)(*Values)[1]->AsNumber(), (float)(*Values)[2]->AsNumber());
		return true;
	}

	/**
	 * Rotacija tocke oko osi kroz Origin, desno pravilo u Minecraftovim osima. bRescale: prije zakreta
	 * rastegni okomito na os za 1 / max(|cos|, |sin|) (BlockElementRotation.computeRescale, Matrix4f.scale
	 * poslije rotacije u matrici, dakle na tocku prije nje).
	 */
	FVector3f RotateMc(const FVector3f& Point, const FVector3f& Origin, int32 Axis, float AngleDeg, bool bRescale = false)
	{
		const float Rad = FMath::DegreesToRadians(AngleDeg);
		const float C = FMath::Cos(Rad);
		const float S = FMath::Sin(Rad);
		FVector3f P = Point - Origin;
		if (bRescale)
		{
			const float Scale = 1.f / FMath::Max(FMath::Abs(C), FMath::Abs(S));
			for (int32 Index = 0; Index < 3; Index++)
			{
				P[Index] *= Index == Axis ? 1.f : Scale;
			}
		}
		FVector3f R = P;
		switch (Axis)
		{
		case 0: R = FVector3f(P.X, P.Y * C - P.Z * S, P.Y * S + P.Z * C); break;
		case 1: R = FVector3f(P.X * C + P.Z * S, P.Y, -P.X * S + P.Z * C); break;
		default: R = FVector3f(P.X * C - P.Y * S, P.X * S + P.Y * C, P.Z); break;
		}
		return R + Origin;
	}

	/** Minecraftov vektor smjera -> nas (bez pomaka i mjerila). */
	FVector3f McDirToLocal(const FVector3f& Dir)
	{
		return FVector3f(Dir.X, Dir.Z, Dir.Y);
	}
}

bool BlockModel::Parse(const TSharedPtr<FJsonObject>& Json, FBlockModel& OutModel, FString& OutError)
{
	const TArray<TSharedPtr<FJsonValue>>* Elements = nullptr;
	const TArray<TSharedPtr<FJsonValue>>* Quads = nullptr;
	const bool bHasElements = Json.IsValid() && Json->TryGetArrayField(TEXT("elements"), Elements) && Elements->Num() > 0;
	const bool bHasQuads = Json.IsValid() && Json->TryGetArrayField(TEXT("quads"), Quads) && Quads->Num() > 0;
	if (!bHasElements && !bHasQuads)
	{
		OutError = TEXT("model nema 'elements' ni 'quads'");
		return false;
	}

	// "quads": [ { "normal": [x, y, z], "vertices": [[x, y, z, u, v] x 4] } ] - znak (build_block_data.sign_models)
	for (int32 Index = 0; bHasQuads && Index < Quads->Num(); Index++)
	{
		const TSharedPtr<FJsonObject>* QuadJson = nullptr;
		const TArray<TSharedPtr<FJsonValue>>* Vertices = nullptr;
		FBlockModelQuad Quad;
		if (!(*Quads)[Index].IsValid() || !(*Quads)[Index]->TryGetObject(QuadJson)
			|| !ReadVector(*QuadJson, TEXT("normal"), Quad.Normal)
			|| !(*QuadJson)->TryGetArrayField(TEXT("vertices"), Vertices) || Vertices->Num() != 4)
		{
			OutError = TEXT("cetverokut modela treba 'normal' i cetiri vrha");
			return false;
		}
		for (int32 Corner = 0; Corner < 4; Corner++)
		{
			const TArray<TSharedPtr<FJsonValue>>& V = (*Vertices)[Corner]->AsArray();
			if (V.Num() != 5)
			{
				OutError = TEXT("vrh cetverokuta treba [x, y, z, u, v]");
				return false;
			}
			Quad.Positions[Corner] = FVector3f((float)V[0]->AsNumber(), (float)V[1]->AsNumber(), (float)V[2]->AsNumber());
			Quad.UVs[Corner] = FVector2f((float)V[3]->AsNumber(), (float)V[4]->AsNumber());
		}
		OutModel.Quads.Add(Quad);
	}

	double TextureSize = 16.0;
	const TArray<TSharedPtr<FJsonValue>>* TextureSizes = nullptr;
	if (Json->TryGetArrayField(TEXT("textureSize"), TextureSizes))
	{
		if (TextureSizes->Num() != 2 || (*TextureSizes)[0]->AsNumber() <= 0.0 || (*TextureSizes)[1]->AsNumber() <= 0.0)
		{
			OutError = TEXT("'textureSize' treba pozitivan broj ili [sirina, visina]");
			return false;
		}
		OutModel.TextureSize = FVector2f((float)(*TextureSizes)[0]->AsNumber(), (float)(*TextureSizes)[1]->AsNumber());
	}
	else if (Json->TryGetNumberField(TEXT("textureSize"), TextureSize) && TextureSize > 0.0)
	{
		OutModel.TextureSize = FVector2f((float)TextureSize, (float)TextureSize);
	}

	const TArray<TSharedPtr<FJsonValue>>* Shape = nullptr;
	if (Json->TryGetArrayField(TEXT("shape"), Shape))
	{
		if (Shape->Num() != 6)
		{
			OutError = TEXT("'shape' modela treba 6 brojeva");
			return false;
		}
		const FVector A = McToLocal(FVector3f((float)(*Shape)[0]->AsNumber(), (float)(*Shape)[1]->AsNumber(), (float)(*Shape)[2]->AsNumber()), 1.f);
		const FVector B = McToLocal(FVector3f((float)(*Shape)[3]->AsNumber(), (float)(*Shape)[4]->AsNumber(), (float)(*Shape)[5]->AsNumber()), 1.f);
		OutModel.Shape = FBox(A.ComponentMin(B), A.ComponentMax(B));
		OutModel.bHasShape = true;
	}

	for (const TSharedPtr<FJsonValue>& Value : bHasElements ? *Elements : TArray<TSharedPtr<FJsonValue>>())
	{
		const TSharedPtr<FJsonObject>* ElementJson = nullptr;
		FBlockModelElement Element;
		if (!Value.IsValid() || !Value->TryGetObject(ElementJson)
			|| !ReadVector(*ElementJson, TEXT("from"), Element.From) || !ReadVector(*ElementJson, TEXT("to"), Element.To))
		{
			OutError = TEXT("element modela nema 'from'/'to' s tri broja");
			return false;
		}

		const TSharedPtr<FJsonObject>* RotationJson = nullptr;
		if ((*ElementJson)->TryGetObjectField(TEXT("rotation"), RotationJson))
		{
			FString Axis;
			double Angle = 0.0;
			if (!ReadVector(*RotationJson, TEXT("origin"), Element.RotationOrigin)
				|| !(*RotationJson)->TryGetStringField(TEXT("axis"), Axis)
				|| !(*RotationJson)->TryGetNumberField(TEXT("angle"), Angle))
			{
				OutError = TEXT("'rotation' treba 'origin', 'axis' i 'angle'");
				return false;
			}
			Element.bHasRotation = true;
			Element.RotationAxis = Axis == TEXT("x") ? 0 : Axis == TEXT("y") ? 1 : 2;
			Element.RotationAngle = (float)Angle;
			(*RotationJson)->TryGetBoolField(TEXT("rescale"), Element.bRescale);
		}
		(*ElementJson)->TryGetNumberField(TEXT("lightEmission"), Element.LightEmission);

		const TSharedPtr<FJsonObject>* FacesJson = nullptr;
		if ((*ElementJson)->TryGetObjectField(TEXT("faces"), FacesJson))
		{
			for (int32 Face = 0; Face < 6; Face++)
			{
				const TSharedPtr<FJsonObject>* FaceJson = nullptr;
				if (!(*FacesJson)->TryGetObjectField(GFaceNames[Face], FaceJson))
				{
					continue;
				}
				Element.Faces[Face].bPresent = true;
				const TArray<TSharedPtr<FJsonValue>>* UV = nullptr;
				if ((*FaceJson)->TryGetArrayField(TEXT("uv"), UV) && UV->Num() == 4)
				{
					Element.Faces[Face].UV = FVector4f((float)(*UV)[0]->AsNumber(), (float)(*UV)[1]->AsNumber(),
						(float)(*UV)[2]->AsNumber(), (float)(*UV)[3]->AsNumber());
				}
				double FaceRotation = 0.0;
				if ((*FaceJson)->TryGetNumberField(TEXT("rotation"), FaceRotation))
				{
					Element.Faces[Face].RotationShift = (((int32)FaceRotation / 90) % 4 + 4) % 4;
				}
				(*FaceJson)->TryGetBoolField(TEXT("tint"), Element.Faces[Face].bTint);
			}
		}
		OutModel.Elements.Add(Element);
	}
	return true;
}

void BlockModel::AppendRotated(FBlockModel& Target, const FBlockModel& Part, const FQuat& Rotation, bool bUvLock)
{
	if (Target.Elements.Num() == 0)
	{
		Target.TextureSize = Part.TextureSize;
	}

	// Smjer lica u nasim osima, redom down, up, north, south, west, east
	static const FVector FaceNormals[6] = {
		FVector(0, 0, -1), FVector(0, 0, 1), FVector(0, -1, 0), FVector(0, 1, 0), FVector(-1, 0, 0), FVector(1, 0, 0)
	};
	// Minecraftove koordinate (0..16) u nase oko sredista celije i natrag
	const auto ToLocal = [](const FVector3f& Mc) { return FVector(Mc.X - 8.f, Mc.Z - 8.f, Mc.Y - 8.f); };
	const auto ToMc = [](const FVector& Local) { return FVector3f(Local.X + 8.f, Local.Z + 8.f, Local.Y + 8.f); };

	for (FBlockModelElement Element : Part.Elements)
	{
		if (bUvLock)
		{
			// Element nakon zakreta, kao kutija u Minecraftovim koordinatama
			const FVector A = Rotation.RotateVector(ToLocal(Element.From));
			const FVector B = Rotation.RotateVector(ToLocal(Element.To));
			const FVector3f From = ToMc(A.ComponentMin(B));
			const FVector3f To = ToMc(A.ComponentMax(B));
			for (int32 Face = 0; Face < 6; Face++)
			{
				FBlockModelFace& Data = Element.Faces[Face];
				if (!Data.bPresent)
				{
					continue;
				}
				const FVector World = Rotation.RotateVector(FaceNormals[Face]);
				int32 WorldFace = 0;
				for (int32 Candidate = 1; Candidate < 6; Candidate++)
				{
					if ((FaceNormals[Candidate] | World) > (FaceNormals[WorldFace] | World))
					{
						WorldFace = Candidate;
					}
				}
				// FaceBakery.defaultFaceUV za lice na kojem je sada, pomaknut na isto mjesto u slozenoj teksturi
				const float Slot = FMath::FloorToFloat(FMath::Min(Data.UV.X, Data.UV.Z) / 16.f) * 16.f;
				FVector4f UV;
				switch (WorldFace)
				{
				case 0: UV = FVector4f(From.X, 16.f - To.Z, To.X, 16.f - From.Z); break;
				case 1: UV = FVector4f(From.X, From.Z, To.X, To.Z); break;
				case 2: UV = FVector4f(16.f - To.X, 16.f - To.Y, 16.f - From.X, 16.f - From.Y); break;
				case 3: UV = FVector4f(From.X, 16.f - To.Y, To.X, 16.f - From.Y); break;
				case 4: UV = FVector4f(From.Z, 16.f - To.Y, To.Z, 16.f - From.Y); break;
				default: UV = FVector4f(16.f - To.Z, 16.f - To.Y, 16.f - From.Z, 16.f - From.Y); break;
				}
				Data.UV = FVector4f(UV.X + Slot, UV.Y, UV.Z + Slot, UV.W);
				Data.RotationShift = 0;
			}
		}
		Element.PartRotation = FQuat4f(Rotation) * Element.PartRotation;
		Target.Elements.Add(Element);
	}
	for (FBlockModelQuad Quad : Part.Quads)
	{
		Quad.PartRotation = FQuat4f(Rotation) * Quad.PartRotation;
		Target.Quads.Add(Quad);
	}
}

TArray<FBox> BlockModel::GetElementBoxes(const FBlockModel& Model, float BlockSize)
{
	TArray<FBox> Boxes;
	for (const FBlockModelElement& Element : Model.Elements)
	{
		const FVector A = FQuat(Element.PartRotation).RotateVector(McToLocal(Element.From, BlockSize));
		const FVector B = FQuat(Element.PartRotation).RotateVector(McToLocal(Element.To, BlockSize));
		Boxes.Add(FBox(A.ComponentMin(B), A.ComponentMax(B)));
	}
	return Boxes;
}

FBox BlockModel::GetBounds(const FBlockModel& Model, float BlockSize)
{
	FBox Bounds(ForceInit);
	for (const FBlockModelElement& Element : Model.Elements)
	{
		for (int32 Corner = 0; Corner < 8; Corner++)
		{
			FVector3f Point((Corner & 1) ? Element.To.X : Element.From.X, (Corner & 2) ? Element.To.Y : Element.From.Y,
				(Corner & 4) ? Element.To.Z : Element.From.Z);
			if (Element.bHasRotation)
			{
				Point = RotateMc(Point, Element.RotationOrigin, Element.RotationAxis, Element.RotationAngle, Element.bRescale);
			}
			Bounds += FVector(Element.PartRotation.RotateVector(FVector3f(McToLocal(Point, BlockSize))));
		}
	}
	for (const FBlockModelQuad& Quad : Model.Quads)
	{
		for (const FVector3f& Point : Quad.Positions)
		{
			Bounds += FVector(Quad.PartRotation.RotateVector(FVector3f(McToLocal(Point, BlockSize))));
		}
	}
	return Bounds;
}

FVector BlockModel::McToLocal(const FVector3f& McPoint, float BlockSize)
{
	const float Scale = BlockSize / 16.f;
	return FVector((McPoint.X - 8.f) * Scale, (McPoint.Z - 8.f) * Scale, (McPoint.Y - 8.f) * Scale);
}

UStaticMesh* BlockModel::BuildStaticMesh(UObject* Outer, FName Name, const FBlockModel& Model,
	UMaterialInterface* Material, const FBox& CollisionBox, float BlockSize, const TArray<FBox>* CollisionBoxes)
{
	FMeshDescription MeshDescription;
	FStaticMeshAttributes Attributes(MeshDescription);
	Attributes.Register();

	TVertexAttributesRef<FVector3f> Positions = Attributes.GetVertexPositions();
	TVertexInstanceAttributesRef<FVector3f> Normals = Attributes.GetVertexInstanceNormals();
	TVertexInstanceAttributesRef<FVector3f> Tangents = Attributes.GetVertexInstanceTangents();
	TVertexInstanceAttributesRef<float> BinormalSigns = Attributes.GetVertexInstanceBinormalSigns();
	TVertexInstanceAttributesRef<FVector2f> UVs = Attributes.GetVertexInstanceUVs();
	TVertexInstanceAttributesRef<FVector4f> Colors = Attributes.GetVertexInstanceColors();

	// Drugi UV kanal: U = ploha s tintindex, V = svjetlina elementa s light_emission (Minecraftov
	// lightmap 1.5 * l / (4 - 3l), kao LightLevelToBrightness); materijal modela ih cita
	UVs.SetNumChannels(2);

	const FName SlotName(TEXT("Block"));
	const FPolygonGroupID Group = MeshDescription.CreatePolygonGroup();
	Attributes.GetPolygonGroupMaterialSlotNames()[Group] = SlotName;

	for (const FBlockModelElement& Element : Model.Elements)
	{
		const FVector3f A = Element.From;
		const FVector3f B = Element.To;

		// Cetiri kuta svake stranice gledane izvana: gore-lijevo, gore-desno,
		// dolje-desno, dolje-lijevo (Minecraftove osi), i njezina normala
		struct FFaceCorners
		{
			FVector3f Corners[4];
			FVector3f Normal;
		};
		const FFaceCorners FaceCorners[6] = {
			{ { FVector3f(A.X, A.Y, B.Z), FVector3f(B.X, A.Y, B.Z), FVector3f(B.X, A.Y, A.Z), FVector3f(A.X, A.Y, A.Z) }, FVector3f(0, -1, 0) },
			{ { FVector3f(A.X, B.Y, A.Z), FVector3f(B.X, B.Y, A.Z), FVector3f(B.X, B.Y, B.Z), FVector3f(A.X, B.Y, B.Z) }, FVector3f(0, 1, 0) },
			{ { FVector3f(B.X, B.Y, A.Z), FVector3f(A.X, B.Y, A.Z), FVector3f(A.X, A.Y, A.Z), FVector3f(B.X, A.Y, A.Z) }, FVector3f(0, 0, -1) },
			{ { FVector3f(A.X, B.Y, B.Z), FVector3f(B.X, B.Y, B.Z), FVector3f(B.X, A.Y, B.Z), FVector3f(A.X, A.Y, B.Z) }, FVector3f(0, 0, 1) },
			{ { FVector3f(A.X, B.Y, A.Z), FVector3f(A.X, B.Y, B.Z), FVector3f(A.X, A.Y, B.Z), FVector3f(A.X, A.Y, A.Z) }, FVector3f(-1, 0, 0) },
			{ { FVector3f(B.X, B.Y, B.Z), FVector3f(B.X, B.Y, A.Z), FVector3f(B.X, A.Y, A.Z), FVector3f(B.X, A.Y, B.Z) }, FVector3f(1, 0, 0) },
		};

		for (int32 Face = 0; Face < 6; Face++)
		{
			if (!Element.Faces[Face].bPresent)
			{
				continue;
			}

			// BlockElementFace.getU/getV: kut c ima U = c < 2 ? u1 : u2 i V = (c == 0 || c == 3) ? v1 : v2,
			// a vrh i dobiva kut (i + zakret) % 4. Nasi kutovi redom su Minecraftovi vrhovi 0, 3, 2, 1.
			const FVector4f& UV = Element.Faces[Face].UV;
			const auto McCorner = [&UV](int32 C)
			{
				return FVector2f(C < 2 ? UV.X : UV.Z, (C == 0 || C == 3) ? UV.Y : UV.W);
			};
			static const int32 McVertex[4] = { 0, 3, 2, 1 };
			const int32 Shift = Element.Faces[Face].RotationShift;
			const FVector2f CornerUVs[4] = {
				McCorner((McVertex[0] + Shift) % 4), McCorner((McVertex[1] + Shift) % 4),
				McCorner((McVertex[2] + Shift) % 4), McCorner((McVertex[3] + Shift) % 4)
			};

			// Ravan element (biljka, block/cross) ima obje suprotne stranice u istoj ravnini. Minecraft
			// svaku crta samo s njezine strane; materijal modela je dvostran, pa bi se dvije stranice na
			// istoj dubini borile oko piksela. Svaka se pomakne za djelic piksela prema van: s bilo koje
			// strane blize je ona koja gleda prema promatracu.
			const int32 Axis = Face / 2 == 0 ? 1 : Face / 2 == 1 ? 2 : 0;
			const bool bFlat = A[Axis] == B[Axis] && Element.Faces[Face ^ 1].bPresent;
			const FVector3f Push = bFlat ? FaceCorners[Face].Normal * 0.02f : FVector3f::ZeroVector;

			FVector3f LocalCorners[4];
			FVertexInstanceID Instances[4];
			for (int32 Corner = 0; Corner < 4; Corner++)
			{
				FVector3f Point = FaceCorners[Face].Corners[Corner] + Push;
				if (Element.bHasRotation)
				{
					Point = RotateMc(Point, Element.RotationOrigin, Element.RotationAxis, Element.RotationAngle, Element.bRescale);
				}
				LocalCorners[Corner] = Element.PartRotation.RotateVector(FVector3f(McToLocal(Point, BlockSize)));
			}

			const float Emission = Element.LightEmission / 15.f;
			const FVector2f FaceData(Element.Faces[Face].bTint ? 1.f : 0.f, 1.5f * Emission / (4.f - 3.f * Emission));

			FVector3f Normal = FaceCorners[Face].Normal;
			if (Element.bHasRotation)
			{
				Normal = RotateMc(Normal, FVector3f::ZeroVector, Element.RotationAxis, Element.RotationAngle);
			}
			Normal = Element.PartRotation.RotateVector(McDirToLocal(Normal)).GetSafeNormal();
			const FVector3f Tangent = (LocalCorners[1] - LocalCorners[0]).GetSafeNormal();

			for (int32 Corner = 0; Corner < 4; Corner++)
			{
				const FVertexID Vertex = MeshDescription.CreateVertex();
				Positions[Vertex] = LocalCorners[Corner];
				Instances[Corner] = MeshDescription.CreateVertexInstance(Vertex);
				Normals[Instances[Corner]] = Normal;
				Tangents[Instances[Corner]] = Tangent;
				BinormalSigns[Instances[Corner]] = 1.f;
				Colors[Instances[Corner]] = FVector4f(1.f, 1.f, 1.f, 1.f);
				UVs.Set(Instances[Corner], 0, CornerUVs[Corner] / Model.TextureSize);
				UVs.Set(Instances[Corner], 1, FaceData);
			}

			// Prednja strana je ona s koje su vrhovi suprotno od kazaljke
			MeshDescription.CreateTriangle(Group, { Instances[0], Instances[3], Instances[2] });
			MeshDescription.CreateTriangle(Group, { Instances[0], Instances[2], Instances[1] });
		}
	}

	for (const FBlockModelQuad& Quad : Model.Quads)
	{
		FVector3f LocalCorners[4];
		for (int32 Corner = 0; Corner < 4; Corner++)
		{
			LocalCorners[Corner] = Quad.PartRotation.RotateVector(FVector3f(McToLocal(Quad.Positions[Corner], BlockSize)));
		}
		const FVector3f Normal = Quad.PartRotation.RotateVector(McDirToLocal(Quad.Normal)).GetSafeNormal();
		const FVector3f Tangent = (LocalCorners[1] - LocalCorners[0]).GetSafeNormal();
		FVertexInstanceID Instances[4];
		for (int32 Corner = 0; Corner < 4; Corner++)
		{
			const FVertexID Vertex = MeshDescription.CreateVertex();
			Positions[Vertex] = LocalCorners[Corner];
			Instances[Corner] = MeshDescription.CreateVertexInstance(Vertex);
			Normals[Instances[Corner]] = Normal;
			Tangents[Instances[Corner]] = Tangent;
			BinormalSigns[Instances[Corner]] = 1.f;
			Colors[Instances[Corner]] = FVector4f(FLinearColor::FromSRGBColor(Quad.Color));
			UVs.Set(Instances[Corner], 0, Quad.UVs[Corner] / Model.TextureSize);
			UVs.Set(Instances[Corner], 1, FVector2f::ZeroVector);
		}
		// Pretvorba osi mijenja orijentaciju, pa se redoslijed vrhova bira po normali lica. Kao kod
		// elemenata gore, prednja strana trokuta a-b-c je ona kojoj je (b - a) x (c - a) suprotan normali
		const FVector3f Facing = (LocalCorners[1] - LocalCorners[0]) ^ (LocalCorners[2] - LocalCorners[0]);
		if ((Facing | Normal) <= 0.f)
		{
			MeshDescription.CreateTriangle(Group, { Instances[0], Instances[1], Instances[2] });
			MeshDescription.CreateTriangle(Group, { Instances[0], Instances[2], Instances[3] });
		}
		else
		{
			MeshDescription.CreateTriangle(Group, { Instances[0], Instances[2], Instances[1] });
			MeshDescription.CreateTriangle(Group, { Instances[0], Instances[3], Instances[2] });
		}
	}

	UStaticMesh* Mesh = NewObject<UStaticMesh>(Outer, MakeUniqueObjectName(Outer, UStaticMesh::StaticClass(), Name), RF_Transient);
	Mesh->GetStaticMaterials().Add(FStaticMaterial(Material, SlotName, SlotName));

	UStaticMesh::FBuildMeshDescriptionsParams Params;
	Params.bBuildSimpleCollision = false;
	Params.bFastBuild = true;
	Params.bAllowCpuAccess = true;
	Params.bMarkPackageDirty = false;
	Params.bCommitMeshDescription = false;
	TArray<const FMeshDescription*> Descriptions;
	Descriptions.Add(&MeshDescription);
	Mesh->BuildFromMeshDescriptions(Descriptions, Params);

	// Kolizija = obris za ciljanje, ne vizual: tanku baklju bi bilo tesko pogoditi
	if (!Mesh->GetBodySetup())
	{
		Mesh->CreateBodySetup();
	}
	if (UBodySetup* Body = Mesh->GetBodySetup())
	{
		Body->AggGeom.BoxElems.Reset();
		// Minecraftova kolizija stanja (stepenice, ograda 1.5 bloka) ili kutija oko modela; prolazno
		// stanje (otvorena vrata ograde) zadrzava kutiju za nisan, a prolaznost zadaje komponenta
		const TArray<FBox> Boxes = CollisionBoxes && CollisionBoxes->Num() > 0 ? *CollisionBoxes : TArray<FBox>{ CollisionBox };
		for (const FBox& Part : Boxes)
		{
			const FVector Size = Part.GetSize();
			FKBoxElem Box(Size.X, Size.Y, Size.Z);
			Box.Center = Part.GetCenter();
			Body->AggGeom.BoxElems.Add(Box);
		}
		Body->CollisionTraceFlag = CTF_UseSimpleAsComplex;
		Body->InvalidatePhysicsData();
		Body->CreatePhysicsMeshes();
	}
	return Mesh;
}
