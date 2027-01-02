// More of the HUD: the bomb, rounds and waves, pings, holding a button, watching team mates and the kill cam.

#include "BWHud.h"
#include "BWBomb.h"
#include "BWDraw.h"
#include "BWGameState.h"
#include "BWPlayerCharacter.h"
#include "BWPlayerController.h"
#include "BWPoint.h"
#include "BWReplay.h"
#include "Engine/World.h"

using namespace BWColour;

bool SBWHud::Place(const FBWDraw& D, const ABWPlayerController& Player, const FVector& Where, FVector2D& Out, float& OutMetres)
{
	const FVector Eye = Player.PlayerCameraManager->GetCameraLocation();
	const FVector Local = Player.PlayerCameraManager->GetCameraRotation().UnrotateVector(Where - Eye);
	const float Focal = 960.f / FMath::Tan(FMath::DegreesToRadians(Player.PlayerCameraManager->GetFOVAngle() * 0.5f));
	const FVector2D Centre(D.Width * 0.5f, 540.f);
	OutMetres = (float)Local.Size() * 0.01f;
	const bool bAhead = Local.X > 40.0;
	Out = Centre + (bAhead ? FVector2D(Local.Y / Local.X * Focal, -Local.Z / Local.X * Focal) : FVector2D(Local.Y >= 0.0 ? 6000.0 : -6000.0, 0.0));
	const FVector2D Kept(FMath::Clamp(Out.X, (double)D.Left + 80.0, (double)D.Right - 80.0), FMath::Clamp(Out.Y, 150.0, 820.0));
	const bool bIn = bAhead && Kept.Equals(Out, 1.0);
	Out = Kept;
	return bIn;
}

static void Tilted(FBWDraw& D, const FVector2D& At, float R, const FLinearColor& Ink)
{
	D.Triangles({ At + FVector2D(0.0, -R), At + FVector2D(R, 0.0), At + FVector2D(0.0, R), At + FVector2D(0.0, -R), At + FVector2D(0.0, R), At + FVector2D(-R, 0.0) }, { Ink });
}

/** Where the bomb is, for whoever ought to know. */
void SBWHud::PaintBomb(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const ABWBomb* Bomb = Mode->GetBomb();
	const ABWPlayerCharacter* Me = Player.GetFighter();
	if (!Bomb || !Player.PlayerCameraManager || Mode->GetRound().bOver) { return; }
	const bool bAttack = MySide(Player) == Mode->GetRound().Attackers;
	if (Bomb->GetCarrier() == Me && Me)
	{
		D.Rect(D.Width * 0.5f - 118.f, 858.f, 236.f, 36.f, FLinearColor(0.f, 0.f, 0.f, 0.5f));
		D.Text(TEXT("YOU HAVE THE BOMB"), D.Width * 0.5f, 861.f, 25.f, Accent, 0.5f);
		return;
	}
	// The defenders only know once it is ticking.
	if (!bAttack && !Bomb->IsPlanted()) { return; }
	FVector2D At;
	float Metres = 0.f;
	Place(D, Player, Bomb->GetPlace() + FVector(0.f, 0.f, Bomb->GetCarrier() ? 125.f : 45.f), At, Metres);
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	const float Beat = Bomb->IsPlanted() ? 0.6f + 0.4f * FMath::Sin((float)Now * 9.f) : 0.9f;
	const float Alpha = FVector2D::Distance(At, FVector2D(D.Width * 0.5f, 540.f)) < 90.f ? 0.4f : 1.f;
	const FLinearColor Ink(Accent.R, Accent.G, Accent.B, Beat * Alpha);
	Tilted(D, At, 13.f, Ink);
	D.Text(Bomb->IsPlanted() ? (bAttack ? TEXT("GUARD IT") : TEXT("DEFUSE IT")) : Bomb->GetCarrier() ? TEXT("BOMB") : TEXT("PICK IT UP"), (float)At.X, (float)At.Y - 40.f, 20.f, FLinearColor(1.f, 1.f, 1.f, Alpha), 0.5f);
	D.Text(FString::Printf(TEXT("%.0f M"), Metres), (float)At.X, (float)At.Y + 14.f, 17.f, FLinearColor(White.R, White.G, White.B, Alpha), 0.5f, false);
}

