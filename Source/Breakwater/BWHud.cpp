#include "BWHud.h"
#include "BWBomb.h"
#include "BWDraw.h"
#include "BWGameState.h"
#include "BWGrenade.h"
#include "BWPlayerCharacter.h"
#include "BWPlayerController.h"
#include "BWPoint.h"
#include "BWQuad.h"
#include "BWRewards.h"
#include "BWRoyale.h"
#include "BWSettings.h"
#include "BWSpeedTest.h"
#include "BWStory.h"
#include "BWYard.h"
#include "Engine/World.h"
#include "Misc/App.h"

using namespace BWColour;

int32 SBWHud::MySide(const ABWPlayerController& Player)
{
	const ABWPlayerState* Mine = Player.GetPlayerState<ABWPlayerState>();
	return Mine && Mine->Team == BWTeam::Away ? BWTeam::Away : BWTeam::Home;
}

void SBWHud::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	SetVisibility(EVisibility::HitTestInvisible);
	SetCanTick(false);
	ForceVolatile(true);
	if (Owner.IsValid() && Owner->GetCurrentMap() >= 0) { Overhead = BWLoadPicture(FString(TEXT("Top_")) + FBWData::Map(Owner->GetCurrentMap()).Level); }
}

int32 SBWHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const ABWPlayerController* Player = Owner.Get();
	const ABWGameState* Mode = ABWGameState::Get(Player);
	if (!Mode) { return LayerId; }

	FBWDraw D(AllottedGeometry, OutDrawElements, LayerId);
	const UBWSettings* Settings = UBWSettings::Get();
	if (Settings && Settings->HudWidth > 0) { D.Narrow(Settings->HudWidth == 1 ? 2.4f : 1.7778f); }
	if (Settings && Settings->bShowFps)
	{
		SmoothedFrame = FMath::Lerp(SmoothedFrame, (float)FApp::GetDeltaTime(), 0.06f);
		D.Text(FString::Printf(TEXT("%.0f FPS   %.1f MS"), 1.f / FMath::Max(SmoothedFrame, 0.0001f), SmoothedFrame * 1000.f), D.Width - 24.f, 12.f, 17.f, Dim, 1.f, false);
	}
	if (Mode->GetPhase() == EBWMatchPhase::Menu || Mode->GetPhase() == EBWMatchPhase::Finished) { return LayerId + 1; }

	if (const FBWSpeedTest* Test = Player->GetTest())
	{
		D.Rect(D.Width * 0.5f - 430.f, 948.f, 860.f, 84.f, FLinearColor(0.f, 0.f, 0.f, 0.6f));
		D.Text(TEXT("FRAME RATE TEST"), D.Width * 0.5f, 954.f, 30.f, Accent, 0.5f);
		D.Text(Test->GetLine(), D.Width * 0.5f, 994.f, 22.f, White, 0.5f, false);
		return LayerId + 1;
	}
	const ABWPlayerCharacter* Fighter = Player->GetFighter();
	if (Player->IsWatchingReplay())
	{
		PaintReplay(D, *Player);
		return LayerId + 1;
	}
	if (Mode->IsTeamGame() && !Mode->IsStory())
	{
		if (Mode->GetPoints().Num()) { PaintPoints(D, *Player); }
		if (Mode->GetBomb()) { PaintBomb(D, *Player); }
	}
	if (Player->GetFeed().Pings.Num()) { PaintPings(D, *Player); }
	if (Fighter)
	{
		PaintNames(D, *Player);
		PaintVitals(D, *Player);
		PaintSenses(D, *Player);
		++LayerId;
		if (Fighter->IsScopedIn()) { PaintScope(D); }
		++LayerId;
		if (!Fighter->IsDropping()) { PaintCrosshair(D, *Player); }
		if (!Fighter->IsRiding() && !Fighter->IsDropping()) { PaintAmmo(D, *Player); }
		PaintRiding(D, *Player);
		PaintUse(D, *Player);
		PaintGrenades(D, *Player);
		if (Mode->HasRewards()) { PaintRewards(D, *Player); }
		if (Mode->Is(EBWMode::Royale)) { PaintLoot(D, *Player); }
		if (Mode->IsRange()) { PaintRange(D, *Player); }
	}
	++LayerId;
	if (!Player->GetFeed().bMap) { PaintRadar(D, *Player); }
	++LayerId;
	if (Mode->IsStory()) { PaintStory(D, *Player); }
	else if (!Mode->IsRange()) { PaintScore(D, *Player); }
	PaintFeed(D, *Player);
	if (!Player->GetFeed().bMap || Player->GetFeed().bPointing) { PaintNotices(D, *Player); }
	if (Player->GetFeed().bDead && !Fighter)
	{
		if (Player->GetWatched()) { PaintWatching(D, *Player); }
		else { PaintDeath(D, *Player); }
	}

	if (Mode->GetPhase() == EBWMatchPhase::Countdown && !Mode->IsStory())
	{
		D.Text(FBWData::Mode(Mode->GetOptions().Mode).Name, D.Width * 0.5f, 296.f, 54.f, White, 0.5f);
		D.Text(Brief(*Mode, MySide(*Player)), D.Width * 0.5f, 366.f, 25.f, Dim, 0.5f, false);
		D.Text(FString::FromInt(FMath::CeilToInt(Mode->GetCountdown())), D.Width * 0.5f, 410.f, 92.f, Accent, 0.5f);
	}
	if (Player->GetFeed().bMap && (!Fighter || Fighter->GetBlindness() < 0.4f))		// no reading a map with a flash grenade in your eyes
	{
		++LayerId;
		PaintMap(D, *Player);
	}
	if (Player->GetFeed().bScoreboard && !Mode->IsStory())
	{
		++LayerId;
		const float W = 860.f;
		D.Rect(0.f, 0.f, D.Width, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.45f));
		++LayerId;
		PaintStandings(D, *Player, (D.Width - W) * 0.5f, 190.f, W, 700.f);
	}
	return LayerId + 1;
}

/** What this mode wants from you, in a line. */
FString SBWHud::Brief(const ABWGameState& Mode, int32 Us)
{
	const int32 Limit = Mode.GetOptions().ScoreLimit;
	const TCHAR* Side = Us == BWTeam::Home ? TEXT("Wardens, in olive") : TEXT("Raiders, in black");
	switch (Mode.GetOptions().Mode)
	{
	case EBWMode::GunGame: return FString::Printf(TEXT("A new gun after every elimination. First through all %d wins"), Limit);
	case EBWMode::Domination: return FString::Printf(TEXT("You are with the %s. Hold A, B and C. First team to %d"), Side, Limit);
	case EBWMode::Hardpoint: return FString::Printf(TEXT("You are with the %s. Hold the zone, and move when it does. First team to %d"), Side, Limit);
	case EBWMode::Infected: return TEXT("Everybody is on the same side, to begin with");
	case EBWMode::Search: return FString::Printf(TEXT("Round %d. %s. First team to %d rounds"), Mode.GetRound().Number, Mode.GetRound().Attackers == Us ? TEXT("You are attacking") : TEXT("You are defending"), Limit);
	case EBWMode::Survival: return TEXT("Stay together. Anyone who goes down can be picked up again, if somebody gets there");
	case EBWMode::TeamDeathmatch: return FString::Printf(TEXT("You are with the %s. First team to %d"), Side, Limit);
	case EBWMode::Royale: return TEXT("One life. Find a gun, keep inside the ring, and be the last one left");
	default: return FString::Printf(TEXT("First to %d eliminations"), Limit);
	}
}

void SBWHud::PaintVitals(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	// No health bar: the edges close in as you take damage and clear as you recover.
	const float Hurt = FMath::Clamp(1.f - Fighter->GetHealthFraction(), 0.f, 1.f);
	const float Edge = FMath::Clamp(Hurt * 0.85f + Fighter->GetDamageFlash() * 0.35f, 0.f, 0.95f);
	if (Edge > 0.02f)
	{
		const float Pulse = Hurt > 0.6f ? 0.88f + 0.12f * FMath::Sin((float)Player.GetWorld()->GetRealTimeSeconds() * 7.f) : 1.f;
		const FLinearColor In(0.16f, 0.004f, 0.002f, Edge * Pulse * 0.92f);
		const FLinearColor None(0.16f, 0.004f, 0.002f, 0.f);
		const float Depth = 170.f + 230.f * Hurt;
		D.Gradient(0.f, 0.f, D.Width, Depth * 0.8f, In, None, false);
		D.Gradient(0.f, 1080.f - Depth * 0.8f, D.Width, Depth * 0.8f, None, In, false);
		D.Gradient(0.f, 0.f, Depth * 1.25f, 1080.f, In, None, true);
		D.Gradient(D.Width - Depth * 1.25f, 0.f, Depth * 1.25f, 1080.f, None, In, true);
	}

	// Arcs that point at whoever is shooting you.
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	const FVector2D Centre(D.Width * 0.5f, 540.f);
	for (const FBWDamageMark& Mark : Player.GetFeed().Hurts)
	{
		const FVector To = Mark.From - Player.PlayerCameraManager->GetCameraLocation();
		const float Relative = FMath::DegreesToRadians(FRotator::NormalizeAxis(To.Rotation().Yaw - Player.PlayerCameraManager->GetCameraRotation().Yaw));
		const float Fade = 1.f - FMath::Clamp((float)(Now - Mark.Time) / 1.6f, 0.f, 1.f);
		TArray<FVector2D> Points;
		TArray<FLinearColor> Colours;
		const int32 Segments = 12;
		for (int32 i = 0; i < Segments; ++i)
		{
			auto At = [&](float T, float Radius)
			{
				const float A = Relative + (T - 0.5f) * 0.62f - UE_HALF_PI;
				return Centre + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Radius;
			};
			auto Shade = [&](float T) { return FLinearColor(0.95f, 0.12f, 0.05f, Fade * 0.9f * FMath::Sin(T * UE_PI)); };
			const float T0 = (float)i / Segments;
			const float T1 = (float)(i + 1) / Segments;
			Points.Append({ At(T0, 205.f), At(T1, 205.f), At(T1, 222.f), At(T0, 205.f), At(T1, 222.f), At(T0, 222.f) });
			Colours.Append({ Shade(T0), Shade(T1), Shade(T1), Shade(T0), Shade(T1), Shade(T0) });
		}
		D.Triangles(Points, Colours);
	}
}

static const TCHAR* CauseVerb(EBWCause Cause)
{
	switch (Cause)
	{
	case EBWCause::Bullet: return TEXT("ELIMINATED");
	case EBWCause::Quad: return TEXT("RUN OVER");
	case EBWCause::Fire: return TEXT("BURNED");
	case EBWCause::Fall: return TEXT("SENT OVER THE EDGE");
	case EBWCause::Ring: return TEXT("LEFT OUTSIDE");
	case EBWCause::Melee: return TEXT("KNOCKED DOWN");
	case EBWCause::Knife: return TEXT("STUCK");
	default: return TEXT("BLOWN UP");
	}
}

