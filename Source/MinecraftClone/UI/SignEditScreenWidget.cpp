#include "SignEditScreenWidget.h"
#include "BlockRegistry.h"
#include "Engine/Texture2D.h"
#include "HAL/PlatformApplicationMisc.h"
#include "Kismet/GameplayStatics.h"
#include "MinecraftFont.h"
#include "Rendering/DrawElements.h"
#include "Styling/AppStyle.h"
#include "VoxelWorld.h"
#include "GameClockSubsystem.h"
#include "MinecraftClone.h"

namespace
{
	const TCHAR* GFontAtlasPath = TEXT("/Game/UI/Signs/T_FontAtlas.T_FontAtlas");
	const TCHAR* GButtonPath = TEXT("/Game/UI/Signs/T_Button.T_Button");
	const TCHAR* GButtonHighlightedPath = TEXT("/Game/UI/Signs/T_ButtonHighlighted.T_ButtonHighlighted");

	/** Natpis gumba (en_us.json gui.done) */
	const TCHAR* GDoneLabel = TEXT("Done");

	/** SignEditScreen: model znaka crta se mjerilom 62.5 u pravokutniku (sredina - 48, 66) - (sredina + 48, 168) */
	constexpr float GSignModelScale = 62.500004f;

	/** ARGB.scaleRGB: svaki kanal pomnozen i odsjecen na cijeli broj */
	FColor ScaleRgb(const FColor& Color, float Scale)
	{
		return FColor((uint8)((float)Color.R * Scale), (uint8)((float)Color.G * Scale), (uint8)((float)Color.B * Scale), Color.A);
	}

	UTexture2D* LoadTexture(const FString& Path)
	{
		UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *Path);
		if (!Texture)
		{
			UE_LOG(LogVoxelUI, Error, TEXT("SignEditScreen: nema teksture %s - pokreni Tools > MinecraftClone > Import Block Textures"), *Path);
		}
		return Texture;
	}
}

bool USignEditScreenWidget::Initialize()
{
	const bool bResult = Super::Initialize();
	SetIsFocusable(true);
	return bResult;
}

void USignEditScreenWidget::NativeDestruct()
{
	if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(World.Get()))
	{
		Clock->Unregister(this);
	}
	Super::NativeDestruct();
}

void USignEditScreenWidget::Open(AVoxelWorld* InWorld, const FIntVector& InPos, bool bInFront)
{
	World = InWorld;
	Pos = InPos;
	bFront = bInFront;
	bCommitted = false;
	Frame = 0;
	// Screen.tick 20 puta u sekundi
	if (UGameClockSubsystem* Clock = UGameClockSubsystem::Get(InWorld))
	{
		Clock->Unregister(this);
		Clock->Register(EGameTickPhase::Client, this, [this]() { Frame++; });
	}

	const UBlockRegistry* Registry = UBlockRegistry::Get(InWorld);
	const EBlockType Type = InWorld ? InWorld->GetBlockTypeAt(InPos) : EBlockType::Air;
	const FBlockDefinition* Def = Registry ? Registry->GetBlockDefinition(Type) : nullptr;
	const FSignBlockEntity* Sign = InWorld ? InWorld->GetSignData(InPos) : nullptr;
	if (!Def || !Sign)
	{
		return;
	}

	const FSignText& Text = Sign->GetText(bFront);
	State.Begin(TArray<FString>(Text.Lines, FSignText::NumLines), Def->Sign.MaxWidth);
	// AbstractSignEditScreen.renderSignText: svijetleci tekst u svojoj boji, ostali getDarkColor
	TextColor = Text.GetRenderColor();
	LineHeight = Def->Sign.LineHeight;
	Title = Def->Sign.EditTitle;
	bHanging = !Def->Sign.GuiTexture.IsEmpty();
	bStanding = Def->Behavior == EBlockBehavior::StandingSign;
	// getSignYOffset i getSignTextScale: obicni znak 90 i 0.9765628, viseci 125 i 1
	SignY = bHanging ? 125.f : 90.f;
	TextScale = bHanging ? 1.f : 0.9765628f;

	FontAtlas = LoadTexture(GFontAtlasPath);
	ButtonTexture = LoadTexture(GButtonPath);
	ButtonHighlightedTexture = LoadTexture(GButtonHighlightedPath);
	const FString BlockName = StaticEnum<EBlockType>()->GetNameStringByValue((int64)Type);
	SignTexture = bHanging
		? LoadTexture(FString::Printf(TEXT("/Game/UI/Signs/%s.%s"), *Def->Sign.GuiTexture, *Def->Sign.GuiTexture))
		: LoadTexture(FString::Printf(TEXT("/Game/Blocks/Textures/T_%s.T_%s"), *BlockName, *BlockName));
}

