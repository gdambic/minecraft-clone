#include "SignEditState.h"
#include "MinecraftFont.h"

void FSignEditState::Begin(const TArray<FString>& InLines, int32 InMaxWidth)
{
	for (int32 Index = 0; Index < NumLines; Index++)
	{
		Lines[Index] = InLines.IsValidIndex(Index) ? InLines[Index] : FString();
	}
	MaxWidth = InMaxWidth;
	Line = 0;
	Cursor = Lines[0].Len();
}

TArray<FString> FSignEditState::GetLines() const
{
	return TArray<FString>(Lines, NumLines);
}

bool FSignEditState::IsAllowedChar(TCHAR Char)
{
	// SharedConstants.isAllowedChatCharacter: nije znak odjeljka, nije kontrolni i nije DEL.
	// Znak koji font nema ne bi se mogao nacrtati (Minecraft bi uzeo unifont, igra ga nema).
	return Char != TEXT('§') && Char >= TEXT(' ') && Char != 127 && FMinecraftFont::Get().HasChar(Char);
}

bool FSignEditState::InsertText(const FString& Text)
{
	FString Filtered;
	for (const TCHAR Char : Text)
	{
		if (IsAllowedChar(Char))
		{
			Filtered.AppendChar(Char);
		}
	}
	FString& Current = Lines[Line];
	const FString Candidate = Current.Left(Cursor) + Filtered + Current.Mid(Cursor);
	if (Filtered.IsEmpty() || FMinecraftFont::Get().GetWidth(Candidate) > MaxWidth)
	{
		return false;
	}
	Current = Candidate;
	Cursor += Filtered.Len();
	return true;
}

void FSignEditState::Backspace()
{
	if (Cursor > 0)
	{
		Lines[Line].RemoveAt(Cursor - 1);
		Cursor--;
	}
}

void FSignEditState::Delete()
{
	if (Cursor < Lines[Line].Len())
	{
		Lines[Line].RemoveAt(Cursor);
	}
}

void FSignEditState::MoveLeft()
{
	Cursor = FMath::Max(Cursor - 1, 0);
}

void FSignEditState::MoveRight()
{
	Cursor = FMath::Min(Cursor + 1, Lines[Line].Len());
}

void FSignEditState::Home()
{
	Cursor = 0;
}

void FSignEditState::End()
{
	Cursor = Lines[Line].Len();
}

void FSignEditState::PreviousLine()
{
	Line = (Line - 1) & 3;
	End();
}

void FSignEditState::NextLine()
{
	Line = (Line + 1) & 3;
	End();
}