void SBWHud::PaintCrosshair(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	const FVector2D C(D.Width * 0.5f, 540.f);
	const float Hide = Fighter->IsRiding() ? 0.f : FMath::Clamp(1.f - Fighter->GetAimAlpha() * 2.2f, 0.f, 1.f) * (Fighter->IsSprinting() ? 0.f : 1.f) * (Fighter->IsReloading() ? 0.35f : 1.f);
	if (Hide > 0.02f)
	{
		// The gap is the real spread: shots land inside the lines.
		const float Pixels = FMath::Tan(FMath::DegreesToRadians(Fighter->GetSpread())) / FMath::Tan(FMath::DegreesToRadians(Fighter->GetCurrentFOV() * 0.5f)) * 960.f;		// the view keeps its height, so 960 whatever the screen shape
		const float Gap = FMath::Clamp(Pixels, 5.f, 160.f);
		const FLinearColor Ink(0.94f, 0.95f, 0.94f, 0.88f * Hide);
		const FLinearColor Outline(0.f, 0.f, 0.f, 0.38f * Hide);
		auto Bar = [&](float X, float Y, float W, float H)
		{
			D.Rect(C.X + X - 1.f, C.Y + Y - 1.f, W + 2.f, H + 2.f, Outline);
			D.Rect(C.X + X, C.Y + Y, W, H, Ink);
		};
		Bar(-Gap - 13.f, -1.f, 13.f, 2.f);
		Bar(Gap, -1.f, 13.f, 2.f);
		Bar(-1.f, -Gap - 13.f, 2.f, 13.f);
		Bar(-1.f, Gap, 2.f, 13.f);
	}

	const FBWHudFeed& Feed = Player.GetFeed();
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	const float Kill = 1.f - FMath::Clamp((float)(Now - Feed.LastKill) / 0.55f, 0.f, 1.f);
	const float Hit = 1.f - FMath::Clamp((float)(Now - Feed.LastHit) / 0.22f, 0.f, 1.f);
	const float Mark = FMath::Max(Kill, Hit);
	if (Mark > 0.f)
	{
		const FLinearColor Ink = Kill > 0.f ? FLinearColor(0.95f, 0.10f, 0.05f, Mark) : Feed.bLastHitHead ? FLinearColor(1.f, 0.72f, 0.18f, Mark) : FLinearColor(1.f, 1.f, 1.f, Mark);
		const float In = 9.f + (1.f - Mark) * 5.f + Kill * 4.f;
		const float Length = Kill > 0.f ? 17.f : 12.f;
		for (const FVector2D& Way : { FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0), FVector2D(1.0, -1.0), FVector2D(-1.0, -1.0) }) { D.Line(C + Way * In, C + Way * (In + Length), Ink, Kill > 0.f ? 3.2f : 2.2f); }
	}

	const float Banner = 1.f - FMath::Clamp(((float)(Now - Feed.LastKill) - 1.3f) / 0.5f, 0.f, 1.f);
	if (Now - Feed.LastKill < 1.8 && !Feed.LastVictim.IsEmpty())
	{
		D.Text(CauseVerb(Feed.LastKillCause), C.X, 652.f, 21.f, FLinearColor(Danger.R, Danger.G, Danger.B, Banner), 0.5f);
		D.Text(Feed.LastVictim.ToUpper(), C.X, 676.f, 35.f, FLinearColor(1.f, 1.f, 1.f, Banner), 0.5f);
		if (Feed.bLastHitHead) { D.Text(TEXT("HEADSHOT"), C.X, 720.f, 19.f, FLinearColor(1.f, 0.72f, 0.18f, Banner), 0.5f); }
	}
}

void SBWHud::PaintScope(FBWDraw& D) const
{
	const FVector2D C(D.Width * 0.5f, 540.f);
	const float R = 455.f;
	const float Far = D.Width;
	TArray<FVector2D> Points;
	TArray<FLinearColor> Colours;
	const FLinearColor Black(0.f, 0.f, 0.f, 1.f);
	const FLinearColor Clear(0.f, 0.f, 0.f, 0.f);
	const int32 Segments = 96;
	auto Ring = [&](float A, float B, const FLinearColor& Inner, const FLinearColor& Outer)
	{
		for (int32 i = 0; i < Segments; ++i)
		{
			const float A0 = UE_TWO_PI * i / Segments;
			const float A1 = UE_TWO_PI * (i + 1) / Segments;
			const FVector2D U(FMath::Cos(A0), FMath::Sin(A0));
			const FVector2D V(FMath::Cos(A1), FMath::Sin(A1));
			Points.Append({ C + U * A, C + V * A, C + V * B, C + U * A, C + V * B, C + U * B });
			Colours.Append({ Inner, Inner, Outer, Inner, Outer, Outer });
		}
	};
	Ring(R * 0.80f, R, Clear, FLinearColor(0.f, 0.f, 0.f, 0.94f));
	Ring(R, Far, Black, Black);
	D.Triangles(Points, Colours);

	const FLinearColor Ink(0.01f, 0.01f, 0.01f, 0.92f);
	D.Rect(C.X - R, C.Y - 0.9f, R - 26.f, 1.8f, Ink);
	D.Rect(C.X + 26.f, C.Y - 0.9f, R - 26.f, 1.8f, Ink);
	D.Rect(C.X - 0.9f, C.Y + 26.f, 1.8f, R - 26.f, Ink);
	D.Rect(C.X - R, C.Y - 3.f, R * 0.45f, 6.f, Ink);
	D.Rect(C.X + R * 0.55f, C.Y - 3.f, R * 0.45f, 6.f, Ink);
	D.Rect(C.X - 3.f, C.Y + R * 0.55f, 6.f, R * 0.45f, Ink);
	for (int32 i = 1; i <= 4; ++i)
	{
		const float S = i * 46.f;
		D.Rect(C.X - S - 0.8f, C.Y - 6.f, 1.6f, 12.f, Ink);
		D.Rect(C.X + S - 0.8f, C.Y - 6.f, 1.6f, 12.f, Ink);
		D.Rect(C.X - 6.f, C.Y + S - 0.8f, 12.f, 1.6f, Ink);
	}
	D.Rect(C.X - 1.8f, C.Y - 1.8f, 3.6f, 3.6f, FLinearColor(1.f, 0.05f, 0.02f, 1.f));
}

void SBWHud::PaintAmmo(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	const FBWWeaponSpec& Spec = Fighter->GetSpec();
	const float Right = D.Right - 58.f;
	const int32 Ammo = Fighter->GetAmmo();
	const bool bLow = Ammo <= Spec.MagazineSize / 4;
	D.Gradient(Right - 340.f, 934.f, 398.f, 96.f, FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.5f), true);
	if (Spec.bBlade)
	{
		D.Text(Spec.DisplayName, Right, 944.f, 40.f, White, 1.f);
		D.Text(Player.IsUsingGamepad() ? TEXT("RIGHT TRIGGER TO STRIKE") : TEXT("CLICK TO STRIKE"), Right, 1000.f, 20.f, Dim, 1.f, false);
		return;
	}
	if (Fighter->IsBare())
	{
		D.Text(TEXT("NO ROUNDS"), Right, 938.f, 44.f, Danger, 1.f);
		D.Text(Player.IsUsingGamepad() ? TEXT("CLICK THE RIGHT STICK TO HIT") : TEXT("CLICK THE MOUSE WHEEL TO HIT"), Right, 1000.f, 20.f, Dim, 1.f, false);
		return;
	}
	const ABWGameState* Rules = ABWGameState::Get(&Player);
	if (!Rules->IsRange()) { D.Text(FString::Printf(TEXT("%d"), Fighter->GetReserve()), Right, 962.f, 31.f, Dim, 1.f, false); }		// on the range they never run out
	D.Text(FString::Printf(TEXT("%d"), Ammo), Right - 74.f, 930.f, 70.f, bLow ? Danger : White, 1.f);
	D.Text(Spec.DisplayName, Right, 1010.f, 20.f, Dim, 1.f, false);

	// One tick per round.
	const float W = 172.f;
	const float Each = W / Spec.MagazineSize;
	for (int32 i = 0; i < Spec.MagazineSize; ++i) { D.Rect(Right - 74.f - 118.f - W + i * Each, 976.f, FMath::Max(1.2f, Each - 1.8f), 15.f, i < Ammo ? (bLow ? Danger : White) : FLinearColor(1.f, 1.f, 1.f, 0.14f)); }

	if (Fighter->IsReloading())
	{
		const float BarW = 180.f;
		D.Rect(D.Width * 0.5f - BarW * 0.5f, 606.f, BarW, 4.f, FLinearColor(0.f, 0.f, 0.f, 0.5f));
		D.Rect(D.Width * 0.5f - BarW * 0.5f, 606.f, BarW * Fighter->GetReloadAlpha(), 4.f, White);
	}
	else if (bLow && Fighter->GetReserve() > 0)
	{
		D.Text(Player.IsUsingGamepad() ? TEXT("X  RELOAD") : TEXT("R  RELOAD"), D.Width * 0.5f, 596.f, 23.f, White, 0.5f);
	}
}

static void PaintTeamScore(FBWDraw& D, const ABWGameState& Mode, int32 Us)
{
	const int32 Them = Us == BWTeam::Home ? BWTeam::Away : BWTeam::Home;
	const float X = D.Left + 58.f;
	const int32 Left = FMath::CeilToInt(Mode.GetTimeRemaining());
	const int32 For = Mode.GetTeamScore(Us);
	const int32 Against = Mode.GetTeamScore(Them);
	const int32 Limit = Mode.Is(EBWMode::Infected) ? FMath::Max(1, For + Against) : FMath::Max(1, Mode.GetOptions().ScoreLimit);
	D.Gradient(X - 58.f, 916.f, 420.f, 122.f, FLinearColor(0.f, 0.f, 0.f, 0.5f), FLinearColor(0.f, 0.f, 0.f, 0.f), true);
	D.Text(FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60), X, 922.f, 31.f, Left <= 30 && Mode.IsPlaying() ? Danger : White);
	const bool bHeads = Mode.Is(EBWMode::Infected);
	D.Text(bHeads ? TEXT("LEFT") : For > Against ? TEXT("WINNING") : For < Against ? TEXT("LOSING") : TEXT("TIED"), X + 86.f, 922.f, 31.f, For > Against && !bHeads ? Accent : White);
	auto Bar = [&](float Y, int32 Team, int32 Score, const FLinearColor& Ink)
	{
		D.Rect(X, Y, 232.f, 26.f, FLinearColor(0.f, 0.f, 0.f, 0.45f));
		D.Rect(X, Y, 232.f * FMath::Clamp((float)Score / Limit, 0.f, 1.f), 26.f, FLinearColor(Ink.R, Ink.G, Ink.B, 0.72f));
		D.Text(Mode.TeamName(Team), X + 7.f, Y + 1.f, 18.f, White, 0.f, false);
		D.Text(FString::FromInt(Score), X + 246.f, Y - 5.f, 30.f, White);
	};
	Bar(966.f, Us, For, Ours() * 0.6f);
	Bar(998.f, Them, Against, Theirs() * 0.8f);
}

/** The colour of a side as you see it, or grey for nobody. */
static FLinearColor SideInk(int32 Team, int32 Us)
{
	return Team == BWTeam::None ? FLinearColor(0.80f, 0.82f, 0.82f) : Team == Us ? Ours() : Theirs();
}

/** A letter in a box: filled from the bottom as it is taken. */
static void PointIcon(FBWDraw& D, const ABWPoint& Point, int32 Us, const FVector2D& At, float R, float Alpha, double Now)
{
	const FLinearColor Ink = SideInk(Point.GetHolder(), Us);
	const float Beat = Point.GetTaker() != BWTeam::None || Point.IsContested() ? 0.65f + 0.35f * FMath::Sin((float)Now * 9.f) : 1.f;
	D.Rect((float)At.X - R - 2.f, (float)At.Y - R - 2.f, R * 2.f + 4.f, R * 2.f + 4.f, FLinearColor(Ink.R, Ink.G, Ink.B, Alpha * Beat));
	D.Rect((float)At.X - R, (float)At.Y - R, R * 2.f, R * 2.f, FLinearColor(0.02f, 0.025f, 0.03f, 0.88f * Alpha));
	const float Grip = Point.GetGrip();
	const FLinearColor Fill = SideInk(Grip > 0.f ? BWTeam::Home : BWTeam::Away, Us);
	const float Tall = R * 2.f * FMath::Abs(Grip);
	D.Rect((float)At.X - R, (float)At.Y + R - Tall, R * 2.f, Tall, FLinearColor(Fill.R * 0.55f, Fill.G * 0.55f, Fill.B * 0.55f, 0.85f * Alpha));
	D.Text(Point.GetLabel(), (float)At.X, (float)At.Y - R * 0.98f, R * 1.5f, FLinearColor(1.f, 1.f, 1.f, Alpha), 0.5f);
}

