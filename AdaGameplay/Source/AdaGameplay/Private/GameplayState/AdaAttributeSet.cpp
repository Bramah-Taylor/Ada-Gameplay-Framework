// Copyright Matt Bramah-Taylor, 2025. All Rights Reserved.

#include "GameplayState/AdaAttributeSet.h"

#include "Misc/DataValidation.h"

#include UE_INLINE_GENERATED_CPP_BY_NAME(AdaAttributeSet)

#define LOCTEXT_NAMESPACE "AdaAttributeSet"

#if WITH_EDITOR
namespace
{
	// Checks one attribute's init params. Returns whether it added an error.
	bool CheckAttribute(const FText& SetName, const FAdaAttributeInitParams& Params, const int32 Index, FDataValidationContext& Context)
	{
		bool bHasErrors = false;

		if (!Params.AttributeTag.IsValid())
		{
			Context.AddError(FText::Format(LOCTEXT("NoAttributeTag", "{0}: Attribute {1} has no attribute tag."), SetName, FText::AsNumber(Index)));
			bHasErrors = true;
		}

		const FText AttributeName = Params.AttributeTag.IsValid() ? FText::FromName(Params.AttributeTag.GetTagName()) : FText::Format(LOCTEXT("AttributeIndex", "Attribute {0}"), FText::AsNumber(Index));

		if (Params.bUsesClamping && Params.InitialClampingValues.X > Params.InitialClampingValues.Y)
		{
			Context.AddError(FText::Format(LOCTEXT("InvertedClamping", "{0}: {1} clamps from {2} to {3}. The minimum is above the maximum."),
				SetName, AttributeName, FText::AsNumber(Params.InitialClampingValues.X), FText::AsNumber(Params.InitialClampingValues.Y)));
			bHasErrors = true;
		}
		else if (Params.bUsesClamping && (Params.InitialValue < Params.InitialClampingValues.X || Params.InitialValue > Params.InitialClampingValues.Y))
		{
			Context.AddWarning(FText::Format(LOCTEXT("InitialValueClamped", "{0}: {1} has initial value {2}, outside its clamping range {3} to {4}. It will be clamped when the attribute is created."),
				SetName, AttributeName, FText::AsNumber(Params.InitialValue), FText::AsNumber(Params.InitialClampingValues.X), FText::AsNumber(Params.InitialClampingValues.Y)));
		}

		if (Params.bUseRandomVariance && Params.RandomVariance < 0.0f)
		{
			Context.AddError(FText::Format(LOCTEXT("NegativeVariance", "{0}: {1} has random variance {2}. Variance can't be below 0."),
				SetName, AttributeName, FText::AsNumber(Params.RandomVariance)));
			bHasErrors = true;
		}

		if (Params.bUsesTargetValue && Params.TargetValueDecayRateScalar <= 0.0f)
		{
			Context.AddError(FText::Format(LOCTEXT("NoTargetDecay", "{0}: {1} uses a target value but its decay rate is {2}, so it would never move toward its target."),
				SetName, AttributeName, FText::AsNumber(Params.TargetValueDecayRateScalar)));
			bHasErrors = true;
		}

		return bHasErrors;
	}
}

EDataValidationResult FAdaAttributeSet::IsDataValid(FDataValidationContext& Context) const
{
	EDataValidationResult Result = Super::IsDataValid(Context);

	const FText SetName = FText::FromName(SetTag.GetTagName());

	// Every check runs, so one pass reports every problem in the row.
	bool bHasErrors = false;
	TSet<FGameplayTag> SeenTags;
	TSet<FGameplayTag> ReportedDuplicates;
	for (int32 Index = 0; Index < Attributes.Num(); ++Index)
	{
		const FAdaAttributeInitParams& Params = Attributes[Index];
		bHasErrors |= CheckAttribute(SetName, Params, Index, Context);

		if (!Params.AttributeTag.IsValid())
		{
			continue;
		}

		bool bAlreadySeen = false;
		SeenTags.Add(Params.AttributeTag, &bAlreadySeen);
		if (bAlreadySeen && !ReportedDuplicates.Contains(Params.AttributeTag))
		{
			ReportedDuplicates.Add(Params.AttributeTag);
			Context.AddError(FText::Format(LOCTEXT("DuplicateAttribute", "{0}: {1} is listed more than once. Only one entry is used."),
				SetName, FText::FromName(Params.AttributeTag.GetTagName())));
			bHasErrors = true;
		}
	}

	if (bHasErrors)
	{
		Result = EDataValidationResult::Invalid;
	}

	return Result;
}
#endif // WITH_EDITOR

#undef LOCTEXT_NAMESPACE
