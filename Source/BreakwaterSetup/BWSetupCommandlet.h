#pragma once

#include "Commandlets/Commandlet.h"
#include "CoreMinimal.h"
#include "BWSetupCommandlet.generated.h"

/**
 * Turns the SourceArt folder into game content and builds the map.
 * Run by 2_BuildContent.bat:  UnrealEditor-Cmd.exe Breakwater.uproject -run=BWSetup
 */
UCLASS()
class UBWSetupCommandlet : public UCommandlet
{
	GENERATED_BODY()

public:
	UBWSetupCommandlet();
	virtual int32 Main(const FString& Params) override;
};