/** Search and destroy, and survival: what is left, of whom, and for how long. */
void SBWHud::PaintRound(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const FBWRound& Round = Mode->GetRound();
	const float X = D.Left + 58.f;
	const int32 Us = MySide(Player);
	const int32 Them = 1 - Us;
	D.Gradient(X - 58.f, 900.f, 440.f, 138.f, FLinearColor(0.f, 0.f, 0.f, 0.5f), FLinearColor(0.f, 0.f, 0.f, 0.f), true);
	if (Mode->Is(EBWMode::Survival))
	{
		const bool bFighting = Round.Next <= 0.f && Round.Number > 0;
		D.Text(Round.Number > 0 ? FString::Printf(TEXT("WAVE %d"), Round.Number) : FString(TEXT("GET READY")), X, 908.f, 46.f, White);
		if (bFighting) { D.Text(FString::Printf(TEXT("%d LEFT"), Round.Left), X, 962.f, 28.f, Round.Left <= 3 ? Accent : White); }
		else { D.Text(FString::Printf(TEXT("THE NEXT ONE IS IN %.0f"), FMath::Max(0.f, Round.Next - (float)Mode->GetServerWorldTimeSeconds())), X, 962.f, 28.f, Accent); }
		int32 Up = 0;
		int32 Down = 0;
		for (const ABWCharacter* Who : Mode->GetFighters())
		{
			if (!Who || !Who->IsAlive() || Who->Team != Us) { continue; }
			(Who->IsDown() ? Down : Up) += 1;
		}
		for (int32 i = 0; i < Up + Down; ++i) { D.Rect(X + i * 26.f, 1006.f, 18.f, 18.f, i < Up ? Ours() : Accent); }
		if (Down) { D.Text(FString::Printf(TEXT("%d DOWN"), Down), X + (Up + Down) * 26.f + 8.f, 1002.f, 22.f, Accent); }
		return;
	}
	const ABWBomb* Bomb = Mode->GetBomb();
	const bool bPlanted = Bomb && Bomb->IsPlanted();
	const int32 Left = FMath::CeilToInt(Mode->IsPlaying() ? Mode->GetTimeRemaining() : 0.f);
	D.Text(Round.bOver ? FString(TEXT("-:--")) : FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60), X, 906.f, 40.f, bPlanted || (Left <= 20 && Mode->IsPlaying()) ? Danger : White);
	D.Text(bPlanted ? TEXT("BOMB PLANTED") : Round.Attackers == Us ? TEXT("ATTACKING") : TEXT("DEFENDING"), X + 104.f, 914.f, 27.f, bPlanted ? Danger : White);
	auto Side = [&](float Y, int32 Team, const FLinearColor& Ink)
	{
		D.Text(FString::FromInt(Mode->GetTeamScore(Team)), X + 22.f, Y - 7.f, 34.f, White, 0.5f);
		D.Text(Mode->TeamName(Team), X + 52.f, Y - 1.f, 20.f, Ink, 0.f, false);
		const int32 Alive = Mode->CountAlive(Team);
		for (int32 i = 0; i < Alive; ++i) { D.Rect(X + 152.f + i * 21.f, Y + 3.f, 14.f, 18.f, Ink); }
	};
	Side(966.f, Us, Ours());
	Side(1000.f, Them, Theirs());
}