void USignEditScreenWidget::Commit()
{
	if (!bCommitted && World.IsValid())
	{
		bCommitted = true;
		World->SetSignText(Pos, bFront, State.GetLines());
	}
}

int32 USignEditScreenWidget::ComputeGuiScale(const FVector2D& PixelSize)
{
	// Window.calculateScale(0, false): raste dok bi i sljedece mjerilo dalo barem 320 x 240
	int32 Scale = 1;
	while (Scale < PixelSize.X && Scale < PixelSize.Y && PixelSize.X / (Scale + 1) >= 320.0 && PixelSize.Y / (Scale + 1) >= 240.0)
	{
		Scale++;
	}
	return Scale;
}

FBox2D USignEditScreenWidget::GetDoneButtonRect(const FVector2D& GuiSize) const
{
	// AbstractSignEditScreen.init: Button.bounds(width / 2 - 100, height / 4 + 144, 200, 20)
	const double Left = FMath::FloorToDouble(GuiSize.X / 2.0) - 100.0;
	const double Top = FMath::FloorToDouble(GuiSize.Y / 4.0) + 144.0;
	return FBox2D(FVector2D(Left, Top), FVector2D(Left + 200.0, Top + 20.0));
}

void USignEditScreenWidget::NativeTick(const FGeometry& MyGeometry, float InDeltaTime)
{
	Super::NativeTick(MyGeometry, InDeltaTime);

	// AbstractSignEditScreen.tick: prozor se zatvori (i spremi) kad znaka vise nema
	if (!World.IsValid() || !World->GetSignData(Pos, false))
	{
		OnCloseRequested.ExecuteIfBound();
	}
}

