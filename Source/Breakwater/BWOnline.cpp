#include "BWOnline.h"
#include "Breakwater.h"
#include "BWSettings.h"
#include "Engine/Engine.h"
#include "Engine/NetDriver.h"
#include "Engine/World.h"
#include "GameFramework/GameStateBase.h"
#include "GameFramework/PlayerState.h"
#include "IPAddress.h"
#include "Net/Core/Connection/NetEnums.h"
#include "SocketSubsystem.h"

static constexpr int32 UsualPort = 7777;

FString FBWOnline::News;

static void OnLostConnection(UWorld* World, UNetDriver* Driver, ENetworkFailure::Type What, const FString& Why)
{
	UE_LOG(LogBreakwater, Warning, TEXT("Connection: %s. %s"), ENetworkFailure::ToString(What), *Why);
	if (What == ENetworkFailure::NetDriverListenFailure || What == ENetworkFailure::NetDriverCreateFailure)
	{
		FBWOnline::News = TEXT("This PC couldn't be opened to friends. Is another copy of the game already running?");
		return;
	}
	if (Driver && Driver->GetNetMode() != NM_Client) { return; }		// somebody else dropped out of our match, which goes on
	if (Why.Contains(TEXT("full")))
	{
		FBWOnline::News = TEXT("That match is full.");
		return;
	}
	switch (What)
	{
	case ENetworkFailure::OutdatedClient:
	case ENetworkFailure::OutdatedServer:
	case ENetworkFailure::NetGuidMismatch:
	case ENetworkFailure::NetChecksumMismatch:
		FBWOnline::News = TEXT("You and the host have different versions of the game. You both need the same one.");
		break;
	case ENetworkFailure::PendingConnectionFailure:
		FBWOnline::News = TEXT("Couldn't join. Check the address, and that they are hosting.");
		break;
	default:
		FBWOnline::News = TEXT("The host closed the match, or the connection dropped.");
		break;
	}
}

static void OnFailedToTravel(UWorld* World, ETravelFailure::Type What, const FString& Why)
{
	UE_LOG(LogBreakwater, Warning, TEXT("Travel: %s. %s"), ETravelFailure::ToString(What), *Why);
	FBWOnline::News = What == ETravelFailure::PackageMissing || What == ETravelFailure::PackageVersion || What == ETravelFailure::NoLevel
		? TEXT("The host is on a map this PC doesn't have. You both need the same version of the game.")
		: TEXT("Couldn't get into that match.");
}

void FBWOnline::Watch()
{
	static bool bWatching = false;
	if (bWatching || !GEngine) { return; }
	bWatching = true;
	GEngine->OnNetworkFailure().AddStatic(&OnLostConnection);
	GEngine->OnTravelFailure().AddStatic(&OnFailedToTravel);
}

FString FBWOnline::CleanName(const FString& Typed)
{
	FString Out;
	for (const TCHAR Letter : Typed)
	{
		if (Letter >= 32 && Letter != 127 && Out.Len() < LongestName) { Out.AppendChar(Letter); }
	}
	Out.TrimStartAndEndInline();
	return Out.IsEmpty() ? FString(TEXT("Player")) : Out;
}

FString FBWOnline::MyName()
{
	const UBWSettings* Settings = UBWSettings::Get();
	return CleanName(Settings ? Settings->PlayerName : FString());
}

FString FBWOnline::Unused(const UWorld* World, const FString& Name)
{
	const AGameStateBase* Match = World ? World->GetGameState() : nullptr;
	auto Taken = [Match](const FString& Try)
	{
		return Match && Match->PlayerArray.ContainsByPredicate([&Try](const TObjectPtr<APlayerState>& Other) { return Other && Other->GetPlayerName().Equals(Try, ESearchCase::IgnoreCase); });
	};
	FString Out = Name;
	for (int32 Number = 2; Taken(Out) && Number < 100; ++Number) { Out = FString::Printf(TEXT("%s %d"), *Name, Number); }
	return Out;
}