/** Where A, B and C are, and how it is going at the one you are standing in. */
void SBWHud::PaintPoints(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const ABWPlayerCharacter* Me = Player.GetFighter();
	const int32 Us = MySide(Player);
	if (!Player.PlayerCameraManager) { return; }
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	const FVector Eye = Player.PlayerCameraManager->GetCameraLocation();
	const FRotator View = Player.PlayerCameraManager->GetCameraRotation();
	const float Focal = 960.f / FMath::Tan(FMath::DegreesToRadians(Player.PlayerCameraManager->GetFOVAngle() * 0.5f));
	const FVector2D Centre(D.Width * 0.5f, 540.f);
	for (const ABWPoint* Point : Mode->GetPoints())
	{
		if (!Point) { continue; }
		if (Me && Point->Covers(Me) && Point->GetKind() != EBWPlace::Site)
		{
			const bool bOurs = Point->GetHolder() == Me->Team;
			const bool bDone = bOurs && FMath::Abs(Point->GetGrip()) >= 1.f && !Point->IsContested();
			PointIcon(D, *Point, Us, FVector2D(Centre.X, 262.f), 22.f, 1.f, Now);
			D.Text(Point->IsContested() ? TEXT("CONTESTED") : bDone ? TEXT("HOLDING") : bOurs || Point->GetHolder() == BWTeam::None ? TEXT("TAKING") : TEXT("CLEARING"), (float)Centre.X, 288.f, 21.f, Point->IsContested() ? Danger : White, 0.5f);
			if (!bDone)
			{
				const float Grip = Point->GetGrip();
				const FLinearColor Ink = SideInk(Grip > 0.f ? BWTeam::Home : BWTeam::Away, Us);
				D.Rect((float)Centre.X - 120.f, 320.f, 240.f, 7.f, FLinearColor(0.f, 0.f, 0.f, 0.55f));
				D.Rect((float)Centre.X - 120.f, 320.f, 240.f * FMath::Abs(Grip), 7.f, FLinearColor(Ink.R, Ink.G, Ink.B, 1.f));
			}
			continue;
		}
		if (Me && Me->IsScopedIn()) { continue; }
		// Ones off to the side or behind wait at the edge of the screen.
		const FVector Local = View.UnrotateVector(Point->GetActorLocation() + FVector(0.f, 0.f, 260.f) - Eye);
		FVector2D At = Centre;
		if (Local.X > 40.f) { At += FVector2D(Local.Y / Local.X * Focal, -Local.Z / Local.X * Focal); }
		else { At += FVector2D(Local.Y >= 0.f ? 6000.f : -6000.f, 0.f); }
		At = FVector2D(FMath::Clamp(At.X, (double)D.Left + 80.0, (double)D.Right - 80.0), FMath::Clamp(At.Y, 150.0, 800.0));
		const float Alpha = FVector2D::Distance(At, Centre) < 110.f ? 0.35f : 0.9f;
		PointIcon(D, *Point, Us, At, 15.f, Alpha, Now);
		D.Text(FString::Printf(TEXT("%.0f M"), Local.Size() * 0.01f), (float)At.X, (float)At.Y + 18.f, 17.f, FLinearColor(White.R, White.G, White.B, Alpha), 0.5f, false);
	}
}

void SBWHud::PaintScore(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const TArray<ABWPlayerState*> Table = Mode->GetStandings();
	if (!Table.Num()) { return; }
	const ABWPlayerState* Mine = Player.GetPlayerState<ABWPlayerState>();
	if (Mode->Is(EBWMode::Search) || Mode->Is(EBWMode::Survival))
	{
		PaintRound(D, Player);
		return;
	}
	if (Mode->Is(EBWMode::Royale))
	{
		PaintRoyale(D, Player);
		return;
	}
	if (Mode->IsTeamGame())
	{
		PaintTeamScore(D, *Mode, MySide(Player));
		float At = D.Left + 58.f + 17.f;
		for (const ABWPoint* Point : Mode->GetPoints())
		{
			if (Point) { PointIcon(D, *Point, MySide(Player), FVector2D(At, 888.f), 16.f, 1.f, Player.GetWorld()->GetRealTimeSeconds()); }
			if (Point && Point->GetKind() == EBWPlace::Zone)
			{
				const float Left = FMath::Max(0.f, Point->GetUntil() - (float)Mode->GetServerWorldTimeSeconds());
				D.Text(FString::Printf(TEXT("MOVES IN %.0f"), Left), At + 28.f, 874.f, 24.f, Left < 10.f ? Accent : White);
			}
			At += 46.f;
		}
		return;
	}
	const int32 Rank = Table.IndexOfByPredicate([Mine](const ABWPlayerState* S) { return S == Mine; });
	const ABWPlayerState* Rival = Rank == 0 && Table.Num() > 1 ? Table[1] : Table[0];
	const int32 Limit = FMath::Max(1, Mode->GetOptions().ScoreLimit);

	const float X = D.Left + 58.f;
	const int32 Left = FMath::CeilToInt(Mode->GetTimeRemaining());
	D.Gradient(X - 58.f, 924.f, 400.f, 108.f, FLinearColor(0.f, 0.f, 0.f, 0.5f), FLinearColor(0.f, 0.f, 0.f, 0.f), true);
	D.Text(FString::Printf(TEXT("%d:%02d"), Left / 60, Left % 60), X, 930.f, 31.f, Left <= 30 && Mode->IsPlaying() ? Danger : White);
	static const TCHAR* Places[] = { TEXT("1ST"), TEXT("2ND"), TEXT("3RD") };
	D.Text(Rank >= 0 && Rank < 3 ? FString(Places[Rank]) : FString::Printf(TEXT("%dTH"), Rank + 1), X + 86.f, 930.f, 31.f, Rank == 0 ? Accent : White);

	auto Bar = [&](float Y, const FString& Name, int32 Kills, const FLinearColor& Ink)
	{
		D.Rect(X, Y, 232.f, 22.f, FLinearColor(0.f, 0.f, 0.f, 0.45f));
		D.Rect(X, Y, 232.f * FMath::Clamp((float)Kills / Limit, 0.f, 1.f), 22.f, FLinearColor(Ink.R, Ink.G, Ink.B, 0.72f));
		D.Text(Name.ToUpper(), X + 7.f, Y - 1.f, 17.f, White, 0.f, false);
		D.Text(FString::FromInt(Kills), X + 246.f, Y - 6.f, 25.f, White);
	};
	Bar(972.f, TEXT("You"), Mode->ScoreOf(Mine), Ours() * 0.6f);
	if (Rival && Rival != Mine) { Bar(1000.f, Rival->GetPlayerName(), Mode->ScoreOf(Rival), Theirs() * 0.8f); }
}

void SBWHud::PaintRadar(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWYard* Yard = ABWYard::Get(&Player);
	const APawn* Me = Player.GetPawn();
	if (!Yard || !Me || !Player.GetFighter()) { return; }

	const float Size = 236.f;
	const FVector2D Corner(D.Left + 58.f, 48.f);
	const FVector2D Centre = Corner + FVector2D(Size * 0.5f);
	const float Zoom = Size / 3600.f;		// 36 m across
	const float Yaw = FMath::DegreesToRadians(Player.GetControlRotation().Yaw);
	const FVector2D Forward(FMath::Cos(Yaw), FMath::Sin(Yaw));
	const FVector2D Side(-Forward.Y, Forward.X);
	const FVector2D Here(Me->GetActorLocation());
	auto ToRadar = [&](const FVector2D& World)
	{
		const FVector2D Delta = World - Here;
		return Centre + FVector2D(FVector2D::DotProduct(Delta, Side), -FVector2D::DotProduct(Delta, Forward)) * Zoom;
	};

	D.Rect(Corner.X, Corner.Y, Size, Size, FLinearColor(0.012f, 0.016f, 0.018f, 0.66f));
	++D.Layer;
	const FPaintGeometry Window = D.Box(Corner.X, Corner.Y, Size, Size);
	D.Out.PushClip(FSlateClippingZone(Window));

	TArray<FVector2D> Points;
	TArray<FLinearColor> Colours;
	for (const FBWMapBlock& B : Yard->Blocks)
	{
		if (FVector2D::Distance(B.Centre, Here) > 3400.f || Me->GetActorLocation().Z < B.Low || Me->GetActorLocation().Z > B.High) { continue; }
		const float A = FMath::DegreesToRadians(B.Yaw);
		const FVector2D U = FVector2D(FMath::Cos(A), FMath::Sin(A)) * B.HalfSize.X;
		const FVector2D V = FVector2D(-FMath::Sin(A), FMath::Cos(A)) * B.HalfSize.Y;
		const FVector2D P0 = ToRadar(B.Centre - U - V);
		const FVector2D P1 = ToRadar(B.Centre + U - V);
		const FVector2D P2 = ToRadar(B.Centre + U + V);
		const FVector2D P3 = ToRadar(B.Centre - U + V);
		Points.Append({ P0, P1, P2, P0, P2, P3 });
		const FLinearColor Ink = B.bTall ? FLinearColor(0.42f, 0.45f, 0.46f, 0.85f) : FLinearColor(0.24f, 0.26f, 0.27f, 0.8f);
		for (int32 i = 0; i < 6; ++i) { Colours.Add(Ink); }
	}
	if (Points.Num()) { D.Triangles(Points, Colours); }
	++D.Layer;

	auto Dot = [&](const FVector& Where, float S, const FLinearColor& Ink, bool bHold)
	{
		FVector2D At = ToRadar(FVector2D(Where));
		if (bHold)
		{
			At.X = FMath::Clamp(At.X, Corner.X + 5.f, Corner.X + Size - 5.f);
			At.Y = FMath::Clamp(At.Y, Corner.Y + 5.f, Corner.Y + Size - 5.f);
		}
		D.Rect(At.X - S * 0.5f, At.Y - S * 0.5f, S, S, Ink);
	};
	const ABWGameState* Rules = ABWGameState::Get(&Player);
	if (const ABWRing* Ring = Rules->GetRing()) { PaintRing(D, *Ring, ToRadar, Here, 2700.0, 2.5f); }
	for (const ABWQuad* Quad : Rules->GetQuads())
	{
		if (Quad && !Quad->GetDriver()) { Dot(Quad->GetActorLocation(), 8.f, Accent, false); }
	}
	for (const ABWCharacter* Mate : Rules->GetFighters())
	{
		if (Mate && Mate != Me && Mate->IsAlive() && !Mate->IsEnemyOf(Player.GetFighter())) { Dot(Mate->GetActorLocation(), 8.f, Ours(), true); }
	}

	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	for (const ABWPoint* Point : Rules->GetPoints())
	{
		if (!Point) { continue; }
		FVector2D At = ToRadar(FVector2D(Point->GetActorLocation()));
		At.X = FMath::Clamp(At.X, Corner.X + 13.f, Corner.X + Size - 13.f);
		At.Y = FMath::Clamp(At.Y, Corner.Y + 13.f, Corner.Y + Size - 13.f);
		PointIcon(D, *Point, MySide(Player), At, 9.f, 0.95f, Now);
	}
	for (const FBWRadarBlip& Blip : Player.GetFeed().Blips)
	{
		const ABWCharacter* Who = Blip.Who.Get();
		if (!Who || !Who->IsAlive()) { continue; }
		FVector2D At = ToRadar(FVector2D(Who->GetActorLocation()));
		At.X = FMath::Clamp(At.X, Corner.X + 5.f, Corner.X + Size - 5.f);
		At.Y = FMath::Clamp(At.Y, Corner.Y + 5.f, Corner.Y + Size - 5.f);
		const float Fade = 1.f - FMath::Clamp((float)(Now - Blip.Time) / 2.2f, 0.f, 1.f);
		// A diamond, where friends are squares, so that colour isn't the only difference.
		const FLinearColor Ink(Theirs().R, Theirs().G, Theirs().B, Fade);
		D.Triangles({ At + FVector2D(0.0, -6.5), At + FVector2D(6.5, 0.0), At + FVector2D(0.0, 6.5), At + FVector2D(0.0, -6.5), At + FVector2D(0.0, 6.5), At + FVector2D(-6.5, 0.0) }, { Ink });
	}
	D.Triangles({ Centre + FVector2D(0.0, -9.0), Centre + FVector2D(7.0, 8.0), Centre + FVector2D(-7.0, 8.0) }, { Ours() });
	D.Out.PopClip();

	// North tick on the frame.
	D.Rect(Corner.X, Corner.Y + Size, Size, 2.f, FLinearColor(Accent.R, Accent.G, Accent.B, 0.8f));
}

