

#pragma once

#include "CoreMinimal.h"
#include "UObject/Interface.h"
#include "GameInstanceInterface.generated.h"

// This class does not need to be modified.
UINTERFACE(MinimalAPI)
class UGameInstanceInterface : public UInterface
{
	GENERATED_BODY()
};

/**
 * 
 */
class COLOROFTHESILENCE_API IGameInstanceInterface
{
	GENERATED_BODY()

	// Add interface functions to this class. This is the class that will be inherited to implement this interface.
public:

	UFUNCTION(BlueprintCallable, BlueprintPure)
	virtual UDataTable* GetThemeDataTable() = 0;
	
	UFUNCTION(BlueprintCallable)
	virtual void RandomizeTheme(int32 Room) = 0;
	
};
