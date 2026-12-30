#include "BiomeCatalog.h"

FLinearColor FBiomeCatalog::GetDefaultTint(EBiomeTintType TintType) const
{
	FLinearColor Fixed;
	if (GetFixedTint(TintType, Fixed))
	{
		return Fixed;
	}
	return Get(0).GetTint(TintType);
}