void SBWHud::PaintPings(FBWDraw& D, const ABWPlayerController& Player) const
{
	if (!Player.PlayerCameraManager) { return; }
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	for (const FBWPing& Ping : Player.GetFeed().Pings)
	{
		const ABWCharacter* Who = Ping.Who.Get();
		if (Ping.bEnemy && !Who) { continue; }
		FVector2D At;
		float Metres = 0.f;
		const bool bIn = Place(D, Player, Ping.bEnemy ? Who->GetActorLocation() + FVector(0.f, 0.f, 118.f) : Ping.At + FVector(0.f, 0.f, 26.f), At, Metres);
		const float Age = (float)(Now - Ping.Time);
		const float Fade = FMath::Clamp((float)Ping.Lasts() - Age, 0.f, 1.f) * (bIn ? 1.f : 0.75f);
		const float R = 10.f + 12.f * FMath::Max(0.f, 1.f - Age * 5.f);		// lands with a little bounce
		const FLinearColor& Base = Ping.bEnemy ? Theirs() : Accent;
		const FLinearColor Ink(Base.R, Base.G, Base.B, Fade);
		if (Ping.bEnemy)
		{
			Tilted(D, At, R, Ink);
			Tilted(D, At, R * 0.45f, FLinearColor(0.f, 0.f, 0.f, 0.7f * Fade));
		}
		else
		{
			// A pin.
			D.Triangles({ At + FVector2D(-R * 0.8, -R * 1.5), At + FVector2D(R * 0.8, -R * 1.5), At }, { Ink });
			D.Rect((float)At.X - R * 0.8f, (float)At.Y - R * 2.1f, R * 1.6f, R * 0.65f, Ink);
		}
		D.Text(Ping.By, (float)At.X, (float)At.Y + 12.f, 18.f, FLinearColor(1.f, 1.f, 1.f, Fade), 0.5f, false);
		D.Text(FString::Printf(TEXT("%.0f M"), Metres), (float)At.X, (float)At.Y + 31.f, 16.f, FLinearColor(Dim.R, Dim.G, Dim.B, Fade), 0.5f, false);
	}
}

/** Being down, helping somebody who is, and the bomb. */
void SBWHud::PaintUse(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Me = Player.GetFighter();
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const FBWHudFeed& Feed = Player.GetFeed();
	const float Middle = D.Width * 0.5f;
	const TCHAR* Key = Player.IsUsingGamepad() ? TEXT("HOLD D-PAD UP") : TEXT("HOLD F");
	auto Bar = [&](float Y, float Alpha, const FLinearColor& Ink)
	{
		D.Rect(Middle - 142.f, Y - 2.f, 284.f, 14.f, FLinearColor(0.f, 0.f, 0.f, 0.6f));
		D.Rect(Middle - 140.f, Y, 280.f * FMath::Clamp(Alpha, 0.f, 1.f), 10.f, Ink);
	};
	auto NameOf = [](const ABWCharacter* Who) { return Who && Who->GetPlayerState() ? Who->GetPlayerState()->GetPlayerName().ToUpper() : FString(TEXT("THEM")); };
	if (Me->IsDown())
	{
		const float Left = Me->GetTimeToHelp();
		const ABWCharacter* Helper = nullptr;
		for (const ABWCharacter* Who : Mode->GetFighters())
		{
			if (Who && Who->IsAlive() && Who->GetHelping() == Me) { Helper = Who; }
		}
		D.Text(TEXT("YOU ARE DOWN"), Middle, 612.f, 44.f, Danger, 0.5f);
		if (Helper)
		{
			D.Text(FString::Printf(TEXT("%s HAS GOT YOU"), *NameOf(Helper)), Middle, 664.f, 26.f, White, 0.5f);
			Bar(702.f, Helper->GetUseAlpha(), Ours());
		}
		else
		{
			D.Text(TEXT("Keep shooting. Somebody has to get to you"), Middle, 664.f, 23.f, Dim, 0.5f, false);
			Bar(702.f, Left / ABWCharacter::BleedTime, Danger);
		}
		return;
	}
	if (Feed.Use == EBWUse::None) { return; }
	const bool bBusy = Me->IsUsing();
	FString Line;
	switch (Feed.Use)
	{
	case EBWUse::Revive: Line = FString::Printf(TEXT("%s %s"), bBusy ? TEXT("PICKING UP") : TEXT("PICK UP"), *NameOf(Feed.UseWhom.Get())); break;
	case EBWUse::Plant: Line = bBusy ? TEXT("PLANTING") : TEXT("PLANT THE BOMB"); break;
	default: Line = bBusy ? TEXT("DEFUSING") : TEXT("DEFUSE THE BOMB"); break;
	}
	D.Text(bBusy ? Line : FString::Printf(TEXT("%s  %s"), Key, *Line), Middle, 664.f, 27.f, White, 0.5f);
	if (bBusy) { Bar(702.f, Me->GetUseAlpha(), Accent); }
}