/** The whole map, over the middle of the screen. The match carries on behind it. */
void SBWHud::PaintMap(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWYard* Yard = ABWYard::Get(&Player);
	const ABWGameState* Rules = ABWGameState::Get(&Player);
	if (!Yard || !Rules || !Player.PlayerCameraManager) { return; }
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	const FVector Me = Fighter ? Fighter->GetActorLocation() : Player.PlayerCameraManager->GetCameraLocation();
	const float Yaw = FMath::DegreesToRadians(Player.PlayerCameraManager->GetCameraRotation().Yaw);

	// As big as fits, longest side across the screen.
	const FVector2D Half = Yard->HalfExtent;
	const bool bTurn = Half.Y > Half.X * 1.15f;
	const FVector2D Shape = bTurn ? FVector2D(Half.Y, Half.X) : Half;
	const FVector2D Room(D.Right - D.Left - 116.f, 830.f);
	const float Fit = (float)FMath::Min(Room.X / (Shape.X * 2.0), Room.Y / (Shape.Y * 2.0));
	const bool bPointing = Player.GetFeed().bPointing;
	const int32 Level = bPointing ? 0 : FMath::Clamp(Player.GetFeed().MapZoom, 0, 2);
	const float Zoom = Fit * (Level == 0 ? 1.f : Level == 1 ? 2.f : 4.f);
	const FVector2D Size(FMath::Min(Room.X, Shape.X * 2.0 * Zoom), FMath::Min(Room.Y, Shape.Y * 2.0 * Zoom));
	const FVector2D Corner((D.Width - Size.X) * 0.5f, 116.f + (830.f - Size.Y) * 0.5f);
	const FVector2D Centre = Corner + Size * 0.5f;
	// Seen from above: X runs to the right and Y down the screen, or a quarter turn from that.
	auto Flat = [bTurn](const FVector2D& P) { return bTurn ? FVector2D(-P.Y, P.X) : P; };
	const FVector2D Edge(FMath::Max(0.0, Shape.X - Size.X * 0.5 / Zoom), FMath::Max(0.0, Shape.Y - Size.Y * 0.5 / Zoom));
	const FVector2D Mine = Flat(FVector2D(Me));		// the view follows you, but never past the edge
	const FVector2D Focus = Level == 0 ? FVector2D::ZeroVector : FVector2D(FMath::Clamp(Mine.X, -Edge.X, Edge.X), FMath::Clamp(Mine.Y, -Edge.Y, Edge.Y));
	auto ToMap = [&](const FVector2D& World) { return Centre + (Flat(World) - Focus) * Zoom; };

	D.Rect(0.f, 0.f, D.Width, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.62f));
	++D.Layer;
	D.Rect(Corner.X, Corner.Y, Size.X, Size.Y, FLinearColor(0.020f, 0.026f, 0.029f, 0.94f));
	++D.Layer;
	const FPaintGeometry Window = D.Box(Corner.X, Corner.Y, Size.X, Size.Y);
	D.Out.PushClip(FSlateClippingZone(Window));

	// The place itself, dimmed so the marks stand out.
	const int32 MapIndex = FMath::Max(0, Player.GetCurrentMap());
	const bool bPicture = Overhead.IsValid() && !bTurn;
	if (bPicture)
	{
		const FVector2D From = Centre + (-Shape - Focus) * Zoom;
		D.Image(Overhead.Get(), From.X, From.Y, Shape.X * 2.0 * Zoom, Shape.Y * 2.0 * Zoom, 0.62f);
		++D.Layer;
	}

	// A square for every 10 metres, or 50 where there is a lot of ground.
	const float Square = Shape.X > 6000.0 ? 5000.f : 1000.f;
	const FLinearColor Rule(1.f, 1.f, 1.f, bPicture ? 0.09f : 0.05f);
	for (float At = -FMath::FloorToFloat(Shape.X / Square) * Square; At < Shape.X; At += Square) { D.Rect(Centre.X + (At - Focus.X) * Zoom, Corner.Y, 1.2f, Size.Y, Rule); }
	for (float At = -FMath::FloorToFloat(Shape.Y / Square) * Square; At < Shape.Y; At += Square) { D.Rect(Corner.X, Centre.Y + (At - Focus.Y) * Zoom, Size.X, 1.2f, Rule); }
	++D.Layer;

	// Low things first, so walls sit on top of them. Only the floor you are on.
	TArray<FVector2D> Points;
	TArray<FLinearColor> Colours;
	Points.Reserve(Yard->Blocks.Num() * 6);
	Colours.Reserve(Yard->Blocks.Num() * 6);
	for (const bool bTall : { false, true })
	{
		const FLinearColor Ink = bTall ? FLinearColor(0.36f, 0.40f, 0.41f, 0.95f) : FLinearColor(0.15f, 0.17f, 0.175f, 0.95f);
		for (const FBWMapBlock& B : Yard->Blocks)
		{
			// The picture already shows anything solid. What it lacks is the walls inside, on the floor you are on.
			if (bPicture && FMath::Min(B.HalfSize.X, B.HalfSize.Y) > 30.0) { continue; }
			if (B.bTall != bTall || Me.Z < B.Low || Me.Z > B.High) { continue; }
			const float A = FMath::DegreesToRadians(B.Yaw);
			// Nothing thinner than a line you can see.
			const float Least = 0.8f / Zoom;
			const FVector2D U = FVector2D(FMath::Cos(A), FMath::Sin(A)) * FMath::Max(B.HalfSize.X, (double)Least);
			const FVector2D V = FVector2D(-FMath::Sin(A), FMath::Cos(A)) * FMath::Max(B.HalfSize.Y, (double)Least);
			const FVector2D P0 = ToMap(B.Centre - U - V);
			const FVector2D P1 = ToMap(B.Centre + U - V);
			const FVector2D P2 = ToMap(B.Centre + U + V);
			const FVector2D P3 = ToMap(B.Centre - U + V);
			Points.Append({ P0, P1, P2, P0, P2, P3 });
			for (int32 i = 0; i < 6; ++i) { Colours.Add(Ink); }
		}
	}
	if (Points.Num()) { D.Triangles(Points, Colours); }
	++D.Layer;

	auto Diamond = [&D](const FVector2D& At, float R, const FLinearColor& Ink)
	{
		D.Triangles({ At + FVector2D(0.f, -R), At + FVector2D(R, 0.f), At + FVector2D(0.f, R), At + FVector2D(0.f, -R), At + FVector2D(0.f, R), At + FVector2D(-R, 0.f) }, { Ink });
	};
	auto Arrow = [&](const FVector2D& At, float Heading, float R, const FLinearColor& Ink)
	{
		const FVector2D Way = Flat(FVector2D(FMath::Cos(Heading), FMath::Sin(Heading)));
		const FVector2D Side(-Way.Y, Way.X);
		D.Triangles({ At + Way * R * 1.25f, At - Way * R * 0.85f + Side * R * 0.85f, At - Way * R * 0.85f - Side * R * 0.85f }, { Ink });
	};
	if (const ABWRing* Ring = Rules->GetRing()) { PaintRing(D, *Ring, ToMap, FVector2D::ZeroVector, 1.e9, 3.f); }
	const ABWPlane* Plane = Rules->GetPlane();
	if (Plane && !Plane->IsPast())
	{
		// The way it is going, and how far along it has got.
		const FVector2D Nose = ToMap(FVector2D(Plane->GetPlace()));
		D.Line(ToMap(FVector2D(Plane->GetStart())), ToMap(FVector2D(Plane->GetFinish())), FLinearColor(1.f, 1.f, 1.f, 0.55f), 2.f);
		Arrow(Nose, FMath::DegreesToRadians((float)Plane->GetWay().Rotation().Yaw), 11.f, White);
	}
	bool bRides = false;
	for (const ABWQuad* Quad : Rules->GetQuads())
	{
		if (!Quad || Quad->GetDriver()) { continue; }
		const FVector2D At = ToMap(FVector2D(Quad->GetActorLocation()));
		D.Rect(At.X - 5.f, At.Y - 5.f, 10.f, 10.f, Accent);
		bRides = true;
	}
	bool bMates = false;
	if (Fighter)
	{
		for (const ABWCharacter* Mate : Rules->GetFighters())
		{
			if (!Mate || Mate == Fighter || !Mate->IsAlive() || Mate->IsEnemyOf(Fighter)) { continue; }
			Arrow(ToMap(FVector2D(Mate->GetActorLocation())), FMath::DegreesToRadians(Mate->GetActorRotation().Yaw), 7.f, Ours() * 0.75f);
			bMates = true;
		}
	}
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	for (const FBWRadarBlip& Blip : Player.GetFeed().Blips)
	{
		const ABWCharacter* Who = Blip.Who.Get();
		if (!Who || !Who->IsAlive()) { continue; }
		const FVector2D At = ToMap(FVector2D(Who->GetActorLocation()));
		Diamond(At, 8.f, FLinearColor(Theirs().R, Theirs().G, Theirs().B, 1.f - FMath::Clamp((float)(Now - Blip.Time) / 2.2f, 0.f, 1.f)));
	}
	TArray<FVector> Marks;
	if (const ABWStory* Story = Rules->GetStory()) { Story->GetMarkers(Marks); }
	for (const FVector& Mark : Marks) { Diamond(ToMap(FVector2D(Mark)), 12.f, Accent); }
	for (const ABWPoint* Point : Rules->GetPoints())
	{
		if (Point) { PointIcon(D, *Point, MySide(Player), ToMap(FVector2D(Point->GetActorLocation())), 14.f, 1.f, Now); }
	}

	// Where the bombs would fall, or are about to.
	auto Bombs = [&](const FVector& Target, const FVector& Way, const FLinearColor& Ink)
	{
		const float Reach = FMath::Max(5.f, 430.f * Zoom);
		for (int32 i = 0; i < ABWAirstrike::Bombs; ++i)
		{
			const FVector2D At = ToMap(FVector2D(ABWAirstrike::BombAt(Target, Way, i)));
			TArray<FVector2D> Rim;
			for (int32 k = 0; k < 20; ++k)
			{
				const float A = UE_TWO_PI * k / 20.f;
				const float B = UE_TWO_PI * (k + 1) / 20.f;
				Rim.Append({ At, At + FVector2D(FMath::Cos(A), FMath::Sin(A)) * Reach, At + FVector2D(FMath::Cos(B), FMath::Sin(B)) * Reach });
			}
			D.Triangles(Rim, { FLinearColor(Ink.R, Ink.G, Ink.B, Ink.A * 0.35f) });
			D.Rect((float)At.X - 2.5f, (float)At.Y - 2.5f, 5.f, 5.f, Ink);
		}
	};
	if (const ABWAirstrike* Coming = Rules->GetStrike()) { Bombs(Coming->GetTarget(), Coming->GetActorForwardVector(), FLinearColor(Danger.R, Danger.G, Danger.B, 0.9f)); }
	if (bPointing)
	{
		const FVector Target(Player.GetFeed().Pointer.X, Player.GetFeed().Pointer.Y, Me.Z);
		FVector Way = (Target - Me).GetSafeNormal2D();
		if (Way.IsNearlyZero()) { Way = FVector::ForwardVector; }
		Bombs(Target, Way, FLinearColor(1.f, 0.62f, 0.12f, 1.f));
		const FVector2D At = ToMap(FVector2D(Target));
		D.Rect((float)At.X - 26.f, (float)At.Y - 1.f, 18.f, 2.f, White);
		D.Rect((float)At.X + 8.f, (float)At.Y - 1.f, 18.f, 2.f, White);
		D.Rect((float)At.X - 1.f, (float)At.Y - 26.f, 2.f, 18.f, White);
		D.Rect((float)At.X - 1.f, (float)At.Y + 8.f, 2.f, 18.f, White);
	}
	for (const ABWDrone* Drone : Rules->GetDrones())
	{
		if (!Drone) { continue; }
		const ABWCharacter* Sender = Drone->GetCaller();
		const bool bTheirs = Fighter && Sender && Sender->IsEnemyOf(Fighter);
		Diamond(ToMap(FVector2D(Drone->GetActorLocation())), 6.f, bTheirs ? Theirs() : Ours());
	}

	// You, and what is in front of you.
	const FVector2D Here = ToMap(FVector2D(Me));
	const float Reach = 110.f;
	auto Ray = [&](float Off) { return Here + Flat(FVector2D(FMath::Cos(Yaw + Off), FMath::Sin(Yaw + Off))) * Reach; };
	const FLinearColor Lit(1.f, 1.f, 1.f, 0.20f);
	const FLinearColor Gone(1.f, 1.f, 1.f, 0.f);
	D.Triangles({ Here, Ray(-0.7f), Ray(0.f), Here, Ray(0.f), Ray(0.7f) }, { Lit, Gone, Gone, Lit, Gone, Gone });
	++D.Layer;
	Arrow(Here, Yaw, 13.f, FLinearColor(0.f, 0.f, 0.f, 0.8f));
	Arrow(Here, Yaw, 10.f, White);
	D.Out.PopClip();
	++D.Layer;

	// Frame, name and what the marks mean.
	const FLinearColor Frame(1.f, 1.f, 1.f, 0.22f);
	D.Rect(Corner.X, Corner.Y, Size.X, 1.5f, Frame);
	D.Rect(Corner.X, Corner.Y + Size.Y - 1.5f, Size.X, 1.5f, Frame);
	D.Rect(Corner.X, Corner.Y, 1.5f, Size.Y, Frame);
	D.Rect(Corner.X + Size.X - 1.5f, Corner.Y, 1.5f, Size.Y, Frame);
	D.Text(FBWData::Map(MapIndex).Name, Corner.X, Corner.Y - 62.f, 46.f, White);
	D.Text(FString::Printf(TEXT("%dX     ONE SQUARE IS %.0f M"), Level == 0 ? 1 : Level == 1 ? 2 : 4, Square * 0.01f), Corner.X + Size.X, Corner.Y - 34.f, 20.f, Dim, 1.f, false);

	const float Y = Corner.Y + Size.Y + 14.f;
	float X = Corner.X;
	auto Key = [&](const TCHAR* Name, const FLinearColor& Ink)
	{
		D.Rect(X, Y + 7.f, 12.f, 12.f, Ink);
		D.Text(Name, X + 20.f, Y, 20.f, Dim, 0.f, false);
		X += 48.f + (float)D.Measure(Name, 20.f, false).X;
	};
	Key(TEXT("YOU"), White);
	if (bMates) { Key(TEXT("YOUR TEAM"), Ours()); }
	Key(Rules->GetUavTime(Player.GetPlayerState<ABWPlayerState>()) > 0.f ? TEXT("ENEMY") : TEXT("GUNFIRE"), Theirs());
	if (bRides) { Key(TEXT("VEHICLE"), Accent); }
	if (Marks.Num()) { Key(TEXT("OBJECTIVE"), Accent); }
	if (Rules->GetRing())
	{
		Key(TEXT("THE RING"), Accent);
		Key(TEXT("WHERE IT STOPS"), White);
	}
	if (bPointing)
	{
		D.Text(TEXT("WHERE DO YOU WANT IT?"), Corner.X + Size.X * 0.5f, Corner.Y - 54.f, 34.f, Accent, 0.5f);
		D.Text(Player.IsUsingGamepad() ? TEXT("RT  DROP IT THERE      LT  KEEP IT FOR LATER") : TEXT("LEFT CLICK  DROP IT THERE      RIGHT CLICK  KEEP IT FOR LATER"), Corner.X + Size.X, Y, 20.f, White, 1.f, false);
		return;
	}
	D.Text(Player.IsUsingGamepad() ? TEXT("Y  ZOOM      VIEW  CLOSE") : TEXT("WHEEL  ZOOM      M  CLOSE"), Corner.X + Size.X, Y, 20.f, Dim, 1.f, false);
}

