#pragma once

#include "CoreMinimal.h"
#include "Kismet/BlueprintFunctionLibrary.h"
#include "DS2EditorHelpers.generated.h"

/**
 * Editor-only Blueprint repair utilities. Compiled out in game/shipping targets.
 */
UCLASS()
class DS2_API UDS2EditorHelpers : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
#if WITH_EDITOR
	UFUNCTION(BlueprintCallable, Category = "DS2|Editor")
	static bool ResetAndReparentBlueprint(UBlueprint* Blueprint, UClass* NewParentClass);
#endif
};