void SBWHud::PaintWatching(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWCharacter* Who = Player.GetWatched();
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	if (!Who || !Mode) { return; }
	const float Middle = D.Width * 0.5f;
	const float Wait = Player.GetRespawnRemaining();
	D.Gradient(0.f, 800.f, D.Width, 280.f, FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.7f), false);
	D.Text(TEXT("WATCHING"), Middle, 860.f, 21.f, Dim, 0.5f, false);
	D.Text(Who->GetPlayerState() ? Who->GetPlayerState()->GetPlayerName().ToUpper() : FString(), Middle, 880.f, 46.f, Ours(), 0.5f);
	D.Rect(Middle - 110.f, 940.f, 220.f, 5.f, FLinearColor(1.f, 1.f, 1.f, 0.16f));
	D.Rect(Middle - 110.f, 940.f, 220.f * FMath::Clamp(Who->GetHealthFraction(), 0.f, 1.f), 5.f, Who->IsDown() ? Accent : White);
	const ABWPlayerState* Mine = Player.GetPlayerState<ABWPlayerState>();
	const FString Came = Mine && Mine->bIn && Mine->Finish > 0 ? FString::Printf(TEXT("You came %s of %d. %d left"), *Ordinal(Mine->Finish), Mode->GetStandings().Num(), Mode->CountLeft()) : FString(TEXT("You are in the next one"));
	D.Text(Mode->Is(EBWMode::Royale) ? Came : !Player.GetFeed().bOut ? FString::Printf(TEXT("Back in %.0f"), Wait) : FString(Mode->Is(EBWMode::Search) ? TEXT("Out until the next round") : TEXT("Back when this wave is over")), Middle, 954.f, 24.f, White, 0.5f, false);
	D.Text(Player.IsUsingGamepad() ? TEXT("RT  NEXT      LT  THE ONE BEFORE") : TEXT("LEFT CLICK  NEXT      RIGHT CLICK  THE ONE BEFORE"), Middle, 992.f, 19.f, Dim, 0.5f, false);
}

void SBWHud::PaintReplay(FBWDraw& D, const ABWPlayerController& Player) const
{
	const FBWHudFeed& Feed = Player.GetFeed();
	const FLinearColor Black(0.f, 0.f, 0.f, 0.88f);
	const float Tall = 92.f;
	D.Rect(0.f, 0.f, D.Width, Tall, Black);
	D.Rect(0.f, 1080.f - Tall, D.Width, Tall, Black);
	const bool bOn = FMath::Fmod((float)Player.GetWorld()->GetRealTimeSeconds(), 1.f) < 0.6f;
	if (bOn) { D.Rect(D.Left + 58.f, 38.f, 16.f, 16.f, Danger); }
	D.Text(TEXT("KILL CAM"), D.Left + 86.f, 24.f, 34.f, White);
	const TCHAR* How = Feed.KilledCause == EBWCause::Knife ? TEXT("THROWING KNIFE") : Feed.KilledCause == EBWCause::Grenade ? TEXT("FRAG GRENADE") : Feed.KilledCause == EBWCause::Semtex ? TEXT("SEMTEX") : FBWData::Weapon(Feed.KilledWith).DisplayName;
	D.Text(Feed.KilledBy.ToUpper(), D.Width * 0.5f, 1080.f - Tall + 8.f, 40.f, Theirs(), 0.5f);
	D.Text(FString::Printf(TEXT("%s%s"), How, Feed.bKilledByHead ? TEXT("  /  HEADSHOT") : TEXT("")), D.Width * 0.5f, 1080.f - Tall + 54.f, 21.f, Dim, 0.5f, false);
	D.Text(Player.IsUsingGamepad() ? TEXT("A  SKIP") : TEXT("SPACE  SKIP"), D.Right - 58.f, 1080.f - Tall + 32.f, 22.f, White, 1.f, false);
	if (const ABWReplay* Replay = Player.GetReplay()) { D.Rect(0.f, 1080.f - Tall, D.Width * Replay->GetAlpha(), 3.f, Accent); }
}