static const TCHAR* CauseName(EBWCause Cause, EBWWeapon Weapon)
{
	switch (Cause)
	{
	case EBWCause::Quad: return TEXT("Run over");
	case EBWCause::Grenade: return TEXT("Grenade");
	case EBWCause::Vehicle: return TEXT("Vehicle blast");
	case EBWCause::Semtex: return TEXT("Semtex");
	case EBWCause::Mine: return TEXT("Mine");
	case EBWCause::Fire: return TEXT("Molotov");
	case EBWCause::Fall: return TEXT("Overboard");
	case EBWCause::Melee: return FBWData::Weapon(Weapon).bBlade ? TEXT("Knife") : TEXT("Melee");
	case EBWCause::Airstrike: return TEXT("Airstrike");
	case EBWCause::Drone: return TEXT("Drone");
	case EBWCause::Rocket: return TEXT("Rocket");
	case EBWCause::Knife: return TEXT("Throwing knife");
	case EBWCause::Bomb: return TEXT("Bomb");
	case EBWCause::Turned: return TEXT("Infected");
	case EBWCause::Ring: return TEXT("The ring");
	default: return FBWData::Weapon(Weapon).AssetName;
	}
}

void SBWHud::PaintFeed(FBWDraw& D, const ABWPlayerController& Player) const
{
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	float Y = 54.f;
	const TArray<FBWKillEntry>& Kills = Player.GetFeed().Kills;
	for (int32 i = Kills.Num() - 1; i >= 0; --i)
	{
		const FBWKillEntry& K = Kills[i];
		const float Fade = 1.f - FMath::Clamp((float)(Now - K.Time) - 5.f, 0.f, 1.f);
		const FString Gun = FString::Printf(TEXT("  [%s%s]  "), CauseName(K.Cause, K.Weapon), K.bHeadshot ? TEXT(" HEAD") : TEXT(""));
		const float Size = 21.f;
		const float WV = (float)D.Measure(K.Victim, Size).X;
		const float WG = (float)D.Measure(Gun, Size * 0.86f, false).X;
		const float WK = (float)D.Measure(K.Killer, Size).X;
		const float Right = D.Right - 58.f;
		const FLinearColor Mine(Ours().R, Ours().G, Ours().B, Fade);
		const FLinearColor Other(White.R, White.G, White.B, Fade * 0.9f);
		const int32 Us = MySide(Player);
		auto Ink = [&](bool bMe, int32 Team) { return bMe ? Mine : Team == Us ? FLinearColor(Ours().R, Ours().G, Ours().B, Fade * 0.85f) : Team != BWTeam::None ? FLinearColor(Theirs().R, Theirs().G, Theirs().B, Fade * 0.95f) : Other; };
		D.Rect(Right - WV - WG - WK - 14.f, Y - 1.f, WV + WG + WK + 24.f, 29.f, FLinearColor(0.f, 0.f, 0.f, (K.bPlayerKiller || K.bPlayerVictim ? 0.62f : 0.34f) * Fade));
		D.Text(K.Victim, Right, Y, Size, Ink(K.bPlayerVictim, K.VictimTeam), 1.f);
		D.Text(Gun, Right - WV, Y + 2.f, Size * 0.86f, FLinearColor(Dim.R, Dim.G, Dim.B, Fade), 1.f, false);
		D.Text(K.Killer, Right - WV - WG, Y, Size, Ink(K.bPlayerKiller, K.KillerTeam), 1.f);
		Y += 33.f;
	}
}

void SBWHud::PaintNames(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const ABWPlayerCharacter* Me = Player.GetFighter();
	if ((!Mode->IsTeamGame() && !Mode->IsRange()) || Me->IsScopedIn()) { return; }
	const FVector Eye = Player.PlayerCameraManager->GetCameraLocation();
	const FRotator View = Player.PlayerCameraManager->GetCameraRotation();
	const float Focal = 960.f / FMath::Tan(FMath::DegreesToRadians(Player.PlayerCameraManager->GetFOVAngle() * 0.5f));
	for (const ABWCharacter* Mate : Mode->GetFighters())
	{
		if (!Mate || Mate == Me || !Mate->IsAlive() || Mate->IsEnemyOf(Me)) { continue; }
		const FVector Local = View.UnrotateVector(Mate->GetEyeLocation() + FVector(0.f, 0.f, 34.f) - Eye);
		if (Local.X < 60.f) { continue; }
		const FVector2D At(D.Width * 0.5f + Local.Y / Local.X * Focal, 540.f - Local.Z / Local.X * Focal);
		if (At.X < 0.f || At.X > D.Width || At.Y < 0.f || At.Y > 1080.f) { continue; }
		const float Distance = Local.Size();
		const bool bLooking = FVector2D::Distance(At, FVector2D(D.Width * 0.5f, 540.f)) < 170.f;
		const float Strong = bLooking ? 0.95f : FMath::GetMappedRangeValueClamped(FVector2D(800.f, 5000.f), FVector2D(0.85f, 0.45f), Distance);
		const bool bDown = Mate->IsDown();
		const FLinearColor Ink = bDown ? FLinearColor(Accent.R, Accent.G, Accent.B, 0.95f) : FLinearColor(Ours().R, Ours().G, Ours().B, Strong);
		if (bDown)
		{
			// A cross, and how long there is.
			D.Rect((float)At.X - 3.f, (float)At.Y - 20.f, 6.f, 20.f, Ink);
			D.Rect((float)At.X - 10.f, (float)At.Y - 13.f, 20.f, 6.f, Ink);
			D.Text(FString::Printf(TEXT("%.0f"), Mate->GetTimeToHelp()), (float)At.X, (float)At.Y + 2.f, 20.f, Ink, 0.5f);
			if (Mate->GetPlayerState()) { D.Text(Mate->GetPlayerState()->GetPlayerName(), (float)At.X, (float)At.Y - 46.f, 19.f, Ink, 0.5f, false); }
			continue;
		}
		D.Triangles({ At + FVector2D(-7.0, -9.0), At + FVector2D(7.0, -9.0), At }, { Ink });
		if (bLooking || Distance < 1500.f)
		{
			const APlayerState* State = Mate->GetPlayerState();
			if (State) { D.Text(State->GetPlayerName(), At.X, At.Y - 34.f, 19.f, Ink, 0.5f, false); }
		}
	}
}

/** A small picture of each piece of equipment. R is half its height, more or less. */
static void GearIcon(FBWDraw& D, EBWGear Kind, const FVector2D& At, float R, const FLinearColor& Ink)
{
	auto Disc = [&](const FVector2D& C, float X, float Y)
	{
		TArray<FVector2D> Points;
		const int32 Sides = 18;
		for (int32 i = 0; i < Sides; ++i)
		{
			const float A0 = UE_TWO_PI * i / Sides;
			const float A1 = UE_TWO_PI * (i + 1) / Sides;
			Points.Append({ C, C + FVector2D(FMath::Cos(A0) * X, FMath::Sin(A0) * Y), C + FVector2D(FMath::Cos(A1) * X, FMath::Sin(A1) * Y) });
		}
		D.Triangles(Points, { Ink });
	};
	const FLinearColor Cut(0.02f, 0.02f, 0.02f, Ink.A * 0.75f);
	switch (Kind)
	{
	case EBWGear::Semtex:
		D.Rect(At.X - R * 0.72f, At.Y - R * 1.2f, R * 1.44f, R * 2.4f, Ink);
		D.Rect(At.X - R * 0.72f, At.Y - R * 0.72f, R * 1.44f, R * 0.22f, Cut);
		D.Rect(At.X - R * 0.72f, At.Y + R * 0.52f, R * 1.44f, R * 0.22f, Cut);
		break;
	case EBWGear::Molotov:
		D.Rect(At.X - R * 0.6f, At.Y - R * 0.3f, R * 1.2f, R * 1.7f, Ink);
		D.Triangles({ At + FVector2D(-R * 0.6f, -R * 0.3f), At + FVector2D(R * 0.6f, -R * 0.3f), At + FVector2D(0.f, -R * 1.15f) }, { Ink });
		D.Rect(At.X - R * 0.22f, At.Y - R * 1.25f, R * 0.44f, R * 0.8f, Ink);
		D.Triangles({ At + FVector2D(-R * 0.36f, -R * 1.3f), At + FVector2D(R * 0.36f, -R * 1.3f), At + FVector2D(R * 0.1f, -R * 2.1f) }, { FLinearColor(1.f, 0.55f, 0.15f, Ink.A) });
		break;
	case EBWGear::Mine:
		Disc(At + FVector2D(0.f, R * 0.35f), R * 1.25f, R * 0.62f);
		Disc(At + FVector2D(0.f, -R * 0.2f), R * 0.62f, R * 0.42f);
		D.Rect(At.X - R * 1.25f, At.Y + R * 0.28f, R * 2.5f, R * 0.14f, Cut);
		break;
	case EBWGear::Flash:
	case EBWGear::Stun:
		D.Rect(At.X - R * 0.58f, At.Y - R * 0.75f, R * 1.16f, R * 2.05f, Ink);
		D.Rect(At.X - R * 0.26f, At.Y - R * 1.35f, R * 0.52f, R * 0.6f, Ink);
		D.Line(At + FVector2D(R * 0.15f, -R * 1.3f), At + FVector2D(R * 0.95f, -R * 0.3f), Ink, R * 0.22f);
		if (Kind == EBWGear::Flash)
		{
			for (int32 i = 0; i < 4; ++i) { D.Rect(At.X - R * 0.34f + (i % 2) * R * 0.44f, At.Y - R * 0.35f + (i / 2) * R * 0.9f, R * 0.24f, R * 0.36f, Cut); }
		}
		else
		{
			D.Rect(At.X - R * 0.58f, At.Y - R * 0.35f, R * 1.16f, R * 0.22f, Cut);
			D.Rect(At.X - R * 0.58f, At.Y + R * 0.75f, R * 1.16f, R * 0.22f, Cut);
		}
		break;
	case EBWGear::Smoke:
		D.Rect((float)At.X - R * 0.45f, (float)At.Y - R * 0.55f, R * 0.9f, R * 1.55f, Ink);
		D.Rect((float)At.X - R * 0.22f, (float)At.Y - R * 0.95f, R * 0.62f, R * 0.3f, Ink);
		D.Rect((float)At.X - R * 0.45f, (float)At.Y - R * 0.12f, R * 0.9f, R * 0.22f, Cut);
		D.Rect((float)At.X - R * 0.45f, (float)At.Y + R * 0.28f, R * 0.9f, R * 0.22f, Cut);
		break;
	case EBWGear::Knife:
		D.Triangles({ At + FVector2D(R * 0.95, -R * 1.45), At + FVector2D(-R * 0.35, -R * 0.35), At + FVector2D(R * 0.05, R * 0.15) }, { Ink });
		D.Line(At + FVector2D(-R * 0.55, -R * 0.15), At + FVector2D(R * 0.2, R * 0.45), Ink, R * 0.24f);
		D.Line(At + FVector2D(-R * 0.15, R * 0.1), At + FVector2D(-R * 0.85, R * 1.3), Ink, R * 0.42f);
		break;
	case EBWGear::Stim:
		D.Rect(At.X - R * 0.36f, At.Y - R * 0.7f, R * 0.72f, R * 1.9f, Ink);
		D.Rect(At.X - R * 0.09f, At.Y - R * 1.5f, R * 0.18f, R * 0.8f, Ink);
		D.Rect(At.X - R * 0.6f, At.Y + R * 1.15f, R * 1.2f, R * 0.22f, Ink);
		D.Rect(At.X - R * 0.36f, At.Y - R * 0.1f, R * 0.72f, R * 0.16f, Cut);
		break;
	default:
		Disc(At, R, R * 1.12f);
		D.Rect(At.X - R * 0.34f, At.Y - R * 1.62f, R * 0.68f, R * 0.7f, Ink);
		D.Line(At + FVector2D(R * 0.2, -R * 1.5), At + FVector2D(R * 1.15, -R * 0.55), Ink, R * 0.26f);
		break;
	}
}

