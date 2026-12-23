// Copyright Matt Bramah-Taylor, 2025. All Rights Reserved.

#pragma once

#include "DataRegistryId.h"
#include "Engine/DeveloperSettings.h"

#include "AdaGameplaySettings.generated.h"

// The names of the data registries AdaGameplay reads. Read these where they're needed rather than keeping copies.
UCLASS(Config = Game, DefaultConfig, DisplayName = "Ada Gameplay")
class ADAGAMEPLAY_API UAdaGameplaySettings : public UDeveloperSettings
{
	GENERATED_BODY()

public:
	UPROPERTY(Config, EditAnywhere, Category = "Data Registries")
	FDataRegistryType CurveModifierRegistry = "CurveModifiers";

	UPROPERTY(Config, EditAnywhere, Category = "Data Registries")
	FDataRegistryType AttributeSetRegistry = "AttributeSets";
};