int32 USignEditScreenWidget::NativePaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const FVector2D LocalSize = AllottedGeometry.GetLocalSize();
	const FVector2D PixelSize = LocalSize * AllottedGeometry.Scale;
	if (PixelSize.X < 1.0 || PixelSize.Y < 1.0)
	{
		return LayerId;
	}
	// Jedan GUI piksel u Slate jedinicama; velicina zaslona u GUI pikselima zaokruzena navise (Window.setGuiScale)
	const float Gui = (float)ComputeGuiScale(PixelSize) / AllottedGeometry.Scale;
	const FVector2D GuiSize(FMath::CeilToDouble(LocalSize.X / Gui), FMath::CeilToDouble(LocalSize.Y / Gui));
	const float CenterX = (float)FMath::FloorToDouble(GuiSize.X / 2.0);

	int32 Layer = LayerId;
	const FSlateBrush* White = FAppStyle::GetBrush(TEXT("WhiteBrush"));
	const auto Fill = [&](float X0, float Y0, float X1, float Y1, const FColor& Color)
	{
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(FVector2D(X1 - X0, Y1 - Y0) * Gui, FSlateLayoutTransform(FVector2D(X0, Y0) * Gui)),
			White, ESlateDrawEffect::None, FLinearColor(Color));
	};
	const auto Image = [&](UTexture2D* Texture, float X, float Y, float W, float H, const FBox2f& UV, const FColor& Tint)
	{
		if (!Texture)
		{
			return;
		}
		FSlateBrush Brush;
		Brush.SetResourceObject(Texture);
		Brush.ImageSize = FVector2D(W, H) * Gui;
		Brush.SetUVRegion(UV);
		FSlateDrawElement::MakeBox(OutDrawElements, Layer,
			AllottedGeometry.ToPaintGeometry(FVector2D(W, H) * Gui, FSlateLayoutTransform(FVector2D(X, Y) * Gui)),
			&Brush, ESlateDrawEffect::None, FLinearColor(Tint));
	};

	// Font.drawInBatch: slova od olovke (X, Y) u mjerilu Scale oko ishodista (OX, OY); sjena je
	// isti tekst pomaknut za 1 u boji * 0.25 (ARGB.scaleRGB)
	const FMinecraftFont& Font = FMinecraftFont::Get();
	const FVector2f Atlas = Font.GetAtlasSize();
	const auto DrawText = [&](const FString& Text, float X, float Y, const FColor& Color, bool bShadow, float OX = 0.f, float OY = 0.f, float Scale = 1.f)
	{
		const auto Pass = [&](float DX, float DY, const FColor& PassColor)
		{
			float Pen = X;
			for (const TCHAR Char : Text)
			{
				if (const FMinecraftGlyph* Glyph = Font.FindGlyph(Char))
				{
					const FBox2f UV(Glyph->UV / Atlas, (Glyph->UV + Glyph->CellSize) / Atlas);
					Image(FontAtlas, OX + (Pen + DX) * Scale, OY + (Y + DY + Glyph->Top) * Scale,
						Glyph->Right * Scale, (Glyph->Bottom - Glyph->Top) * Scale, UV, PassColor);
				}
				Pen += Font.GetAdvance(Char);
			}
		};
		if (bShadow)
		{
			Pass(1.f, 1.f, ScaleRgb(Color, 0.25f));
		}
		Pass(0.f, 0.f, Color);
	};

	// Screen.renderTransparentBackground: zatamnjenje od 0xC0101010 do 0xD0101010 (ovdje srednja vrijednost)
	Fill(0.f, 0.f, (float)GuiSize.X, (float)GuiSize.Y, FColor(0x10, 0x10, 0x10, 0xC8));
	Layer++;

	// Naslov: drawCenteredString(width / 2, 40), bijelo sa sjenom
	DrawText(Title, CenterX - (float)(Font.GetWidth(Title) / 2), 40.f, FColor::White, true);

	// Znak: SignEditScreen crta model (ploca i stap stojeceg znaka) mjerilom 62.5 u pravokutniku od
	// y 66 do 168; prednje stranice modela su na teksturi znaka (64 x 32) na (2, 2) - (26, 14) i
	// (2, 16) - (4, 30). HangingSignEditScreen crta sliku 16 x 16 mjerilom 4.5 oko (sredina, 125 - 13).
	if (bHanging)
	{
		Image(SignTexture, CenterX - 36.f, SignY - 13.f - 36.f, 72.f, 72.f, FBox2f(FVector2f(0.f), FVector2f(1.f)), FColor::White);
	}
	else
	{
		const float Unit = GSignModelScale / 16.f;
		const float BoardW = 24.f * Unit;
		const float BoardH = 12.f * Unit;
		Image(SignTexture, CenterX - BoardW / 2.f, 66.f, BoardW, BoardH,
			FBox2f(FVector2f(2.f / 64.f, 2.f / 32.f), FVector2f(26.f / 64.f, 14.f / 32.f)), FColor::White);
		if (bStanding)
		{
			Image(SignTexture, CenterX - Unit, 66.f + BoardH, 2.f * Unit, 14.f * Unit,
				FBox2f(FVector2f(2.f / 64.f, 16.f / 32.f), FVector2f(4.f / 64.f, 30.f / 32.f)), FColor::White);
		}
	}
	Layer++;

	// Tekst (AbstractSignEditScreen.renderSignText): redak i na y = i * visina - 4 * visina / 2, x = -sirina / 2,
	// u mjerilu getSignTextScale oko (sredina, getSignYOffset). Kursor trepce (frame / 6 % 2 == 0):
	// na kraju retka "_", unutar retka okomita crta visine retka
	const bool bBlink = (Frame / 6) % 2 == 0;
	const int32 Half = 4 * LineHeight / 2;
	for (int32 Index = 0; Index < FSignEditState::NumLines; Index++)
	{
		const FString& Line = State.Lines[Index];
		const float Y = (float)(Index * LineHeight - Half);
		const int32 Width = Font.GetWidth(Line);
		DrawText(Line, (float)(-Width / 2), Y, TextColor, false, CenterX, SignY, TextScale);
		if (Index == State.Line && bBlink)
		{
			const int32 CursorX = Font.GetWidth(Line.Left(FMath::Clamp(State.Cursor, 0, Line.Len()))) - Width / 2;
			if (State.Cursor >= Line.Len())
			{
				DrawText(TEXT("_"), (float)CursorX, Y, TextColor, false, CenterX, SignY, TextScale);
			}
			else
			{
				Fill(CenterX + CursorX * TextScale, SignY + (Y - 1.f) * TextScale,
					CenterX + (CursorX + 1) * TextScale, SignY + (Y + LineHeight) * TextScale, TextColor);
			}
		}
	}

	// Gumb Done: sprite widget/button (200 x 20), natpis u sredini, y = vrh + 6, bijelo sa sjenom
	const FBox2D Button = GetDoneButtonRect(GuiSize);
	Image(bDoneHovered ? ButtonHighlightedTexture.Get() : ButtonTexture.Get(), (float)Button.Min.X, (float)Button.Min.Y, 200.f, 20.f,
		FBox2f(FVector2f(0.f), FVector2f(1.f)), FColor::White);
	Layer++;
	DrawText(GDoneLabel, (float)(Button.Min.X + 100.0) - (float)(Font.GetWidth(GDoneLabel) / 2), (float)Button.Min.Y + 6.f, FColor::White, true);

	return Layer;
}