void SBWHud::PaintGrenades(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const FVector2D Centre(D.Width * 0.5f, 540.f);
	if (!Fighter->IsRiding())
	{
		float X = D.Right - 72.f;
		for (int32 Slot = 0; Slot < BWSlot::Count; ++Slot)
		{
			const EBWGear Kind = Fighter->GetGear(Slot);
			const int32 Full = FBWData::Gear(Kind).Carried;
			for (int32 i = 0; i < Full; ++i)
			{
				GearIcon(D, Kind, FVector2D(X, 908.f), 9.f, i < Fighter->GetGearLeft(Slot) ? White : FLinearColor(1.f, 1.f, 1.f, 0.16f));
				X -= 30.f;
			}
			const bool bPad = Player.IsUsingGamepad();
			D.Text(Slot == BWSlot::Lethal ? (bPad ? TEXT("RB") : TEXT("G")) : (bPad ? TEXT("LB") : TEXT("E")), X + 8.f, 895.f, 20.f, Dim, 1.f, false);
			X -= bPad ? 48.f : 38.f;
		}
	}

	// The fuse burning down in your own hand.
	const float Cook = Fighter->GetCookTime();
	if (Cook > 0.f)
	{
		const float Left = FMath::Clamp(1.f - Cook / FBWData::Gear(Fighter->GetGearInHand()).Fuse, 0.f, 1.f);
		const FLinearColor Ink = Left < 0.4f ? Danger : White;
		D.Rect(Centre.X - 70.f, 584.f, 140.f, 5.f, FLinearColor(0.f, 0.f, 0.f, 0.5f));
		D.Rect(Centre.X - 70.f, 584.f, 140.f * Left, 5.f, Ink);
		GearIcon(D, Fighter->GetGearInHand(), FVector2D(Centre.X, 612.f), 9.f, Ink);
	}
	if (Player.GetWorld()->GetTimeSeconds() - Fighter->GetStuckTime() < 2.2f) { D.Text(TEXT("STUCK"), Centre.X, 420.f, 58.f, Danger, 0.5f); }

	// Live ones near enough to hurt: an icon on a ring round the middle, on the side it is on. Mines keep quiet.
	const FVector Eye = Player.PlayerCameraManager->GetCameraLocation();
	const float Yaw = Player.PlayerCameraManager->GetCameraRotation().Yaw;
	const float Beat = 0.75f + 0.25f * FMath::Sin((float)Player.GetWorld()->GetRealTimeSeconds() * 16.f);
	for (const ABWGrenade* Grenade : Mode->GetGrenades())
	{
		const ABWCharacter* Thrower = Grenade ? Grenade->GetThrower() : nullptr;
		if (!Grenade || Grenade->GetKind() == EBWGear::Mine || Grenade->GetKind() == EBWGear::Knife || (Thrower && Thrower != Fighter && !Thrower->IsEnemyOf(Fighter))) { continue; }
		const FVector To = Grenade->GetActorLocation() - Eye;
		const float Distance = To.Size();
		if (Distance > 900.f) { continue; }
		const float A = FMath::DegreesToRadians(FRotator::NormalizeAxis(To.Rotation().Yaw - Yaw)) - UE_HALF_PI;
		const FVector2D Way(FMath::Cos(A), FMath::Sin(A));
		const FVector2D Side(-Way.Y, Way.X);
		const FVector2D At = Centre + Way * 168.f;
		const bool bSoft = FBWData::Gear(Grenade->GetKind()).Slot == BWSlot::Tactical;
		const FLinearColor Ink = bSoft ? FLinearColor(0.95f, 0.95f, 0.90f, Distance < 420.f ? Beat : 0.8f) : FLinearColor(1.f, 0.30f, 0.12f, Distance < 420.f ? Beat : 0.8f);
		GearIcon(D, Grenade->GetKind(), At, 13.f, Ink);
		D.Triangles({ At + Way * 42.f, At + Way * 28.f + Side * 9.f, At + Way * 28.f - Side * 9.f }, { Ink });
	}
	for (const ABWDrone* Drone : Mode->GetDrones())
	{
		const ABWCharacter* Sender = Drone ? Drone->GetCaller() : nullptr;
		if (!Drone || (Sender && !Sender->IsEnemyOf(Fighter))) { continue; }
		const FVector To = Drone->GetActorLocation() - Eye;
		const float Distance = (float)To.Size();
		if (Distance > 1600.f) { continue; }
		const float A = FMath::DegreesToRadians(FRotator::NormalizeAxis((float)To.Rotation().Yaw - Yaw)) - UE_HALF_PI;
		const FVector2D Way(FMath::Cos(A), FMath::Sin(A));
		const FVector2D Side(-Way.Y, Way.X);
		const FVector2D At = Centre + Way * 168.f;
		const FLinearColor Ink(1.f, 0.30f, 0.12f, Distance < 700.f ? Beat : 0.8f);
		// Four rotors and a body.
		for (const FVector2D& Arm : { FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0), FVector2D(1.0, -1.0), FVector2D(-1.0, -1.0) })
		{
			D.Line(At, At + Arm * 9.f, Ink, 2.f);
			D.Rect((float)(At.X + Arm.X * 10.f) - 5.f, (float)(At.Y + Arm.Y * 10.f) - 1.5f, 10.f, 3.f, Ink);
		}
		D.Rect((float)At.X - 4.f, (float)At.Y - 4.f, 8.f, 8.f, Ink);
		D.Triangles({ At + Way * 42.f, At + Way * 28.f + Side * 9.f, At + Way * 28.f - Side * 9.f }, { Ink });
	}
}

/** What a flash, a stun or a stim does to your sight. Drawn under the score but over everything in the world. */
void SBWHud::PaintSenses(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	const float Blind = Fighter->GetBlindness();
	if (Blind > 0.01f) { D.Rect(0.f, 0.f, D.Width, 1080.f, FLinearColor(1.f, 1.f, 0.985f, FMath::Pow(Blind, 0.7f))); }
	// Inside a cloud of smoke you see smoke.
	const ABWGameState* Rules = ABWGameState::Get(&Player);
	const float Smoke = Player.PlayerCameraManager ? Rules->GetSmokeAt(Player.PlayerCameraManager->GetCameraLocation()) : 0.f;
	if (Smoke > 0.01f) { D.Rect(0.f, 0.f, D.Width, 1080.f, FLinearColor(0.30f, 0.31f, 0.32f, 0.80f * Smoke)); }
	const float Stun = Fighter->GetStun();
	if (Stun > 0.01f)
	{
		const float Wave = 0.8f + 0.2f * FMath::Sin((float)Player.GetWorld()->GetRealTimeSeconds() * 5.f);
		const FLinearColor In(0.f, 0.f, 0.f, 0.78f * Stun * Wave);
		const FLinearColor None(0.f, 0.f, 0.f, 0.f);
		D.Rect(0.f, 0.f, D.Width, 1080.f, FLinearColor(0.32f, 0.33f, 0.34f, 0.16f * Stun));
		D.Gradient(0.f, 0.f, D.Width * 0.38f, 1080.f, In, None, true);
		D.Gradient(D.Width * 0.62f, 0.f, D.Width * 0.38f, 1080.f, None, In, true);
		D.Gradient(0.f, 0.f, D.Width, 330.f, In, None, false);
		D.Gradient(0.f, 750.f, D.Width, 330.f, None, In, false);
	}
	const float Stim = Fighter->GetStimFlash();
	if (Stim > 0.02f)
	{
		const FLinearColor In(0.30f, 0.85f, 0.75f, 0.30f * Stim);
		const FLinearColor None(0.30f, 0.85f, 0.75f, 0.f);
		D.Gradient(0.f, 0.f, D.Width * 0.22f, 1080.f, In, None, true);
		D.Gradient(D.Width * 0.78f, 0.f, D.Width * 0.22f, 1080.f, None, In, true);
	}
}

void SBWHud::PaintRiding(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	const bool bPad = Player.IsUsingGamepad();
	if (Fighter->IsAboard())
	{
		// The gun has the corner, so this goes under the middle.
		const bool bFree = !Fighter->GetQuad()->GetDriver();
		D.Text(bPad ? (bFree ? TEXT("D-PAD UP  GET OFF      B  TAKE THE WHEEL") : TEXT("D-PAD UP  GET OFF")) : (bFree ? TEXT("F  GET OFF      C  TAKE THE WHEEL") : TEXT("F  GET OFF")), D.Width * 0.5f, 1022.f, 20.f, Dim, 0.5f, false);
	}
	else if (const ABWQuad* Quad = Fighter->GetQuad())
	{
		const float Right = D.Right - 58.f;
		const float Fast = FMath::Clamp(Quad->GetSpeed() / Quad->GetTopSpeed(), 0.f, 1.f);
		D.Gradient(Right - 340.f, 922.f, 398.f, 110.f, FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.5f), true);
		D.Text(TEXT("KM/H"), Right, 962.f, 24.f, Dim, 1.f, false);
		D.Text(FString::Printf(TEXT("%.0f"), Quad->GetSpeed() * 0.036f), Right - 64.f, 926.f, 70.f, White, 1.f);
		D.Rect(Right - 230.f, 1010.f, 230.f, 5.f, FLinearColor(1.f, 1.f, 1.f, 0.16f));
		D.Rect(Right - 230.f, 1010.f, 230.f * Fast, 5.f, Quad->GetSpeed() > 680.f ? Danger : White);		// red once it is fast enough to kill
		D.Text(bPad ? TEXT("D-PAD UP  GET OFF") : TEXT("F  GET OFF"), Right, 1022.f, 18.f, Dim, 1.f, false);
	}
	else if (const ABWQuad* Near = Player.GetFeed().Use == EBWUse::None ? Player.GetQuadInReach() : nullptr)
	{
		D.Text(FString::Printf(TEXT("%s  %s"), bPad ? TEXT("D-PAD UP") : TEXT("F"), Near->GetDriver() ? TEXT("RIDE ALONG") : Near->GetSpec().bAstride ? TEXT("RIDE") : TEXT("DRIVE")), D.Width * 0.5f, 632.f, 25.f, White, 0.5f);
	}
}