bool FBWOnline::ReadAddress(const FString& Typed, FString& Out)
{
	FString Host = Typed.TrimStartAndEnd();
	int32 At = Host.Find(TEXT("://"));
	if (At != INDEX_NONE) { Host.RightChopInline(At + 3); }
	while (Host.EndsWith(TEXT("/"))) { Host.LeftChopInline(1); }
	int32 Port = UsualPort;
	if (Host.FindChar(TEXT(':'), At))
	{
		const FString Digits = Host.Mid(At + 1);
		if (Digits.IsEmpty() || Digits.Len() > 5) { return false; }
		for (const TCHAR Digit : Digits)
		{
			if (Digit < TEXT('0') || Digit > TEXT('9')) { return false; }
		}
		Port = FCString::Atoi(*Digits);
		if (Port < 1 || Port > 65535) { return false; }
		Host.LeftInline(At);
	}
	if (Host.IsEmpty() || Host.Len() > 120 || Host.StartsWith(TEXT(".")) || Host.StartsWith(TEXT("-"))) { return false; }
	bool bNumbers = true;
	for (const TCHAR Letter : Host)
	{
		const bool bDigit = Letter >= TEXT('0') && Letter <= TEXT('9');
		const bool bLetter = (Letter >= TEXT('a') && Letter <= TEXT('z')) || (Letter >= TEXT('A') && Letter <= TEXT('Z'));
		if (!bDigit && !bLetter && Letter != TEXT('.') && Letter != TEXT('-') && Letter != TEXT('_')) { return false; }
		bNumbers &= bDigit || Letter == TEXT('.');
	}
	if (bNumbers)
	{
		TArray<FString> Parts;
		Host.ParseIntoArray(Parts, TEXT("."), false);
		if (Parts.Num() != 4) { return false; }
		for (const FString& Part : Parts)
		{
			if (Part.IsEmpty() || Part.Len() > 3 || FCString::Atoi(*Part) > 255) { return false; }
		}
	}
	// Spelt out in full, or the engine takes a name without a dot in it for a map.
	Out = FString::Printf(TEXT("unreal://%s:%d"), *Host, Port);
	return true;
}

TArray<FBWOnline::FDoor> FBWOnline::Doors(const UWorld* World)
{
	TArray<FDoor> Out;
	ISocketSubsystem* Sockets = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (!Sockets) { return Out; }
	int32 Port = UsualPort;
	if (UNetDriver* Driver = World ? World->GetNetDriver() : nullptr)
	{
		if (Driver->GetLocalAddr().IsValid()) { Port = Driver->GetLocalAddr()->GetPort(); }
	}
	TArray<TSharedPtr<FInternetAddr>> Found;
	Sockets->GetLocalAdapterAddresses(Found);
	for (const TSharedPtr<FInternetAddr>& Each : Found)
	{
		const FString Address = Each.IsValid() ? Each->ToString(false) : FString();
		TArray<FString> Parts;
		Address.ParseIntoArray(Parts, TEXT("."), false);
		if (Parts.Num() != 4) { continue; }		// only the short kind, which people can type
		const int32 First = FCString::Atoi(*Parts[0]);
		const int32 Second = FCString::Atoi(*Parts[1]);
		if (First == 127 || First == 0 || (First == 169 && Second == 254)) { continue; }		// this PC itself, or a network that isn't connected
		FDoor& Door = Out.AddDefaulted_GetRef();
		Door.bPrivate = First == 100 && Second >= 64 && Second < 128;		// the range Tailscale uses
		Door.Rank = Door.bPrivate ? 0 : First == 192 ? 1 : First == 10 ? 2 : 3;		// 172 is usually something virtual inside this PC
		Door.Address = Port == UsualPort ? Address : FString::Printf(TEXT("%s:%d"), *Address, Port);
	}
	Out.StableSort([](const FDoor& A, const FDoor& B) { return A.Rank < B.Rank; });
	return Out;
}
