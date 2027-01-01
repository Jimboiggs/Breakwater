#pragma once

#include "CoreMinimal.h"
#include "BWTypes.h"

/**
 * Playing with friends. One person hosts on their own PC and the others join by typing its address, so there are no servers
 * and no accounts. That works between PCs on one network, a private one made by something like Tailscale included.
 */
struct BREAKWATER_API FBWOnline
{
	/** Starts listening for lost connections. Safe to call as often as you like. */
	static void Watch();

	/** The modes that work between PCs: all of them except the story, which is for one. */
	static bool CanPlay(EBWMode Mode) { return Mode != EBWMode::Story; }

	static FString MyName();
	/** Something short enough for the scoreboard, whatever was typed or sent. */
	static FString CleanName(const FString& Typed);
	/** The same name, or with a number after it if somebody here has it already. */
	static FString Unused(const UWorld* World, const FString& Name);
	static constexpr int32 LongestName = 16;

	/** Turns what somebody typed into something the engine can connect to. False if it can't be an address. */
	static bool ReadAddress(const FString& Typed, FString& Out);
	struct FDoor
	{
		FString Address;
		bool bPrivate = false;			// on a private network such as Tailscale, so it works from anywhere
		int32 Rank = 0;					// the likeliest to work first
	};
	/** What friends can type to reach this PC. */
	static TArray<FDoor> Doors(const UWorld* World);

	/** What went wrong last, in words, for the menu to show. */
	static FString News;
};