void SBWHud::PaintStory(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const ABWStory* Story = Mode->GetStory();
	const FBWMission* Mission = Story ? Story->GetMission() : nullptr;
	if (!Mission) { return; }
	const float Middle = D.Width * 0.5f;
	const FBWObjective* Goal = Story->GetObjective();

	// The title comes up over black, then clears.
	if (Mode->GetPhase() == EBWMatchPhase::Countdown)
	{
		const float Left = Mode->GetCountdown();
		D.Rect(0.f, 0.f, D.Width, 1080.f, FLinearColor(0.f, 0.f, 0.f, FMath::Clamp(Left / 1.2f, 0.f, 1.f)));
		++D.Layer;
		D.Alpha = FMath::Clamp(Left / 0.6f, 0.f, 1.f);
		D.Text(FString::Printf(TEXT("MISSION %d"), Story->GetMissionIndex() + 1), Middle, 392.f, 26.f, Accent, 0.5f);
		D.Text(Mission->Title, Middle, 424.f, 96.f, White, 0.5f);
		D.Text(Mission->Where, Middle, 552.f, 27.f, Dim, 0.5f, false);
		D.Alpha = 1.f;
		return;
	}

	// What to do, under the radar.
	if (Goal && !Story->IsComplete())
	{
		const float X = D.Left + 58.f;
		float Y = 306.f;
		const float Fresh = FMath::Clamp(1.f - Story->SinceObjective() / 1.6f, 0.f, 1.f);
		const TArray<FString> Rows = D.Wrap(Goal->Text, 25.f, 330.f);
		const float Progress = Story->GetProgress();
		D.Gradient(D.Left, Y - 8.f, 430.f, 44.f + Rows.Num() * 31.f + (Progress >= 0.f ? 20.f : 0.f), FLinearColor(0.f, 0.f, 0.f, 0.55f), FLinearColor(0.f, 0.f, 0.f, 0.f), true);
		D.Rect(X - 14.f, Y, 4.f, 26.f + Rows.Num() * 31.f, FMath::Lerp(Accent, White, Fresh));
		D.Text(TEXT("OBJECTIVE"), X, Y - 4.f, 18.f, Accent);
		Y += 20.f;
		for (const FString& Row : Rows)
		{
			D.Text(Row, X, Y, 25.f, White);
			Y += 31.f;
		}
		if (Progress >= 0.f)
		{
			D.Rect(X, Y + 8.f, 260.f, 7.f, FLinearColor(1.f, 1.f, 1.f, 0.16f));
			D.Rect(X, Y + 8.f, 260.f * Progress, 7.f, Accent);
		}
		else if (Goal->Goal == EBWGoal::Clear)
		{
			const int32 Left = Story->CountEnemies();
			if (Left > 0 && Left <= 5) { D.Text(FString::Printf(TEXT("%d LEFT"), Left), X, Y + 1.f, 21.f, Dim); }
		}
	}
	if (Story->SinceCheckpoint() < 2.6f)
	{
		const float Show = FMath::Clamp(2.6f - Story->SinceCheckpoint(), 0.f, 1.f);
		D.Text(TEXT("CHECKPOINT"), Middle, 96.f, 26.f, FLinearColor(White.R, White.G, White.B, Show), 0.5f);
	}

	// Where to go. Markers for things off to the side wait at the edge of the screen.
	TArray<FVector> Marks;
	Story->GetMarkers(Marks);
	const ABWPlayerCharacter* Me = Player.GetFighter();
	if (Me && !Me->IsScopedIn() && Player.PlayerCameraManager)
	{
		const FVector Eye = Player.PlayerCameraManager->GetCameraLocation();
		const FRotator View = Player.PlayerCameraManager->GetCameraRotation();
		const float Focal = 960.f / FMath::Tan(FMath::DegreesToRadians(Player.PlayerCameraManager->GetFOVAngle() * 0.5f));
		const FVector2D Centre(Middle, 540.f);
		for (const FVector& Mark : Marks)
		{
			const FVector Local = View.UnrotateVector(Mark - Eye);
			FVector2D At = Centre;
			bool bEdge = false;
			if (Local.X > 40.f) { At += FVector2D(Local.Y / Local.X * Focal, -Local.Z / Local.X * Focal); }
			else
			{
				At += FVector2D(Local.Y >= 0.f ? 3000.f : -3000.f, 0.f);
				bEdge = true;
			}
			const FVector2D Kept(FMath::Clamp(At.X, 90.0, D.Width - 90.0), FMath::Clamp(At.Y, 120.0, 860.0));
			bEdge |= !Kept.Equals(At, 1.0);
			At = Kept;
			const bool bInTheWay = FVector2D::Distance(At, Centre) < 90.f;
			const FLinearColor Ink(Accent.R, Accent.G, Accent.B, bInTheWay ? 0.35f : bEdge ? 0.7f : 0.95f);
			const float R = 11.f;
			D.Triangles({ At + FVector2D(0.f, -R), At + FVector2D(R, 0.f), At + FVector2D(0.f, R), At + FVector2D(0.f, -R), At + FVector2D(0.f, R), At + FVector2D(-R, 0.f) }, { Ink });
			D.Text(FString::Printf(TEXT("%.0f M"), Local.Size() * 0.01f), At.X, At.Y + 14.f, 19.f, FLinearColor(White.R, White.G, White.B, Ink.A), 0.5f, false);
		}
	}

	if (Goal && Story->CanUse())
	{
		const FString Prompt = FString::Printf(TEXT("HOLD %s  %s"), Player.IsUsingGamepad() ? TEXT("D-PAD UP") : TEXT("F"), Goal->Verb.IsEmpty() ? TEXT("USE") : *Goal->Verb.ToUpper());
		D.Text(Prompt, Middle, 632.f, 27.f, White, 0.5f);
		D.Rect(Middle - 130.f, 672.f, 260.f, 7.f, FLinearColor(0.f, 0.f, 0.f, 0.5f));
		D.Rect(Middle - 130.f, 672.f, 260.f * FMath::Max(0.f, Story->GetProgress()), 7.f, Accent);
	}

	// Whoever is talking.
	if (const FBWLine* Line = Story->GetLine())
	{
		const TArray<FString> Rows = D.Wrap(Line->Text, 28.f, 860.f, false);
		float Y = 900.f - Rows.Num() * 35.f;
		float Widest = D.Measure(Line->Who, 21.f).X;
		for (const FString& Row : Rows) { Widest = FMath::Max(Widest, (float)D.Measure(Row, 28.f, false).X); }
		D.Rect(Middle - Widest * 0.5f - 22.f, Y - 34.f, Widest + 44.f, Rows.Num() * 35.f + 44.f, FLinearColor(0.f, 0.f, 0.f, 0.52f));
		D.Text(Line->Who, Middle, Y - 30.f, 21.f, Accent, 0.5f);
		for (const FString& Row : Rows)
		{
			D.Text(Row, Middle, Y - 2.f, 28.f, White, 0.5f, false);
			Y += 35.f;
		}
	}
}

/** What a run of kills has earned, and how far off the next one is. */
void SBWHud::PaintRewards(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const ABWPlayerState* State = Player.GetPlayerState<ABWPlayerState>();
	const ABWPlayerCharacter* Fighter = Player.GetFighter();
	if (!State || !Fighter) { return; }
	static const TCHAR* const Keys[] = { TEXT("Z"), TEXT("X"), TEXT("V") };
	static const TCHAR* const PadKeys[] = { TEXT("D-PAD R"), TEXT("D-PAD L"), TEXT("D-PAD D") };
	const float Right = D.Right - 58.f;
	const float Uav = Mode->GetUavTime(State);
	float Y = 846.f;
	for (int32 i = 0; i < (int32)EBWReward::Count; ++i)
	{
		const EBWReward Reward = (EBWReward)i;
		const int32 Cost = Mode->CostOf(Reward);
		if (Cost <= 0) { continue; }
		const int32 Held = State->Held[i];
		const bool bReady = Held > 0;
		const FLinearColor Ink = bReady ? Accent : FLinearColor(Dim.R, Dim.G, Dim.B, 0.75f);
		const FString Name = Held > 1 ? FString::Printf(TEXT("%s  X%d"), FBWData::Reward(Reward).Short, Held) : FString(FBWData::Reward(Reward).Short);
		D.Text(Name, Right, Y - 4.f, 21.f, Ink, 1.f, bReady);
		// One tick for each kill it takes.
		const float Wide = (float)D.Measure(Name, 21.f, bReady).X;
		float X = Right - FMath::Max(Wide, 74.f) - 14.f;
		if (bReady) { D.Text(Player.IsUsingGamepad() ? PadKeys[i] : Keys[i], X, Y - 4.f, 21.f, White, 1.f); }
		else
		{
			for (int32 k = Cost - 1; k >= 0; --k)
			{
				X -= 8.f;
				D.Rect(X, Y + 3.f, 5.f, 13.f, k < State->Run ? White : FLinearColor(1.f, 1.f, 1.f, 0.18f));
			}
		}
		if (Reward == EBWReward::Uav && Uav > 0.f) { D.Rect(Right - 74.f, Y + 21.f, 74.f * FMath::Clamp(Uav / 25.f, 0.f, 1.f), 3.f, Ours()); }
		Y -= 31.f;
	}
}

/** News: something ready, something taken, something on its way. */
void SBWHud::PaintNotices(FBWDraw& D, const ABWPlayerController& Player) const
{
	const double Now = Player.GetWorld()->GetRealTimeSeconds();
	const TArray<FBWNotice>& All = Player.GetFeed().Notices;
	float Y = 118.f;
	for (int32 i = All.Num() - 1; i >= 0; --i)
	{
		const FBWNotice& N = All[i];
		const float Age = (float)(Now - N.Time);
		const float Fade = FMath::Clamp(Age / 0.12f, 0.f, 1.f) * FMath::Clamp((3.6f - Age) / 0.6f, 0.f, 1.f);
		const FLinearColor Tone = N.Tone == EBWTone::Good ? Ours() : N.Tone == EBWTone::Bad ? Danger : White;
		const float Size = i == All.Num() - 1 ? 32.f : 24.f;
		const float Wide = (float)FMath::Max(D.Measure(N.Line, Size).X, N.Sub.IsEmpty() ? 0.0 : D.Measure(N.Sub, 20.f, false).X) + 56.f;
		const float Tall = Size * 1.35f + (N.Sub.IsEmpty() ? 6.f : 30.f);
		D.Rect(D.Width * 0.5f - Wide * 0.5f, Y, Wide, Tall, FLinearColor(0.f, 0.f, 0.f, 0.48f * Fade));
		D.Rect(D.Width * 0.5f - Wide * 0.5f, Y, 4.f, Tall, FLinearColor(Tone.R, Tone.G, Tone.B, Fade));
		D.Text(N.Line, D.Width * 0.5f, Y + 1.f, Size, FLinearColor(Tone.R, Tone.G, Tone.B, Fade), 0.5f);
		if (!N.Sub.IsEmpty()) { D.Text(N.Sub, D.Width * 0.5f, Y + Size * 1.25f, 20.f, FLinearColor(White.R, White.G, White.B, Fade * 0.85f), 0.5f, false); }
		Y += Tall + 6.f;
	}
}