FReply USignEditScreenWidget::NativeOnKeyDown(const FGeometry& InGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	if (Key == EKeys::Escape)
	{
		OnCloseRequested.ExecuteIfBound();
	}
	else if (Key == EKeys::Up)
	{
		State.PreviousLine();
	}
	else if (Key == EKeys::Down || Key == EKeys::Enter || Key == EKeys::Virtual_Accept)
	{
		State.NextLine();
	}
	else if (Key == EKeys::BackSpace)
	{
		State.Backspace();
	}
	else if (Key == EKeys::Delete)
	{
		State.Delete();
	}
	else if (Key == EKeys::Left)
	{
		State.MoveLeft();
	}
	else if (Key == EKeys::Right)
	{
		State.MoveRight();
	}
	else if (Key == EKeys::Home)
	{
		State.Home();
	}
	else if (Key == EKeys::End)
	{
		State.End();
	}
	else if (Key == EKeys::V && InKeyEvent.IsControlDown())
	{
		// TextFieldHelper.keyPressed: Ctrl+V zalijepi (SharedConstants.filterText izbaci nedopustene znakove)
		FString Clipboard;
		FPlatformApplicationMisc::ClipboardPaste(Clipboard);
		State.InsertText(Clipboard);
	}
	return FReply::Handled();
}

FReply USignEditScreenWidget::NativeOnKeyChar(const FGeometry& InGeometry, const FCharacterEvent& InCharEvent)
{
	// AbstractSignEditScreen.charTyped -> TextFieldHelper.charTyped
	const TCHAR Char = InCharEvent.GetCharacter();
	if (FSignEditState::IsAllowedChar(Char) && !InCharEvent.IsControlDown())
	{
		State.InsertText(FString(1, &Char));
	}
	return FReply::Handled();
}

FReply USignEditScreenWidget::NativeOnMouseButtonDown(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D PixelSize = InGeometry.GetLocalSize() * InGeometry.Scale;
	const float Gui = (float)ComputeGuiScale(PixelSize) / InGeometry.Scale;
	const FVector2D Local = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()) / Gui;
	const FVector2D GuiSize(FMath::CeilToDouble(InGeometry.GetLocalSize().X / Gui), FMath::CeilToDouble(InGeometry.GetLocalSize().Y / Gui));
	if (InMouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && GetDoneButtonRect(GuiSize).IsInside(Local))
	{
		OnCloseRequested.ExecuteIfBound();
	}
	return FReply::Handled();
}

FReply USignEditScreenWidget::NativeOnMouseMove(const FGeometry& InGeometry, const FPointerEvent& InMouseEvent)
{
	const FVector2D PixelSize = InGeometry.GetLocalSize() * InGeometry.Scale;
	const float Gui = (float)ComputeGuiScale(PixelSize) / InGeometry.Scale;
	const FVector2D Local = InGeometry.AbsoluteToLocal(InMouseEvent.GetScreenSpacePosition()) / Gui;
	const FVector2D GuiSize(FMath::CeilToDouble(InGeometry.GetLocalSize().X / Gui), FMath::CeilToDouble(InGeometry.GetLocalSize().Y / Gui));
	bDoneHovered = GetDoneButtonRect(GuiSize).IsInside(Local);
	return FReply::Handled();
}