/** The firing range: how the last shot did, and the sensitivity, which can be changed on the spot. */
void SBWHud::PaintRange(FBWDraw& D, const ABWPlayerController& Player) const
{
	const FBWHudFeed& Feed = Player.GetFeed();
	const UBWSettings* Settings = UBWSettings::Get();
	if (!Settings) { return; }
	const bool bPad = Player.IsUsingGamepad();
	const float X = D.Left + 58.f;
	D.Gradient(D.Left, 772.f, 470.f, 264.f, FLinearColor(0.f, 0.f, 0.f, 0.55f), FLinearColor(0.f, 0.f, 0.f, 0.f), true);
	D.Text(TEXT("SENSITIVITY"), X, 782.f, 20.f, Accent);
	auto Tune = [&](float Y, const TCHAR* Name, float Number, const TCHAR* Keys, bool bChosen)
	{
		D.Text(Name, X, Y, 25.f, bChosen ? White : Dim, 0.f, false);
		D.Text(FString::Printf(TEXT("%.2f"), Number), X + 250.f, Y - 2.f, 27.f, bChosen ? White : Dim, 1.f);
		D.Text(Keys, X + 272.f, Y + 3.f, 19.f, Dim, 0.f, false);
	};
	Tune(810.f, bPad ? TEXT("Controller") : TEXT("Mouse"), bPad ? Settings->PadSensitivity : Settings->MouseSensitivity, bPad ? (Feed.TuneRow == 0 ? TEXT("D-PAD LEFT / RIGHT") : TEXT("D-PAD DOWN")) : TEXT("[  AND  ]"), !bPad || Feed.TuneRow == 0);
	Tune(842.f, TEXT("While aiming"), Settings->AimSensitivity, bPad ? (Feed.TuneRow == 1 ? TEXT("D-PAD LEFT / RIGHT") : TEXT("D-PAD DOWN")) : TEXT("-  AND  ="), !bPad || Feed.TuneRow == 1);
	D.Text(TEXT("TARGETS"), X, 890.f, 20.f, Accent);
	D.Text(FString::Printf(TEXT("%d down      %d of %d shots on      %.0f%%"), Feed.PlatesDown, Feed.PlateHits, Feed.Shots, Feed.Shots ? 100.f * FMath::Min(Feed.PlateHits, Feed.Shots) / Feed.Shots : 0.f), X, 916.f, 25.f, White, 0.f, false);
	D.Text(bPad ? TEXT("Y  next gun      MENU  leave") : TEXT("1 TO 0 OR WHEEL  any gun      ESC  leave"), X, 962.f, 20.f, Dim, 0.f, false);

	const float Since = (float)(Player.GetWorld()->GetRealTimeSeconds() - Feed.PlateTime);
	if (Since < 1.6f)
	{
		const float Fade = FMath::Clamp((1.6f - Since) / 0.5f, 0.f, 1.f);
		const FLinearColor Ink = Feed.bPlateHead ? FLinearColor(1.f, 0.72f, 0.18f, Fade) : FLinearColor(1.f, 1.f, 1.f, Fade);
		D.Text(FString::Printf(TEXT("%.0f"), Feed.PlateDamage), D.Width * 0.5f + 46.f, 492.f, 34.f, Ink);
		D.Text(FString::Printf(TEXT("%.0f M%s"), Feed.PlateRange * 0.01f, Feed.bPlateHead ? TEXT("  HEAD") : TEXT("")), D.Width * 0.5f + 46.f, 530.f, 19.f, FLinearColor(Dim.R, Dim.G, Dim.B, Fade), 0.f, false);
	}
}

void SBWHud::PaintDeath(FBWDraw& D, const ABWPlayerController& Player) const
{
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	const FBWHudFeed& Feed = Player.GetFeed();
	D.Gradient(0.f, 760.f, D.Width, 320.f, FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.72f), false);
	const EBWCause Cause = Feed.KilledCause;
	const TCHAR* Nobody = TEXT("AN EXPLODING VEHICLE");
	const TCHAR* How = FBWData::Weapon(Feed.KilledWith).DisplayName;
	switch (Cause)
	{
	case EBWCause::Quad: Nobody = TEXT("A RUNAWAY VEHICLE"); How = TEXT("RUN OVER"); break;
	case EBWCause::Grenade: Nobody = TEXT("YOUR OWN GRENADE"); How = TEXT("FRAG GRENADE"); break;
	case EBWCause::Semtex: Nobody = TEXT("YOUR OWN SEMTEX"); How = TEXT("SEMTEX"); break;
	case EBWCause::Mine: Nobody = TEXT("YOUR OWN MINE"); How = TEXT("PROXIMITY MINE"); break;
	case EBWCause::Fire: Nobody = TEXT("YOUR OWN FIRE"); How = TEXT("MOLOTOV"); break;
	case EBWCause::Fall: Nobody = TEXT("YOU WENT OVER THE EDGE"); How = TEXT("OVER THE EDGE"); break;
	case EBWCause::Vehicle: How = TEXT("EXPLODING VEHICLE"); break;
	case EBWCause::Melee: How = TEXT("MELEE"); break;
	case EBWCause::Airstrike: Nobody = TEXT("YOUR OWN AIRSTRIKE"); How = TEXT("AIRSTRIKE"); break;
	case EBWCause::Drone: Nobody = TEXT("YOUR OWN DRONE"); How = TEXT("HUNTER DRONE"); break;
	case EBWCause::Rocket: Nobody = TEXT("YOUR OWN ROCKET"); How = TEXT("ROCKET"); break;
	case EBWCause::Knife: How = TEXT("THROWING KNIFE"); break;
	case EBWCause::Bomb: Nobody = TEXT("THE BOMB"); break;
	case EBWCause::Turned: Nobody = TEXT("YOU ARE INFECTED"); break;
	case EBWCause::Ring: Nobody = TEXT("YOU WERE LEFT OUTSIDE THE RING"); break;
	default: break;
	}
	const TCHAR* Verb = TEXT("BLOWN UP BY");
	switch (Cause)
	{
	case EBWCause::Quad: Verb = TEXT("RUN OVER BY"); break;
	case EBWCause::Bullet: case EBWCause::Melee: case EBWCause::Knife: Verb = TEXT("ELIMINATED BY"); break;
	case EBWCause::Fire: Verb = TEXT("BURNED BY"); break;
	case EBWCause::Fall: Verb = Feed.KilledBy.IsEmpty() ? TEXT("") : TEXT("SENT OVER BY"); break;
	case EBWCause::Turned: case EBWCause::Ring: Verb = TEXT(""); break;
	default: break;
	}
	D.Text(Verb, D.Width * 0.5f, 806.f, 22.f, Danger, 0.5f);
	D.Text(Feed.KilledBy.IsEmpty() ? FString(Nobody) : Feed.KilledBy.ToUpper(), D.Width * 0.5f, 828.f, 50.f, White, 0.5f);
	if (!Feed.KilledBy.IsEmpty()) { D.Text(FString::Printf(TEXT("%s%s"), How, Feed.bKilledByHead ? TEXT("  /  HEADSHOT") : TEXT("")), D.Width * 0.5f, 890.f, 21.f, Dim, 0.5f, false); }
	const float Wait = Player.GetRespawnRemaining();
	if (Mode->Is(EBWMode::Royale))
	{
		const ABWPlayerState* State = Player.GetPlayerState<ABWPlayerState>();
		if (State && State->Finish > 0) { D.Text(FString::Printf(TEXT("YOU CAME %s OF %d"), *Ordinal(State->Finish), Mode->GetStandings().Num()), D.Width * 0.5f, 922.f, 34.f, Accent, 0.5f); }
		return;
	}
	if (Feed.bOut)
	{
		D.Text(Mode->Is(EBWMode::Search) ? TEXT("Out until the next round") : TEXT("Back when this wave is over"), D.Width * 0.5f, 926.f, 25.f, White, 0.5f, false);
		return;
	}
	D.Text(FString::Printf(TEXT("Back in %.1f"), Wait), D.Width * 0.5f, 926.f, 25.f, White, 0.5f, false);
	const float Full = FMath::Max(0.1f, Mode->GetOptions().RespawnDelay);
	D.Rect(D.Width * 0.5f - 130.f, 966.f, 260.f, 3.f, FLinearColor(1.f, 1.f, 1.f, 0.16f));
	D.Rect(D.Width * 0.5f - 130.f, 966.f, 260.f * FMath::Clamp(1.f - Wait / Full, 0.f, 1.f), 3.f, Accent);
}

void SBWHud::PaintStandings(FBWDraw& D, const ABWPlayerController& Player, float X, float Y, float W, float MaxHeight)
{
	const ABWGameState* Mode = ABWGameState::Get(&Player);
	if (!Mode) { return; }
	const TArray<ABWPlayerState*> All = Mode->GetStandings();
	const bool bTeams = Mode->IsTeamGame();
	const float Heads = bTeams ? 104.f : 30.f;
	const float Row = FMath::Clamp((MaxHeight - Heads) / FMath::Max(1, All.Num()), 24.f, 44.f);
	const float Letter = FMath::Min(24.f, Row * 0.55f);
	const float Pad = (Row - 2.f - Letter * 1.2f) * 0.5f;
	const float ColK = X + W - 330.f;
	const float ColD = X + W - 230.f;
	const float ColR = X + W - 130.f;
	const float ColS = X + W - 26.f;
	D.Text(TEXT("OPERATOR"), X + 64.f, Y, 18.f, Dim, 0.f, false);
	D.Text(TEXT("KILLS"), ColK, Y, 18.f, Dim, 1.f, false);
	D.Text(TEXT("DEATHS"), ColD, Y, 18.f, Dim, 1.f, false);
	D.Text(TEXT("K/D"), ColR, Y, 18.f, Dim, 1.f, false);
	D.Text(Mode->Is(EBWMode::Royale) ? TEXT("CAME") : Mode->IsDomination() || Mode->Is(EBWMode::Hardpoint) ? TEXT("TAKEN") : Mode->Is(EBWMode::Search) ? TEXT("BOMBS") : Mode->Is(EBWMode::Survival) ? TEXT("HELPED") : Mode->IsGunGame() ? TEXT("GUN") : TEXT("STREAK"), ColS, Y, 18.f, Dim, 1.f, false);
	Y += 28.f;

	auto Table = [&](int32 Team, const FLinearColor& Side)
	{
		int32 Rank = 0;
		for (const ABWPlayerState* S : All)
		{
			if (bTeams && S->Team != Team) { continue; }
			++Rank;
			const bool bMe = S == Player.GetPlayerState<ABWPlayerState>();
			D.Rect(X, Y, W, Row - 2.f, bMe ? FLinearColor(Ours().R * 0.22f, Ours().G * 0.22f, Ours().B * 0.22f, 0.86f) : FLinearColor(0.012f, 0.014f, 0.016f, Rank % 2 ? 0.80f : 0.66f));
			if (bMe || bTeams) { D.Rect(X, Y, 4.f, Row - 2.f, bMe ? Ours() : Side); }
			D.Text(FString::FromInt(Rank), X + 38.f, Y + Pad, Letter, Rank == 1 ? Accent : Dim, 1.f);
			D.Text(S->GetPlayerName(), X + 64.f, Y + Pad, Letter, White);
			D.Text(FString::FromInt(S->Kills), ColK, Y + Pad, Letter, White, 1.f);
			D.Text(FString::FromInt(S->Deaths), ColD, Y + Pad, Letter, White, 1.f, false);
			D.Text(FString::Printf(TEXT("%.2f"), S->Deaths ? (float)S->Kills / S->Deaths : (float)S->Kills), ColR, Y + Pad, Letter, White, 1.f, false);
			D.Text(Mode->Is(EBWMode::Royale) ? (S->Finish > 0 ? Ordinal(S->Finish) : FString(TEXT("-"))) : FString::FromInt(Mode->IsDomination() || Mode->Is(EBWMode::Hardpoint) || Mode->Is(EBWMode::Search) || Mode->Is(EBWMode::Survival) ? S->Captures : Mode->IsGunGame() ? FMath::Min(S->Rung + 1, Mode->GetOptions().ScoreLimit) : S->BestStreak), ColS, Y + Pad, Letter, White, 1.f, false);
			Y += Row;
		}
	};
	if (!bTeams)
	{
		Table(BWTeam::None, White);
		return;
	}
	const int32 Us = MySide(Player);
	if (Mode->Is(EBWMode::Survival))
	{
		Y += 8.f;
		Table(BWTeam::Home, Ours() * 0.7f);		// the others don't stay long enough to be worth a table
		return;
	}
	for (const int32 Team : { Us, Us == BWTeam::Home ? BWTeam::Away : BWTeam::Home })
	{
		const FLinearColor Side = Team == Us ? Ours() * 0.7f : Theirs() * 0.9f;
		D.Text(Mode->TeamName(Team), X, Y + 2.f, 25.f, FLinearColor(Side.R, Side.G, Side.B, 1.f));
		D.Text(FString::FromInt(Mode->GetTeamScore(Team)), ColK, Y + 2.f, 25.f, FLinearColor(Side.R, Side.G, Side.B, 1.f), 1.f);
		Y += 36.f;
		Table(Team, Side);
	}
}
