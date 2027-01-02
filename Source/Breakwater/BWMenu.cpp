#include "BWMenu.h"
#include "BWAssets.h"
#include "BWCareer.h"
#include "BWDraw.h"
#include "BWGameState.h"
#include "BWHud.h"
#include "BWOnline.h"
#include "BWPlayerController.h"
#include "BWSettings.h"
#include "BWSpeedTest.h"
#include "BWStory.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformApplicationMisc.h"
#include "HAL/PlatformMisc.h"
#include "HAL/PlatformProcess.h"
#include "Kismet/KismetSystemLibrary.h"
#include "Misc/Paths.h"

using namespace BWColour;

static constexpr float ListLeft = 120.f;
static constexpr float ListWidth = 620.f;
static constexpr float BarLeft = ListLeft + 290.f;
static constexpr float BarWidth = 158.f;

/** The arrows either side of a value. They stay put while the value changes, so the same one can be clicked again and again. */
static constexpr float ArrowRight = ListLeft + ListWidth - 40.f;
static float ArrowLeft(bool bSlider) { return bSlider ? BarLeft + BarWidth + 26.f : BarLeft - 6.f; }

/** The next number along in a list. It stops at the ends, so turning something down never brings back the most it can be. */
static int32 NextAlong(const TArray<int32>& Choices, int32 Now, int32 Way)
{
	const int32 Here = FMath::Max(0, Choices.IndexOfByKey(Now));
	return Choices[FMath::Clamp(Here + Way, 0, Choices.Num() - 1)];
}

void SBWMenu::Construct(const FArguments& InArgs)
{
	Owner = InArgs._Owner;
	SetVisibility(EVisibility::Collapsed);
	SetCanTick(false);
	ForceVolatile(true);
	LoadPictures();
}

void SBWMenu::LoadPictures()
{
	for (const FBWMapInfo& Map : FBWData::Maps())
	{
		Pictures.Add(BWLoadPicture(FString(TEXT("Map_")) + Map.Level));
	}
}

void SBWMenu::Open(EBWMenuPage InPage)
{
	Parent = InPage;
	SetVisibility(EVisibility::Visible);
	Go(InPage);
	UBWSettings* S = UBWSettings::Get();
	if (InPage == EBWMenuPage::Main && S && !S->bSeenBasics)
	{
		// Once, for somebody who has never played.
		S->bSeenBasics = true;
		bFirst = true;
		Go(EBWMenuPage::Basics);
	}
}

void SBWMenu::Close()
{
	SetVisibility(EVisibility::Collapsed);
	if (UBWSettings* Settings = UBWSettings::Get()) { Settings->SaveSettings(); }
}

void SBWMenu::Go(EBWMenuPage InPage, bool bUp)
{
	Kept.Add(Page, Selected);
	bSure = false;
	if (InPage == EBWMenuPage::Display && Page != EBWMenuPage::Display)
	{
		if (const UBWSettings* S = UBWSettings::Get())
		{
			WantedWay = S->GetFullscreenMode();
			Sizes = S->GetSizes(WantedWay);
			WantedSize = S->GetScreenResolution();
			WantedSize = NearestSize();
		}
	}
	Page = InPage;
	Selected = 0;
	Dragging = INDEX_NONE;
	OpenedAt = FPlatformTime::Seconds();
	Build();
	if (bUp && Kept.Contains(Page)) { Selected = FMath::Clamp(Kept[Page], 0, FMath::Max(0, Items.Num() - 1)); }
}

FIntPoint SBWMenu::NearestSize() const
{
	const UBWSettings* S = UBWSettings::Get();
	if (Sizes.Contains(WantedSize) || !S) { return WantedSize; }
	return Sizes.Contains(S->GetNativeSize()) ? S->GetNativeSize() : Sizes.Num() ? Sizes.Last() : WantedSize;
}

void SBWMenu::TryScreen()
{
	UBWSettings* S = UBWSettings::Get();
	if (!S || (WantedWay == S->GetFullscreenMode() && WantedSize == S->GetScreenResolution())) { return; }
	LastWay = S->GetFullscreenMode();
	LastSize = S->GetScreenResolution();
	S->ChangeScreen(WantedWay, WantedSize);
	Go(EBWMenuPage::Keep);
	KeepUntil = FPlatformTime::Seconds() + 15.0;
}

void SBWMenu::KeepScreen(bool bKeep)
{
	UBWSettings* S = UBWSettings::Get();
	if (!S) { return; }
	if (!bKeep) { S->ChangeScreen(LastWay, LastSize); }
	S->ConfirmVideoMode();
	S->SaveSettings();
	Go(EBWMenuPage::Display, true);
}

void SBWMenu::Update()
{
	if (Page == EBWMenuPage::Joining && GetVisibility() == EVisibility::Visible && Owner.IsValid())
	{
		// The engine would wait a good deal longer than anybody wants to.
		if (Owner->IsGuest() && Owner->GetJoinTime() > 90.f)
		{
			FBWOnline::News = TEXT("The host went to another map and didn't come back.");
			Owner->LeaveMatch();
		}
		else if (!Owner->IsGuest() && Owner->GetJoinTime() > 25.f)
		{
			Owner->StopJoining(TEXT("Nobody answered. Check the address, that they are hosting, and that their firewall lets the game through."));
		}
	}
	if ((Page != EBWMenuPage::Keep && Page != EBWMenuPage::Display) || GetVisibility() != EVisibility::Visible) { return; }
	if (Page == EBWMenuPage::Keep && FPlatformTime::Seconds() > KeepUntil) { KeepScreen(false); }		// nobody answered, so perhaps nobody can see it
	// Changing the screen can take the keyboard away from us for a moment.
	if (FSlateApplication::IsInitialized() && FSlateApplication::Get().IsActive() && !HasAnyUserFocus().IsSet()) { FSlateApplication::Get().SetAllUserFocus(AsShared(), EFocusCause::SetDirectly); }
}

void SBWMenu::Back()
{
	if (Page == EBWMenuPage::Keep)
	{
		KeepScreen(false);
		return;
	}
	if (Page == Parent)
	{
		if (Page == EBWMenuPage::Pause && Owner.IsValid()) { Owner->Resume(); }
		return;
	}
	if (UBWSettings* Settings = UBWSettings::Get()) { Settings->SaveSettings(); }
	const EBWMenuPage Up = Above();
	bFirst = false;
	Go(Up, true);
	Click(false);
}

EBWMenuPage SBWMenu::Above() const
{
	switch (Page)
	{
	case EBWMenuPage::Buttons: return EBWMenuPage::Controls;
	case EBWMenuPage::Speed: return EBWMenuPage::Graphics;
	case EBWMenuPage::Basics: return bFirst ? Parent : EBWMenuPage::Options;
	case EBWMenuPage::Gameplay:
	case EBWMenuPage::Controls:
	case EBWMenuPage::Graphics:
	case EBWMenuPage::Display:
	case EBWMenuPage::Audio: return EBWMenuPage::Options;
	default: return Parent;
	}
}

void SBWMenu::Rebuild()
{
	const int32 Here = Selected;
	Build();
	Selected = FMath::Clamp(Here, 0, FMath::Max(0, Items.Num() - 1));
}

void SBWMenu::Build()
{
	Items.Reset();
	UBWSettings* S = UBWSettings::Get();
	ABWPlayerController* Player = Owner.Get();
	if (!S || !Player) { return; }

	auto Button = [this](const TCHAR* Label, const TCHAR* Hint, TFunction<void()> Do) { Items.Add({ Label, Hint, nullptr, MoveTemp(Do), nullptr }); };
	auto Option = [this](const TCHAR* Label, const TCHAR* Hint, TFunction<FString()> Value, TFunction<void(int32)> Change) { Items.Add({ Label, Hint, MoveTemp(Value), nullptr, MoveTemp(Change) }); };
	auto Toggle = [&Option](const TCHAR* Label, const TCHAR* Hint, bool* Flag) { Option(Label, Hint, [Flag] { return FString(*Flag ? TEXT("ON") : TEXT("OFF")); }, [Flag](int32) { *Flag = !*Flag; }); };
	// A number with a bar you can drag. Wide ranges are spread out so that doubling covers the same distance anywhere on the bar, and the steps grow to match.
	auto Slider = [this, &Option](const TCHAR* Label, const TCHAR* Hint, float* Number, float Min, float Max, float Step, const TCHAR* Format, TFunction<void()> Then = nullptr)
	{
		const FString Pattern = Format;
		const bool bWide = Min > 0.f && Max / Min > 30.f;
		auto StepAt = [bWide, Step](float At) { return !bWide || At < 1.99f ? Step : At < 4.99f ? Step * 2.f : Step * 10.f; };
		auto Set = [Number, Min, Max, StepAt, Then](float To)
		{
			const float Each = StepAt(To);
			const float Before = *Number;
			*Number = FMath::Clamp(FMath::RoundToFloat(To / Each) * Each, Min, Max);
			if (Then && *Number != Before) { Then(); }
		};
		Option(Label, Hint, [Number, Pattern] { return Pattern == TEXT("%") ? FString::Printf(TEXT("%.0f%%"), *Number * 100.f) : Pattern == TEXT("d") ? FString::Printf(TEXT("%.0f"), *Number) : FString::Printf(TEXT("%.2f"), *Number); },
			[Number, Set, StepAt](int32 Way) { Set(*Number + Way * StepAt(*Number + Way * 0.02f)); });
		Items.Last().Filled = [Number, Min, Max, bWide] { return FMath::Clamp(bWide ? FMath::Loge(*Number / Min) / FMath::Loge(Max / Min) : (*Number - Min) / (Max - Min), 0.f, 1.f); };
		Items.Last().Fill = [Set, Min, Max, bWide](float To) { Set(bWide ? Min * FMath::Pow(Max / Min, To) : Min + (Max - Min) * To); };
	};

	auto Guns = [&Option, S]
	{
		// You carry two different guns, so each row steps over whatever the other one holds.
		auto Step = [](EBWWeapon& Mine, EBWWeapon Other, int32 Way)
		{
			const int32 Count = BWGuns::Choice;
			do { Mine = (EBWWeapon)(((int32)Mine + Way + Count) % Count); } while (Mine == Other);
		};
		Option(TEXT("Weapon"), TEXT(""), [S] { return FString(FBWData::Weapon(S->Loadout).DisplayName); }, [S, Step](int32 Way) { Step(S->Loadout, S->Sidearm, Way); });
		Option(TEXT("Second weapon"), TEXT(""), [S] { return FString(FBWData::Weapon(S->Sidearm).DisplayName); }, [S, Step](int32 Way) { Step(S->Sidearm, S->Loadout, Way); });
		Option(TEXT("Lethal"), TEXT(""), [S] { return FString(FBWData::Gear(S->Lethal).DisplayName); }, [S](int32 Way) { S->Lethal = FBWData::NextGear(S->Lethal, Way); });
		Option(TEXT("Tactical"), TEXT(""), [S] { return FString(FBWData::Gear(S->Tactical).DisplayName); }, [S](int32 Way) { S->Tactical = FBWData::NextGear(S->Tactical, Way); });
	};

	// ---- The rows that describe a match. The front page and the one for playing with friends share them.
	const bool bOnline = Player->IsOnline() || Page == EBWMenuPage::Online;
	auto ModeRow = [this, &Option, S, bOnline]
	{
		Option(TEXT("Mode"), TEXT(""), [S] { return FString(FBWData::Mode(S->Mode).Name); }, [this, S, bOnline](int32 Way)
		{
			EBWMode Next = S->Mode;
			do { Next = FBWData::NextMode(Next, Way); } while (bOnline && !FBWOnline::CanPlay(Next));
			S->PickMode(Next);		// which may mean a different map
			Rebuild();		// the rows below depend on it
		});
	};
	auto MapRow = [&Option, S]
	{
		if (S->Mode != EBWMode::Story) { S->PickMode(S->Mode); }		// only the maps this mode is for
		Option(TEXT("Map"), S->Mode == EBWMode::Royale ? TEXT("Battle royale has maps of its own, big enough to get lost in.") : TEXT(""), [S] { return FString(FBWData::Map(S->Map).Name); }, [S](int32 Way) { S->StepMap(Way); });
	};
	auto SkillRow = [&Option, S]
	{
		Option(TEXT("Bot skill"), TEXT("Changes how fast they react, how well they aim and how hard they hit."), [S] { return FString(FBWData::Skill(S->Difficulty).Name); }, [S](int32 Way) { S->Difficulty = (EBWDifficulty)FMath::Clamp((int32)S->Difficulty + Way, 0, (int32)EBWDifficulty::Count - 1); });
	};
	const bool bTwoSides = S->Mode == EBWMode::TeamDeathmatch || S->Mode == EBWMode::Domination || S->Mode == EBWMode::Hardpoint || S->Mode == EBWMode::Search;
	auto SizeRows = [&Option, S, bOnline, bTwoSides]
	{
		if (S->Mode == EBWMode::Survival) { Option(TEXT("Squad"), bOnline ? TEXT("How many of you there are, friends included. Bots fill the rest. The waves grow to match.") : TEXT("How many of you there are, counting you. Bots fill the rest. The waves grow to match."), [S] { return FString::FromInt(S->SquadSize); }, [S](int32 Way) { S->SquadSize = FMath::Clamp(S->SquadSize + Way, 1, 6); }); }
		if (bTwoSides)
		{
			Option(TEXT("Team size"), bOnline ? TEXT("Players on each side, friends included. Bots fill the rest.") : TEXT("Players on each side, counting you. Bots fill the rest. Fewer is easier on a laptop."), [S] { const int32 Size = FBWData::Map(S->Map).bBig ? S->BigTeamSize : S->TeamSize; return FString::Printf(TEXT("%d V %d"), Size, Size); }, [S](int32 Way)
			{
				if (FBWData::Map(S->Map).bBig) { S->BigTeamSize = FMath::Clamp(S->BigTeamSize + Way, 2, 12); }
				else { S->TeamSize = FMath::Clamp(S->TeamSize + Way, 2, 6); }
			});
			if (S->Mode == EBWMode::Hardpoint) { Option(TEXT("Score to win"), TEXT("One for every second your side has the place to itself. The match also ends after ten minutes."), [S] { return FString::FromInt(S->ZoneScoreLimit); }, [S](int32 Way) { S->ZoneScoreLimit = FMath::Clamp(S->ZoneScoreLimit + Way * 25, 50, 300); }); }
			else if (S->Mode == EBWMode::Search) { Option(TEXT("Rounds to win"), TEXT("The two sides swap over every two rounds."), [S] { return FString::FromInt(S->RoundLimit); }, [S](int32 Way) { S->RoundLimit = FMath::Clamp(S->RoundLimit + Way, 2, 6); }); }
			else if (S->Mode == EBWMode::Domination) { Option(TEXT("Score to win"), TEXT("One for each place you hold, every four seconds. The match also ends after ten minutes."), [S] { return FString::FromInt(S->PointScoreLimit); }, [S](int32 Way) { S->PointScoreLimit = FMath::Clamp(S->PointScoreLimit + Way * 25, 50, 300); }); }
			else { Option(TEXT("Score to win"), TEXT("Team eliminations. The match also ends after ten minutes."), [S] { return FString::FromInt(S->TeamScoreLimit); }, [S](int32 Way) { S->TeamScoreLimit = FMath::Clamp(S->TeamScoreLimit + Way * 5, 10, 150); }); }
		}
		else if (S->Mode == EBWMode::FreeForAll || S->Mode == EBWMode::GunGame || S->Mode == EBWMode::Infected)
		{
			Option(TEXT("Opponents"), S->Mode == EBWMode::Infected ? TEXT("Everybody else in the match. One of you turns first, and it spreads from there.") : bOnline ? TEXT("Everybody you are up against. Each friend who joins takes the place of a bot.") : TEXT("Bots in the match. Fewer is easier on a laptop."), [S] { return FString::FromInt(FBWData::Map(S->Map).bBig ? S->BigBotCount : S->BotCount); }, [S](int32 Way)
			{
				if (FBWData::Map(S->Map).bBig) { S->BigBotCount = FMath::Clamp(S->BigBotCount + Way, 1, 23); }
				else { S->BotCount = FMath::Clamp(S->BotCount + Way, 1, 11); }
			});
			if (S->Mode == EBWMode::FreeForAll) { Option(TEXT("Score to win"), TEXT("The match also ends after ten minutes."), [S] { return FString::FromInt(S->ScoreLimit); }, [S](int32 Way) { S->ScoreLimit = FMath::Clamp(S->ScoreLimit + Way * 5, 5, 100); }); }
		}
	};
	auto RoyaleRow = [&Option, S, bOnline]
	{
		if (S->Mode != EBWMode::Royale) { return; }
		Option(TEXT("Opponents"), bOnline ? TEXT("Everybody you are up against. Each friend who joins takes a bot's place. Nobody is on your side.") : TEXT("Everybody you are up against. Fewer is easier on a laptop."), [S] { return FString::FromInt(S->RoyaleBots); }, [S](int32 Way) { S->RoyaleBots = FMath::Clamp(S->RoyaleBots + Way * 5, 9, 39); });
	};
	auto SidesRow = [&Option, S, bTwoSides]
	{
		if (bTwoSides) { Option(TEXT("Friends"), TEXT("All on one side against bots, or shared out between the two."), [S] { return FString(S->bSplitFriends ? TEXT("SPLIT UP") : TEXT("ON ONE SIDE")); }, [S](int32) { S->bSplitFriends = !S->bSplitFriends; }); }
	};
	auto RewardsRow = [&Toggle, S]
	{
		if (S->Mode == EBWMode::Survival) { Toggle(TEXT("Killstreaks"), TEXT("The usual rewards, for three times as many in a row."), &S->bRewards); }
		else if (S->Mode == EBWMode::FreeForAll || S->Mode == EBWMode::TeamDeathmatch || S->Mode == EBWMode::Domination || S->Mode == EBWMode::Hardpoint) { Toggle(TEXT("Killstreaks"), TEXT("3 in a row earns a UAV, 5 an airstrike, 7 a set of hunter drones. Bots earn them too."), &S->bRewards); }
	};
	auto SkyRow = [&Option, S]
	{
		if (S->Mode == EBWMode::Story || S->Mode == EBWMode::Range) { return; }
		Option(TEXT("Conditions"), TEXT("The map as it was made, or at night, in the rain, or both. Bots see less in the dark too. Rain is more work for the graphics card."), [S] { return FString(FBWData::SkyName(S->Sky)); }, [S](int32 Way) { S->Sky = (EBWSky)(((int32)S->Sky + Way + (int32)EBWSky::Count) % (int32)EBWSky::Count); });
	};
	auto Typed = [this](const TCHAR* Label, const TCHAR* Hint, FString* Text, int32 Longest)
	{
		Items.Add({ Label, Hint, [this, Text] { return *Text + (Typing() == Text && FMath::Fmod(FPlatformTime::Seconds(), 1.0) < 0.55 ? TEXT("_") : TEXT(" ")); }, nullptr, nullptr });
		Items.Last().Text = Text;
		Items.Last().Longest = Longest;
	};

	const ABWGameState* Match = ABWGameState::Get(Player);
	const EBWMode Playing = Match && Match->GetPhase() != EBWMatchPhase::Menu ? Match->GetOptions().Mode : S->Mode;		// which is up to the host

	switch (Page)
	{
	case EBWMenuPage::Main:
	case EBWMenuPage::Match:
		Button(TEXT("DEPLOY"), S->Mode == EBWMode::Story ? TEXT("Start the mission.") : bOnline ? TEXT("Start the match. Everybody who has joined comes along.") : TEXT("Start the match."), [Player]
		{
			FBWOnline::News.Reset();
			Player->StartMatch();
		});
		ModeRow();
		if (S->Mode == EBWMode::Story)
		{
			const int32 Open = FMath::Clamp(S->MissionsOpen, 1, FMath::Max(1, FBWStoryBook::Get().Missions.Num()));
			S->Mission = FMath::Clamp(S->Mission, 0, Open - 1);
			Option(TEXT("Mission"), Open < FBWStoryBook::Get().Missions.Num() ? TEXT("Finish one to open the next.") : TEXT("All of them are open."),
				[S] { const FBWMission* M = FBWStoryBook::Mission(S->Mission); return M ? FString::Printf(TEXT("%d  %s"), S->Mission + 1, *M->Title) : FString(TEXT("NONE")); },
				[S, Open](int32 Way) { S->Mission = (S->Mission + Way + Open) % Open; });
		}
		else if (S->Mode != EBWMode::Range) { MapRow(); }
		SkyRow();
		if (S->Mode != EBWMode::GunGame && S->Mode != EBWMode::Royale) { Guns(); }		// you find your own there
		if (S->Mode != EBWMode::Range) { SkillRow(); }
		SizeRows();
		RoyaleRow();
		if (bOnline) { SidesRow(); }
		RewardsRow();
		if (Player->IsOnline()) { Button(TEXT("Stop hosting"), TEXT("Closes the match to friends and sends anybody who has joined home."), [Player] { Player->StopHosting(); }); }
		else { Button(TEXT("Play with friends"), TEXT("Host a match for them, or join theirs."), [this] { Go(EBWMenuPage::Online); }); }
		Button(TEXT("Career"), TEXT("Your eliminations so far, on each map and with each gun."), [this] { Go(EBWMenuPage::Career); });
		Button(TEXT("Options"), TEXT("Gameplay, controls, graphics, display and audio."), [this] { Go(EBWMenuPage::Options); });
		Button(TEXT("Quit"), TEXT("Back to the desktop."), [Player] { UKismetSystemLibrary::QuitGame(Player, Player, EQuitPreference::Quit, false); });
		break;

	case EBWMenuPage::Online:
		if (!FBWOnline::CanPlay(S->Mode)) { S->Mode = EBWMode::FreeForAll; }
		Typed(TEXT("Your name"), TEXT("What your friends see. Type it on the keyboard."), &S->PlayerName, FBWOnline::LongestName);
		Typed(TEXT("Address"), TEXT("The one on your friend's screen when they are hosting. Type it, or paste it with Ctrl and V."), &S->JoinAddress, 60);
		Button(TEXT("JOIN"), TEXT("Join the match at that address."), [Player] { Player->JoinMatch(); });
		Button(TEXT("HOST"), TEXT("Start the match below on this PC and let friends in. They can join at any time."), [Player] { Player->HostMatch(); });
		ModeRow();
		if (S->Mode != EBWMode::Range)
		{
			MapRow();
			SkyRow();
			SidesRow();
			SizeRows();
			RoyaleRow();
			SkillRow();
			RewardsRow();
		}
		Button(TEXT("Back"), TEXT(""), [this] { Back(); });
		break;

	case EBWMenuPage::Joining:
		Button(TEXT("Cancel"), TEXT(""), [Player]
		{
			if (Player->IsGuest()) { Player->LeaveMatch(); }
			else { Player->StopJoining(FString()); }
		});
		break;

	case EBWMenuPage::Waiting:
		Guns();
		Button(TEXT("Options"), TEXT("Gameplay, controls, graphics, display and audio."), [this] { Go(EBWMenuPage::Options); });
		Button(TEXT("Leave"), TEXT("Back to your own menu."), [Player] { Player->LeaveMatch(); });
		break;

	case EBWMenuPage::Career:
		Button(TEXT("Back"), TEXT(""), [this] { Back(); });
		Button(bSure ? TEXT("Press again to clear them all") : TEXT("Clear these numbers"), TEXT("Sets everything on this page back to nothing. There is no way to undo it."), [this]
		{
			if (bSure) { UBWCareer::Get().Forget(); }
			bSure = !bSure;
			Build();
			Selected = 1;
		});
		break;

	case EBWMenuPage::Options:
		Button(TEXT("Gameplay"), TEXT("Field of view, kill cam, team colours, and what is on the screen while you play."), [this] { Go(EBWMenuPage::Gameplay); });
		Button(TEXT("Controls"), TEXT("Sensitivity, aiming, vibration, and a list of every button."), [this] { Go(EBWMenuPage::Controls); });
		Button(TEXT("Graphics"), TEXT("Quality, ray tracing and everything that decides how fast it runs."), [this] { Go(EBWMenuPage::Graphics); });
		Button(TEXT("Display"), TEXT("Resolution, window, frame rate cap, vertical sync and brightness."), [this] { Go(EBWMenuPage::Display); });
		Button(TEXT("Audio"), TEXT("How loud it is."), [this] { Go(EBWMenuPage::Audio); });
		Button(TEXT("How to play"), TEXT("The basics on one page."), [this] { Go(EBWMenuPage::Basics); });
		Button(TEXT("Back"), TEXT(""), [this] { Back(); });
		break;

	case EBWMenuPage::Basics:
		Button(bFirst ? TEXT("Got it") : TEXT("Back"), bFirst ? TEXT("This page is under Options whenever you want it again.") : TEXT(""), [this] { Back(); });
		break;

	case EBWMenuPage::Speed:
		Button(TEXT("Back"), TEXT(""), [this] { Back(); });
		if (!FBWSpeedTest::Last().File.IsEmpty()) { Button(TEXT("Open the folder"), TEXT("Shows FrameRates.txt in Windows Explorer."), [] { FPlatformProcess::ExploreFolder(*FBWSpeedTest::Last().File); }); }
		break;

	case EBWMenuPage::Graphics:
	{
		auto Look = [S] { S->ApplyLook(); };
		// Touching one thing means it is no longer one of the presets.
		auto Level = [&Option, S, Look](const TCHAR* Label, const TCHAR* Hint, int32* Number, TArray<FString> Names)
		{
			Option(Label, Hint, [Number, Names] { return Names[FMath::Clamp(*Number, 0, Names.Num() - 1)]; }, [Number, Names, S, Look](int32 Way)
			{
				*Number = FMath::Clamp(*Number + Way, 0, Names.Num() - 1);
				S->Preset = EBWPreset::Custom;
				Look();
			});
		};
		const TArray<FString> Four = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("ULTRA") };
		Option(TEXT("Quality"), TEXT("Sets most of this page in one go. Medium is meant for 4 GB laptop RTX cards, Low for older or built-in graphics."),
			[S] { static const TCHAR* Names[] = { TEXT("LOW"), TEXT("MEDIUM"), TEXT("HIGH"), TEXT("ULTRA"), TEXT("CUSTOM") }; return FString(Names[FMath::Clamp((int32)S->Preset, 0, 4)]); },
			[S, Look](int32 Way) { S->StepPreset(Way); Look(); });
		Option(TEXT("Lighting"), UBWSettings::CanTraceRays() ? TEXT("Off is fastest. Software adds bounce light. The RT levels trace shadows, reflections and light in hardware.") : TEXT("This graphics card can't trace rays in hardware, so the choice is Off or Software."),
			[S] { static const TCHAR* Names[] = { TEXT("OFF"), TEXT("SOFTWARE"), TEXT("RT BALANCED"), TEXT("RT HIGH"), TEXT("RT ULTRA") }; return FString(Names[FMath::Clamp((int32)S->RayTracing, 0, 4)]); },
			[S, Look](int32 Way)
			{
				const int32 Count = UBWSettings::CanTraceRays() ? (int32)EBWRayTracing::Count : 2;
				S->RayTracing = (EBWRayTracing)FMath::Clamp((int32)S->RayTracing + Way, 0, Count - 1);
				S->Preset = EBWPreset::Custom;
				Look();
			});
		Option(TEXT("Render resolution"), TEXT("The biggest lever for speed: a share of your screen's resolution, rebuilt to full size from previous frames."), [S] { return FString::Printf(TEXT("%d%%"), S->ResolutionScale); }, [S, Look](int32 Way) { S->ResolutionScale = FMath::Clamp(S->ResolutionScale + Way * 3, 34, 100); S->Preset = EBWPreset::Custom; Look(); });
		Option(TEXT("Dynamic resolution"), TEXT("Drops the render resolution for a moment whenever a busy scene would fall below this frame rate."),
			[S] { return S->TargetRate > 0 ? FString::Printf(TEXT("HOLD %d FPS"), S->TargetRate) : FString(TEXT("OFF")); },
			[S, Look](int32 Way) { S->TargetRate = NextAlong({ 0, 30, 45, 60, 90, 120, 144, 165, 180, 240 }, S->TargetRate, Way); Look(); });
		Level(TEXT("Smoothing"), TEXT("TSR is the sharpest and the most work. FXAA is the cheapest and looks best near 100% render resolution."), &S->AntiAliasing, { TEXT("FXAA"), TEXT("TAA"), TEXT("TSR"), TEXT("TSR HIGH") });
		Level(TEXT("Textures"), TEXT("Uses video memory. High fits a 4 GB card, Ultra wants 8 GB or more."), &S->Textures, Four);
		Level(TEXT("Shadows"), TEXT("Sun shadows are traced when ray tracing is on. This covers everything else."), &S->Shadows, Four);
		Level(TEXT("Detail distance"), TEXT("How far away things keep their full shape."), &S->Distance, Four);
		Level(TEXT("Grass"), TEXT("How thickly grass and flowers grow."), &S->Foliage, Four);
		Level(TEXT("Effects"), TEXT("Smoke, sparks and debris. Ultra adds light shafts in the air."), &S->Effects, Four);
		Level(TEXT("Post-processing"), TEXT("Glow, soft corners and lens quality."), &S->PostProcess, Four);
		Option(TEXT("Motion blur"), TEXT(""), [S] { return FString(S->bMotionBlur ? TEXT("ON") : TEXT("OFF")); }, [S, Look](int32) { S->bMotionBlur = !S->bMotionBlur; Look(); });
		Button(TEXT("Pick for me"), TEXT("Tests this PC and chooses a quality level. The screen may freeze for a moment."), [S, Look] { S->DetectPreset(); Look(); });
		if (Parent == EBWMenuPage::Main && !Player->IsOnline())		// it starts a match of its own, so not from inside one
		{
			Button(TEXT("Frame rate test"), TEXT("Watches bots fight on the map you have picked, at each quality level. About two minutes. Plug a laptop in first."), [Player] { Player->StartTest(false); });
			Button(TEXT("Detailed test"), TEXT("The same, then leaves out one thing at a time to find what slows this map down. About six minutes."), [Player] { Player->StartTest(true); });
			if (FBWSpeedTest::Last().Rows.Num()) { Button(TEXT("Last test"), TEXT("What it found last time."), [this] { Go(EBWMenuPage::Speed); }); }
		}
		Button(TEXT("Back"), TEXT(""), [this] { Back(); });
		break;
	}

	case EBWMenuPage::Display:
	{
		Option(TEXT("Window mode"), TEXT("Borderless fills the screen and is quick to switch out of. Full screen can change the monitor's own resolution."),
			[this] { return FString(WantedWay == EWindowMode::Fullscreen ? TEXT("FULL SCREEN") : WantedWay == EWindowMode::Windowed ? TEXT("WINDOW") : TEXT("BORDERLESS")); },
			[this, S](int32 Way)
			{
				WantedWay = (EWindowMode::Type)(((int32)WantedWay + Way + 3) % 3);
				Sizes = S->GetSizes(WantedWay);
				WantedSize = WantedWay == EWindowMode::Windowed ? S->GetWindowSize() : S->GetNativeSize();
				WantedSize = NearestSize();
				const int32 Here = Selected;
				Build();
				Selected = Here;
			});
		Option(TEXT("Resolution"), WantedWay == EWindowMode::WindowedFullscreen ? TEXT("Borderless always uses the monitor's own size. To draw fewer pixels, turn down Render resolution under Graphics.") : TEXT("Wider shapes show more at the sides, never less at the top and bottom."),
			[this] { return UBWSettings::DescribeSize(WantedSize); },
			[this](int32 Way) { if (Sizes.Num()) { WantedSize = Sizes[FMath::Clamp(FMath::Max(0, Sizes.IndexOfByKey(WantedSize)) + Way, 0, Sizes.Num() - 1)]; } });
		Items.Add({ TEXT("Apply"), TEXT("Changes the window mode and resolution, then asks if you want to keep them."),
			[this, S] { return FString(WantedWay != S->GetFullscreenMode() || WantedSize != S->GetScreenResolution() ? TEXT("NOT APPLIED YET") : TEXT("")); }, [this] { TryScreen(); }, nullptr });
		Items.Add({ TEXT("Frame rate cap"), FString::Printf(TEXT("Your screen runs at %d Hz, which is set in Windows. A cap keeps a laptop cooler and quieter."), FPlatformMisc::GetMaxRefreshRate()),
			[S] { return S->RateCap < 0 ? FString::Printf(TEXT("MATCH SCREEN (%d)"), S->GetRateCap()) : S->RateCap > 0 ? FString::FromInt(S->RateCap) : FString(TEXT("NONE")); }, nullptr,
			[S](int32 Way)
			{
				// Slowest to fastest, with the screen's own rate where it belongs and no cap at all above everything.
				const int32 Screen = FPlatformMisc::GetMaxRefreshRate();
				TArray<int32> Rates;
				for (int32 Rate : { 30, 45, 60, 75, 90, 100, 120, 144, 165, 180, 200, 240, 360 })
				{
					if (Rate > Screen) { Rates.AddUnique(-1); }
					Rates.Add(Rate);
				}
				Rates.AddUnique(-1);
				Rates.Add(0);
				S->RateCap = NextAlong(Rates, S->RateCap, Way);
				S->ApplyDisplay();
			} });
		Option(TEXT("Vertical sync"), TEXT("Stops tearing, at the cost of a little delay."), [S] { return FString(S->bSync ? TEXT("ON") : TEXT("OFF")); }, [S](int32) { S->bSync = !S->bSync; S->ApplyDisplay(); });
		Slider(TEXT("Brightness"), TEXT(""), &S->Brightness, 0.7f, 1.3f, 0.05f, TEXT("%"), [S] { S->ApplyBrightness(); });
		Button(TEXT("Back"), TEXT(""), [this] { Back(); });
		break;
	}

	case EBWMenuPage::Keep:
		Button(TEXT("Keep it"), TEXT(""), [this] { KeepScreen(true); });
		Button(TEXT("Go back"), TEXT(""), [this] { KeepScreen(false); });
		break;

	case EBWMenuPage::Gameplay:
		Slider(TEXT("Field of view"), TEXT("For a 16:9 screen. Wider screens see more at the sides on top of this."), &S->FieldOfView, 70.f, 115.f, 1.f, TEXT("d"));
		Toggle(TEXT("Kill cam"), TEXT("Shows how it happened, from their side, after somebody gets you. Jump skips it."), &S->bKillCam);
		Option(TEXT("Team colours"), TEXT("Your side, then theirs. The second suits red-green colour blindness and the third blue-yellow. Enemies are also diamonds on the map."),
			[S] { return FString(Pairs[FMath::Clamp(S->TeamColours, 0, (int32)UE_ARRAY_COUNT(Pairs) - 1)].Name); }, [S](int32 Way) { constexpr int32 Count = UE_ARRAY_COUNT(Pairs); S->TeamColours = (S->TeamColours + Way + Count) % Count; });
		Option(TEXT("HUD width"), TEXT("For ultrawide screens: keeps the radar and ammo closer to the middle."),
			[S] { static const TCHAR* Names[] = { TEXT("WHOLE SCREEN"), TEXT("21:9"), TEXT("16:9") }; return FString(Names[FMath::Clamp(S->HudWidth, 0, 2)]); }, [S](int32 Way) { S->HudWidth = FMath::Clamp(S->HudWidth + Way, 0, 2); });
		Toggle(TEXT("Show frame rate"), TEXT("In the top right corner, all the time."), &S->bShowFps);
		Button(TEXT("Back"), TEXT(""), [this] { Back(); });
		break;

	case EBWMenuPage::Controls:
		Slider(TEXT("Mouse sensitivity"), TEXT("Drag the bar, or use Left and Right for small steps. If 20 is still slow, raise the DPI on the mouse itself."), &S->MouseSensitivity, 0.1f, 20.f, 0.05f, TEXT("f"));
		Slider(TEXT("Controller sensitivity"), TEXT(""), &S->PadSensitivity, 0.3f, 3.f, 0.05f, TEXT("f"));
		Slider(TEXT("Aiming sensitivity"), TEXT("Applied on top while aiming down sights."), &S->AimSensitivity, 0.3f, 2.f, 0.05f, TEXT("f"));
		Toggle(TEXT("Toggle aim"), TEXT("Keyboard and mouse: click once to aim instead of holding."), &S->bToggleAim);
		Toggle(TEXT("Invert look"), TEXT("Push up to look down."), &S->bInvertLook);
		Toggle(TEXT("Aim assist"), TEXT("Controller only: slows the view slightly over an enemy."), &S->bAimAssist);
		Toggle(TEXT("Vibration"), TEXT("Controller only."), &S->bVibration);
		Button(TEXT("Every button"), TEXT("What each one does, on the keyboard and on a controller."), [this] { Go(EBWMenuPage::Buttons); });
		Button(TEXT("Back"), TEXT(""), [this] { Back(); });
		break;

	case EBWMenuPage::Audio:
		Slider(TEXT("Volume"), TEXT("Everything together."), &S->MasterVolume, 0.f, 1.f, 0.05f, TEXT("%"), [S, Player] { S->ApplyVolume(Player); });
		Button(TEXT("Back"), TEXT(""), [this] { Back(); });
		break;

	case EBWMenuPage::Buttons:
		Button(TEXT("Back"), TEXT(""), [this] { Back(); });
		break;

	case EBWMenuPage::Pause:
		Button(TEXT("Resume"), TEXT(""), [Player] { Player->Resume(); });
		if (!Match || !Match->GetOptions().HasFixedGun(SBWHud::MySide(*Player))) { Guns(); }
		Button(TEXT("Options"), TEXT("Gameplay, controls, graphics, display and audio."), [this] { Go(EBWMenuPage::Options); });
		if (Playing == EBWMode::Story)
		{
			Button(TEXT("Last checkpoint"), TEXT("Back to where this objective started."), [Player] { Player->RetryStory(); });
			Button(TEXT("Restart mission"), TEXT("From the beginning."), [Player] { Player->StartMatch(); });
		}
		else if (Playing == EBWMode::Range && !Player->IsGuest()) { Button(TEXT("Start again"), TEXT("Counts go back to zero."), [Player] { Player->StartMatch(); }); }
		else if (!Player->IsGuest()) { Button(TEXT("Restart match"), TEXT("Scores go back to zero."), [Player] { Player->StartMatch(); }); }
		Button(Playing == EBWMode::Story ? TEXT("Leave mission") : Playing == EBWMode::Range ? TEXT("Leave the range") : TEXT("Leave match"), TEXT("Back to the main menu."), [Player] { Player->QuitToMenu(); });
		break;

	case EBWMenuPage::Results:
		if (Playing == EBWMode::Story && S->Mission + 1 < FBWStoryBook::Get().Missions.Num()) { Button(TEXT("Next mission"), TEXT(""), [Player] { Player->NextMission(); }); }
		if (Player->IsGuest())
		{
			Button(TEXT("Leave"), TEXT("Or stay where you are: the host starts the next one."), [Player] { Player->LeaveMatch(); });
			break;
		}
		Button(TEXT("Play again"), TEXT(""), [Player] { Player->StartMatch(); });
		Button(Player->IsOnline() ? TEXT("Change the map or mode") : TEXT("Main menu"), Player->IsOnline() ? TEXT("Your friends wait while you choose.") : TEXT(""), [Player] { Player->QuitToMenu(); });
		break;

	case EBWMenuPage::Loading:
		break;
	}
}

void SBWMenu::Click(bool bSelect) const
{
	const UBWAssets* Assets = UBWAssets::Get(Owner.Get());
	if (Assets) { Assets->Play2D(Owner.Get(), bSelect ? Assets->MenuSelect : Assets->MenuMove, 0.5f); }
}

void SBWMenu::Move(int32 Direction)
{
	if (Items.Num())
	{
		Selected = (Selected + Direction + Items.Num()) % Items.Num();
		MovedAt = FPlatformTime::Seconds();
		Click(false);
	}
}

void SBWMenu::Activate()
{
	if (!Items.IsValidIndex(Selected)) { return; }
	Click(true);
	if (Items[Selected].Activate)
	{
		// Copied first: the action may rebuild the list it came from.
		const TFunction<void()> Do = Items[Selected].Activate;
		Do();
	}
	else { Adjust(1); }
}

void SBWMenu::Adjust(int32 Direction)
{
	if (Items.IsValidIndex(Selected) && Items[Selected].Adjust)
	{
		Items[Selected].Adjust(Direction);
		Click(false);
	}
}

FReply SBWMenu::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Key = InKeyEvent.GetKey();
	bGamepad = Key.IsGamepadKey();
	// The button that ended the last match shouldn't also press something here.
	if (FPlatformTime::Seconds() - OpenedAt < (Page == EBWMenuPage::Results ? 0.8 : 0.12)) { return FReply::Handled(); }

	if (FString* Text = Key.IsGamepadKey() ? nullptr : Typing())
	{
		// Letters go into the box, so only the arrows move about.
		if (Key == EKeys::Up) { Move(-1); }
		else if (Key == EKeys::Down || Key == EKeys::Tab || (Key == EKeys::Enter && !InKeyEvent.IsRepeat())) { Move(1); }
		else if (Key == EKeys::BackSpace) { Text->LeftChopInline(1); }
		else if (Key == EKeys::Delete) { Text->Reset(); }
		else if (Key == EKeys::Escape && !InKeyEvent.IsRepeat()) { Back(); }
		else if (Key == EKeys::V && InKeyEvent.IsControlDown())
		{
			FString Pasted;
			FPlatformApplicationMisc::ClipboardPaste(Pasted);
			Type(Pasted.TrimStartAndEnd());
		}
		return FReply::Handled();
	}

	if (Key == EKeys::Up || Key == EKeys::W || Key == EKeys::Gamepad_DPad_Up) { Move(-1); }
	else if (Key == EKeys::Down || Key == EKeys::S || Key == EKeys::Gamepad_DPad_Down) { Move(1); }
	else if (Key == EKeys::Left || Key == EKeys::A || Key == EKeys::Gamepad_DPad_Left) { Adjust(-1); }
	else if (Key == EKeys::Right || Key == EKeys::D || Key == EKeys::Gamepad_DPad_Right) { Adjust(1); }
	else if (!InKeyEvent.IsRepeat() && (Key == EKeys::Enter || Key == EKeys::SpaceBar || Key == EKeys::Gamepad_FaceButton_Bottom)) { Activate(); }
	else if (!InKeyEvent.IsRepeat() && (Key == EKeys::Escape || Key == EKeys::BackSpace || Key == EKeys::Gamepad_FaceButton_Right || (Key == EKeys::Gamepad_Special_Right && Page == EBWMenuPage::Pause))) { Back(); }
	return FReply::Handled();
}

void SBWMenu::Type(const FString& More)
{
	FString* Text = Typing();
	if (!Text) { return; }
	for (const TCHAR Letter : More)
	{
		if (Letter >= 32 && Letter != 127 && Text->Len() < Items[Selected].Longest) { Text->AppendChar(Letter); }
	}
}

FReply SBWMenu::OnKeyChar(const FGeometry& MyGeometry, const FCharacterEvent& InCharacterEvent)
{
	// The letter that brought us to this row doesn't belong in it.
	const double Since = FPlatformTime::Seconds() - MovedAt;
	if (Typing() && Since > (InCharacterEvent.IsRepeat() ? 0.8 : 0.08) && !InCharacterEvent.IsControlDown()) { Type(FString::Chr(InCharacterEvent.GetCharacter())); }
	return FReply::Handled();
}

FReply SBWMenu::OnAnalogValueChanged(const FGeometry& MyGeometry, const FAnalogInputEvent& InAnalogInputEvent)
{
	const FKey Key = InAnalogInputEvent.GetKey();
	const float Value = InAnalogInputEvent.GetAnalogValue();
	const bool bVertical = Key == EKeys::Gamepad_LeftY;
	const bool bHorizontal = Key == EKeys::Gamepad_LeftX;
	const double Now = FPlatformTime::Seconds();
	if ((bVertical || bHorizontal) && FMath::Abs(Value) > 0.6f && Now > StickRepeat)
	{
		bGamepad = true;
		StickRepeat = Now + 0.2;
		if (bVertical) { Move(Value > 0.f ? -1 : 1); }
		else { Adjust(Value > 0.f ? 1 : -1); }
	}
	return FReply::Handled();
}

int32 SBWMenu::ItemAt(const FGeometry& Geometry, const FVector2D& ScreenPosition) const
{
	const float Scale = FMath::Max(0.01f, (float)Geometry.GetLocalSize().Y / 1080.f);
	const FVector2D Local = FVector2D(Geometry.AbsoluteToLocal(ScreenPosition)) / Scale;
	if (Local.X < ListLeft - 20.f || Local.X > ListLeft + ListWidth) { return INDEX_NONE; }
	const int32 Row = FMath::FloorToInt((Local.Y - ListTop()) / RowHeight());
	return Items.IsValidIndex(Row) ? Row : INDEX_NONE;
}

bool SBWMenu::BarAt(const FGeometry& Geometry, const FVector2D& ScreenPosition, int32 Row, bool bAnywhere, float& OutFraction) const
{
	if (!Items.IsValidIndex(Row) || !Items[Row].Fill) { return false; }
	const float Scale = FMath::Max(0.01f, (float)Geometry.GetLocalSize().Y / 1080.f);
	const float X = (float)Geometry.AbsoluteToLocal(ScreenPosition).X / Scale;
	OutFraction = FMath::Clamp((X - BarLeft) / BarWidth, 0.f, 1.f);
	return bAnywhere || (X > BarLeft - 14.f && X < BarLeft + BarWidth + 14.f);
}

int32 SBWMenu::WayAt(const FGeometry& Geometry, const FVector2D& ScreenPosition, int32 Row) const
{
	if (!Items.IsValidIndex(Row) || !Items[Row].Adjust) { return 0; }
	const float Scale = FMath::Max(0.01f, (float)Geometry.GetLocalSize().Y / 1080.f);
	const float X = (float)Geometry.AbsoluteToLocal(ScreenPosition).X / Scale;
	const float From = ArrowLeft(Items[Row].Fill != nullptr);
	return X < From - 14.f ? 0 : X < (From + ArrowRight) * 0.5f ? -1 : 1;
}

FReply SBWMenu::OnMouseButtonUp(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (Dragging == INDEX_NONE) { return FReply::Handled(); }
	Dragging = INDEX_NONE;
	Click(false);
	return FReply::Handled().ReleaseMouseCapture();
}

FReply SBWMenu::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	float Fraction = 0.f;
	if (Dragging != INDEX_NONE && BarAt(MyGeometry, MouseEvent.GetScreenSpacePosition(), Dragging, true, Fraction))
	{
		Items[Dragging].Fill(Fraction);
		return FReply::Handled();
	}
	if (MouseEvent.GetCursorDelta().IsNearlyZero()) { return FReply::Handled(); }
	bGamepad = false;
	const int32 Row = ItemAt(MyGeometry, MouseEvent.GetScreenSpacePosition());
	if (Row != INDEX_NONE && Row != Selected)
	{
		Selected = Row;
		Click(false);
	}
	return FReply::Handled();
}

FReply SBWMenu::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	bGamepad = false;
	if (FPlatformTime::Seconds() - OpenedAt < (Page == EBWMenuPage::Results ? 0.8 : 0.12)) { return FReply::Handled(); }
	const int32 Row = ItemAt(MyGeometry, MouseEvent.GetScreenSpacePosition());
	if (Row != INDEX_NONE)
	{
		Selected = Row;
		float Fraction = 0.f;
		if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton && BarAt(MyGeometry, MouseEvent.GetScreenSpacePosition(), Row, false, Fraction))
		{
			Dragging = Row;
			Items[Row].Fill(Fraction);
			return FReply::Handled().SetUserFocus(AsShared(), EFocusCause::Mouse).CaptureMouse(AsShared());
		}
		if (Items[Row].Adjust)
		{
			// The left arrow turns it down and the right one turns it up. The name beside them only picks the row.
			if (const int32 Way = WayAt(MyGeometry, MouseEvent.GetScreenSpacePosition(), Row)) { Adjust(Way); }
			else { Click(false); }
		}
		else if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton) { Activate(); }
	}
	return FReply::Handled().SetUserFocus(AsShared(), EFocusCause::Mouse);
}

FReply SBWMenu::OnMouseWheel(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	// Only over the value itself, so rolling the wheel to look down a page doesn't change anything.
	const int32 Row = ItemAt(MyGeometry, MouseEvent.GetScreenSpacePosition());
	if (Row != INDEX_NONE && WayAt(MyGeometry, MouseEvent.GetScreenSpacePosition(), Row))
	{
		Selected = Row;
		Adjust(MouseEvent.GetWheelDelta() > 0.f ? 1 : -1);
	}
	return FReply::Handled();
}

void SBWMenu::PaintControls(FBWDraw& D) const
{
	static const TCHAR* Rows[][3] = {
		{ TEXT("Move"), TEXT("W A S D"), TEXT("Left stick") },
		{ TEXT("Look"), TEXT("Mouse"), TEXT("Right stick") },
		{ TEXT("Fire"), TEXT("Left mouse"), TEXT("RT") },
		{ TEXT("Aim"), TEXT("Right mouse"), TEXT("LT") },
		{ TEXT("Reload"), TEXT("R"), TEXT("X") },
		{ TEXT("Swap between your two guns"), TEXT("Q or mouse wheel"), TEXT("Y") },
		{ TEXT("Pick any gun"), TEXT("1 to 9, and 0"), TEXT("In the pause menu") },
		{ TEXT("Lethal: hold a frag to cook it"), TEXT("G"), TEXT("RB") },
		{ TEXT("Tactical"), TEXT("E"), TEXT("LB") },
		{ TEXT("Sprint"), TEXT("Left Shift (hold)"), TEXT("Click left stick") },
		{ TEXT("Crouch, or slide from a sprint"), TEXT("C or Left Ctrl"), TEXT("B") },
		{ TEXT("Jump"), TEXT("Space"), TEXT("A") },
		{ TEXT("Climb over a wall or through a window"), TEXT("Space, facing it"), TEXT("A, facing it") },
		{ TEXT("Melee"), TEXT("Click the mouse wheel"), TEXT("Click right stick") },
		{ TEXT("UAV, airstrike, hunter drones"), TEXT("Z, X, V"), TEXT("D-pad right, left, down") },
		{ TEXT("Point something out to your team"), TEXT("T"), TEXT("D-pad up") },
		{ TEXT("Pick up a team mate, plant or defuse"), TEXT("F (hold)"), TEXT("D-pad up (hold)") },
		{ TEXT("Get on or off a vehicle"), TEXT("F"), TEXT("D-pad up") },
		{ TEXT("Passenger: take the wheel"), TEXT("C"), TEXT("B") },
		{ TEXT("Drive and steer"), TEXT("W A S D"), TEXT("RT, LT and left stick") },
		{ TEXT("Handbrake"), TEXT("Space"), TEXT("A") },
		{ TEXT("Map, and zoom on it"), TEXT("M, mouse wheel"), TEXT("View, Y") },
		{ TEXT("Scoreboard"), TEXT("Tab (hold)"), TEXT("View (hold)") },
		{ TEXT("Pause"), TEXT("Esc or P"), TEXT("Menu") },
	};
	// Squarer screens are narrower than the table, so it moves over and then shrinks to fit.
	const float X = FMath::Clamp(D.Width - 1120.f, 340.f, 660.f);
	const float Fit = FMath::Min(1.f, (D.Width - X - 40.f) / 1080.f);
	float Y = 158.f;
	D.Text(TEXT("KEYBOARD AND MOUSE"), X + 480.f * Fit, Y - 34.f, 18.f * Fit, Dim, 0.f, false);
	D.Text(TEXT("CONTROLLER"), X + 800.f * Fit, Y - 34.f, 18.f * Fit, Dim, 0.f, false);
	for (const TCHAR* const (&Row)[3] : Rows)
	{
		D.Rect(X, Y, 1080.f * Fit, 31.5f, FLinearColor(0.012f, 0.014f, 0.016f, 0.72f));
		D.Text(Row[0], X + 18.f * Fit, Y + 2.5f, 21.f * Fit, White, 0.f, false);
		D.Text(Row[1], X + 480.f * Fit, Y + 2.5f, 21.f * Fit, White);
		D.Text(Row[2], X + 800.f * Fit, Y + 2.5f, 21.f * Fit, White);
		Y += 34.2f;
	}
}

void SBWMenu::PaintCareer(FBWDraw& D) const
{
	const UBWCareer& C = UBWCareer::Get();
	// Laid out for a wide screen, and shrunk to fit a squarer one.
	const float Fit = FMath::Min(1.f, (D.Width - ListLeft - 60.f) / 1720.f);
	const float Letter = 22.f * Fit;
	const FLinearColor Dark(0.012f, 0.014f, 0.016f, 0.78f);
	auto Ratio = [](int32 Kills, int32 Deaths) { return FString::Printf(TEXT("%.2f"), Deaths ? (float)Kills / Deaths : (float)Kills); };

	// Everything together.
	float X = ListLeft;
	float Y = 206.f;
	D.Text(FString::FromInt(C.Kills), X, Y, 104.f * Fit, White);
	D.Text(TEXT("ELIMINATIONS"), X + 4.f, Y + 122.f * Fit, 22.f * Fit, Accent);
	Y += 172.f * Fit;
	const int32 Minutes = FMath::FloorToInt32(C.SecondsPlayed / 60.f);
	const TPair<const TCHAR*, FString> Totals[] = {
		{ TEXT("Deaths"), FString::FromInt(C.Deaths) },
		{ TEXT("Eliminations a death"), Ratio(C.Kills, C.Deaths) },
		{ TEXT("Headshots"), C.Kills ? FString::Printf(TEXT("%d  (%.0f%%)"), C.Headshots, 100.f * C.Headshots / C.Kills) : FString(TEXT("0")) },
		{ TEXT("Best streak"), FString::FromInt(C.BestStreak) },
		{ TEXT("Matches won"), FString::Printf(TEXT("%d of %d"), C.Wins, C.Matches) },
		{ TEXT("Places taken"), FString::FromInt(C.Captures) },
		{ TEXT("Furthest wave"), C.BestWave ? FString::FromInt(C.BestWave) : FString(TEXT("-")) },
		{ TEXT("Time played"), Minutes < 60 ? FString::Printf(TEXT("%d min"), Minutes) : FString::Printf(TEXT("%d h %02d min"), Minutes / 60, Minutes % 60) },
	};
	for (const TPair<const TCHAR*, FString>& Line : Totals)
	{
		D.Rect(X, Y, 470.f * Fit, 34.f * Fit, Dark);
		D.Text(Line.Key, X + 14.f * Fit, Y + 3.f * Fit, Letter, Dim, 0.f, false);
		D.Text(Line.Value, X + 456.f * Fit, Y + 3.f * Fit, Letter, White, 1.f);
		Y += 38.f * Fit;
	}

	// By map.
	X = ListLeft + 520.f * Fit;
	Y = 232.f;
	D.Text(TEXT("MAP"), X + 14.f * Fit, Y - 28.f, 18.f * Fit, Dim, 0.f, false);
	D.Text(TEXT("KILLS"), X + 400.f * Fit, Y - 28.f, 18.f * Fit, Dim, 1.f, false);
	D.Text(TEXT("DEATHS"), X + 500.f * Fit, Y - 28.f, 18.f * Fit, Dim, 1.f, false);
	D.Text(TEXT("WON"), X + 626.f * Fit, Y - 28.f, 18.f * Fit, Dim, 1.f, false);
	int32 Most = 1;
	for (const FBWCareerRow& R : C.Maps) { Most = FMath::Max(Most, R.Kills); }
	auto Bar = [&](float BX, float BY, float BW, int32 Kills, int32 Top, float Tall)
	{
		D.Rect(BX, BY, BW, Tall, Dark);
		D.Rect(BX, BY, BW * Kills / FMath::Max(1, Top), Tall, FLinearColor(Accent.R, Accent.G, Accent.B, 0.20f));
	};
	const float Step = 38.f * Fit * FMath::Min(1.f, 17.f / FBWData::Maps().Num());		// closer together as the list grows
	for (const FBWMapInfo& Map : FBWData::Maps())
	{
		if (Map.bRange) { continue; }
		const FBWCareerRow* R = C.FindMap(Map.Level);
		const FBWCareerRow None;
		const FBWCareerRow& Row = R ? *R : None;
		Bar(X, Y, 640.f * Fit, Row.Kills, Most, FMath::Min(34.f * Fit, Step - 2.f));
		const FLinearColor Ink = R ? White : FLinearColor(Dim.R, Dim.G, Dim.B, 0.55f);
		D.Text(Map.Name, X + 14.f * Fit, Y + 3.f * Fit, Letter, Ink, 0.f, false);
		D.Text(FString::FromInt(Row.Kills), X + 400.f * Fit, Y + 3.f * Fit, Letter, Ink, 1.f);
		D.Text(FString::FromInt(Row.Deaths), X + 500.f * Fit, Y + 3.f * Fit, Letter, Ink, 1.f, false);
		D.Text(Row.Matches ? FString::Printf(TEXT("%d of %d"), Row.Wins, Row.Matches) : FString(TEXT("-")), X + 626.f * Fit, Y + 3.f * Fit, Letter, Ink, 1.f, false);
		Y += Step;
	}

	// By gun, and everything that isn't a gun.
	X = ListLeft + 1210.f * Fit;
	Y = 232.f;
	D.Text(TEXT("GUN"), X + 14.f * Fit, Y - 28.f, 18.f * Fit, Dim, 0.f, false);
	D.Text(TEXT("KILLS"), X + 390.f * Fit, Y - 28.f, 18.f * Fit, Dim, 1.f, false);
	D.Text(TEXT("HEADS"), X + 496.f * Fit, Y - 28.f, 18.f * Fit, Dim, 1.f, false);
	Most = 1;
	for (const FBWCareerRow& R : C.Guns) { Most = FMath::Max(Most, R.Kills); }
	for (int32 i = 0; i < BWGuns::Choice; ++i)
	{
		const FBWCareerRow* R = C.FindGun((EBWWeapon)i);
		const int32 Kills = R ? R->Kills : 0;
		Bar(X, Y, 510.f * Fit, Kills, Most, 34.f * Fit);
		const FLinearColor Ink = R ? White : FLinearColor(Dim.R, Dim.G, Dim.B, 0.55f);
		D.Text(FBWData::Weapon((EBWWeapon)i).DisplayName, X + 14.f * Fit, Y + 3.f * Fit, Letter, Ink, 0.f, false);
		D.Text(FString::FromInt(Kills), X + 390.f * Fit, Y + 3.f * Fit, Letter, Ink, 1.f);
		D.Text(FString::FromInt(R ? R->Headshots : 0), X + 496.f * Fit, Y + 3.f * Fit, Letter, Ink, 1.f, false);
		Y += 38.f * Fit;
	}
	Y += 46.f * Fit;
	D.Text(TEXT("ANYTHING ELSE"), X + 14.f * Fit, Y - 28.f * Fit, 18.f * Fit, Dim, 0.f, false);
	const TPair<const TCHAR*, int32> Others[] = { { TEXT("Explosives and fire"), C.ExplosiveKills }, { TEXT("Vehicles"), C.VehicleKills }, { TEXT("Melee and knives"), C.MeleeKills }, { TEXT("Airstrikes and drones"), C.RewardKills } };
	for (const TPair<const TCHAR*, int32>& Line : Others)
	{
		D.Rect(X, Y, 510.f * Fit, 34.f * Fit, Dark);
		D.Text(Line.Key, X + 14.f * Fit, Y + 3.f * Fit, Letter, Line.Value ? White : Dim, 0.f, false);
		D.Text(FString::FromInt(Line.Value), X + 390.f * Fit, Y + 3.f * Fit, Letter, Line.Value ? White : Dim, 1.f);
		Y += 38.f * Fit;
	}
}

void SBWMenu::PaintBasics(FBWDraw& D, bool bPad) const
{
	struct FCard { const TCHAR* Title; const TCHAR* Keys; const TCHAR* Pad; };
	static const FCard Cards[] = {
		{ TEXT("GET ABOUT"), TEXT("W A S D moves and the mouse looks. Hold Shift to sprint. C crouches, or slides if you are sprinting. Space jumps, and climbs whatever you are facing."), TEXT("Left stick moves and right stick looks. Click the left stick to sprint. B crouches, or slides if you are sprinting. A jumps, and climbs whatever you are facing.") },
		{ TEXT("SHOOT"), TEXT("Hold the right mouse button to aim and the left to fire. R reloads. Q swaps to your other gun, which is quicker than reloading."), TEXT("Hold LT to aim and RT to fire. X reloads. Y swaps to your other gun, which is quicker than reloading.") },
		{ TEXT("THROW"), TEXT("G throws a lethal: hold a frag and it goes off sooner after it lands. E throws a flash, stun or smoke, or uses a stim."), TEXT("RB throws a lethal: hold a frag and it goes off sooner after it lands. LB throws a flash, stun or smoke, or uses a stim.") },
		{ TEXT("STAY ALIVE"), TEXT("Red edges mean you are hurt. Get behind something for a few seconds and you mend by yourself. Running in the open is what gets people shot."), nullptr },
		{ TEXT("FIND THEM"), TEXT("The radar shows your side, and enemies for a moment when they fire. M opens the whole map. T points at something for your team."), TEXT("The radar shows your side, and enemies for a moment when they fire. View opens the whole map. D-pad up points at something for your team.") },
		{ TEXT("STREAKS"), TEXT("Three eliminations without dying earn a UAV on Z, five an airstrike on X, seven a set of hunter drones on V."), TEXT("Three eliminations without dying earn a UAV on D-pad right, five an airstrike on left, seven a set of hunter drones on down.") },
		{ TEXT("VEHICLES AND TEAM MATES"), TEXT("F gets into anything with wheels, as the driver or behind them. Hold F to pick up a team mate who is down, or to plant and defuse the bomb."), TEXT("D-pad up gets into anything with wheels, as the driver or behind them. Hold it to pick up a team mate who is down, or to plant and defuse the bomb.") },
		{ TEXT("WHERE TO START"), TEXT("Set the mode to Firing range to try every gun in peace. Then play Free-for-all with the bots on Recruit. Every button is listed in Options, under Controls."), nullptr },
	};
	const float Gap = 22.f;
	const float W = (FMath::Min(D.Width - ListLeft * 2.f, 1720.f) - Gap * 3.f) / 4.f;
	const float H = 322.f;
	const float Letter = FMath::Clamp(W / 409.f, 0.68f, 1.f) * 23.f;
	int32 i = 0;
	for (const FCard& Card : Cards)
	{
		const float X = ListLeft + (i % 4) * (W + Gap);
		const float Y = 206.f + (i / 4) * (H + Gap);
		D.Rect(X, Y, W, H, FLinearColor(0.012f, 0.014f, 0.016f, 0.82f));
		D.Rect(X, Y, W, 3.f, Accent);
		D.Text(Card.Title, X + 20.f, Y + 18.f, Letter * 1.2f, White);
		float Line = Y + 26.f + Letter * 1.9f;
		for (const FString& Text : D.Wrap(bPad && Card.Pad ? Card.Pad : Card.Keys, Letter, W - 40.f, false))
		{
			D.Text(Text, X + 20.f, Line, Letter, FLinearColor(0.80f, 0.82f, 0.82f, 1.f), 0.f, false);
			Line += Letter * 1.38f;
		}
		++i;
	}
}

void SBWMenu::PaintSpeed(FBWDraw& D) const
{
	const FBWSpeedTest::FReport& R = FBWSpeedTest::Last();
	const float Fit = FMath::Min(1.f, (D.Width - ListLeft * 2.f) / 1500.f);
	const float X = ListLeft;
	float Y = 200.f;
	for (const FString& Line : R.About)
	{
		D.Text(Line, X, Y, 23.f * Fit, Dim, 0.f, false);
		Y += 31.f * Fit;
	}
	Y += 26.f;
	static const float At[] = { 24.f, 560.f, 740.f, 920.f, 1100.f, 1160.f };
	static const TCHAR* Heads[] = { TEXT("QUALITY"), TEXT("AVERAGE"), TEXT("1% LOW"), TEXT("SLOWEST"), TEXT(""), TEXT("HELD BACK BY") };
	for (int32 i = 0; i < 6; ++i) { D.Text(Heads[i], X + At[i] * Fit, Y, 18.f * Fit, Dim, i > 0 && i < 5 ? 1.f : 0.f, false); }
	Y += 30.f;
	for (const FBWSpeedTest::FRow& Row : R.Rows)
	{
		D.Rect(X, Y, 1500.f * Fit, 50.f * Fit, FLinearColor(0.012f, 0.014f, 0.016f, 0.8f));
		const float Size = 29.f * Fit;
		const float High = Y + 6.f * Fit;
		D.Text(Row.Name, X + At[0] * Fit, High, Size, White);
		D.Text(FString::Printf(TEXT("%.0f"), Row.Average), X + At[1] * Fit, High, Size, Row.Average >= 60.f ? Accent : White, 1.f);
		D.Text(FString::Printf(TEXT("%.0f"), Row.Low), X + At[2] * Fit, High, Size, White, 1.f, false);
		D.Text(FString::Printf(TEXT("%.0f MS"), Row.Worst), X + At[3] * Fit, High, Size, White, 1.f, false);
		D.Text(Row.HeldBack(), X + At[5] * Fit, High, Size, White, 0.f, false);
		Y += 56.f * Fit;
	}
	Y += 18.f;
	D.Text(R.Advice, X, Y, 25.f * Fit, White, 0.f, false);
	Y += 38.f;
	if (R.Details.Num())
	{
		D.Text(TEXT("What each part of the picture costs is in the text."), X, Y, 25.f * Fit, White, 0.f, false);
		Y += 38.f;
	}
	D.Text(R.File.IsEmpty() ? FString(TEXT("The text of this has been copied, so you can paste it anywhere.")) : TEXT("Copied, so you can paste it anywhere. Also in ") + R.File, X, Y, 20.f * Fit, Dim, 0.f, false);
}

void SBWMenu::PaintMapCard(FBWDraw& D, const ABWPlayerController& Player) const
{
	const UBWSettings* S = UBWSettings::Get();
	if (!S) { return; }
	const FBWMission* Mission = S->Mode == EBWMode::Story ? FBWStoryBook::Mission(S->Mission) : nullptr;
	const int32 Shown = Mission ? FMath::Max(0, FBWStoryBook::MapOf(S->Mission)) : S->Map;
	const FBWMapInfo& Map = FBWData::Map(Shown);
	const FBWModeInfo& Mode = FBWData::Mode(S->Mode);
	const float W = FMath::Clamp(D.Width - ListLeft - ListWidth - 90.f, 400.f, 700.f);		// smaller on 4:3 and 5:4 screens
	const float H = W * 9.f / 16.f;
	const float X = FMath::Max(ListLeft + ListWidth + 50.f, D.Width - W - 110.f);
	const float Y = 300.f;
	D.Rect(X - 2.f, Y - 2.f, W + 4.f, H + (W < 690.f ? 270.f : 186.f), FLinearColor(0.012f, 0.014f, 0.016f, 0.84f));
	++D.Layer;
	const TSharedPtr<FSlateBrush> Picture = Pictures.IsValidIndex(Shown) ? Pictures[Shown] : nullptr;
	if (Picture) { D.Image(Picture.Get(), X, Y, W, H); }
	else { D.Rect(X, Y, W, H, FLinearColor(0.05f, 0.055f, 0.06f, 1.f)); }
	++D.Layer;
	D.Gradient(X, Y + H * 0.55f, W, H * 0.45f, FLinearColor(0.f, 0.f, 0.f, 0.f), FLinearColor(0.f, 0.f, 0.f, 0.8f), false);
	++D.Layer;
	D.Text(Mission ? *Mission->Title : Map.Name, X + 24.f, Y + H - 74.f, 54.f, White);
	if (Map.Credit) { D.Text(Map.Credit, X + W - 12.f, Y + 8.f, 16.f, FLinearColor(1.f, 1.f, 1.f, 0.75f), 1.f, false); }
	D.Rect(X, Y + H, W, 3.f, Accent);
	if (Mission)
	{
		D.Text(Mission->Where, X + 24.f, Y + H + 14.f, 22.f, Accent);
		float Line = Y + H + 46.f;
		if (!ABWPlayerController::IsMapBuilt(Shown)) { D.Text(TEXT("This map isn't built yet. Close the game and run 2_BuildContent.bat."), X + 24.f, Line, 20.f, Danger, 0.f, false); }
		else if (Mission->Brief.Num())
		{
			for (const FString& Text : D.Wrap(Mission->Brief[0], 21.f, W - 48.f, false))
			{
				D.Text(Text, X + 24.f, Line, 21.f, White, 0.f, false);
				Line += 28.f;
			}
		}
		return;
	}
	if (S->Mode == EBWMode::Story)
	{
		D.Text(FBWStoryBook::Get().Problem, X + 24.f, Y + H + 18.f, 20.f, Danger, 0.f, false);
		return;
	}
	float Below = Y + H + 92.f;
	if (!ABWPlayerController::IsMapBuilt(S->Map)) { D.Text(TEXT("Not built yet. Close the game and run 2_BuildContent.bat."), X + 24.f, Y + H + 18.f, 20.f, Danger, 0.f, false); }
	else
	{
		float Line = Y + H + 14.f;
		for (const FString& Text : D.Wrap(Map.Description, 21.f, W - 48.f, false))
		{
			D.Text(Text, X + 24.f, Line, 21.f, White, 0.f, false);
			Line += 30.f;
		}
		Below = FMath::Max(Below, Line + 14.f);
	}
	D.Text(Mode.Name, X + 24.f, Below, 28.f, Accent);
	Below += 38.f;
	for (const FString& Text : D.Wrap(Mode.Description, 21.f, W - 48.f, false))
	{
		D.Text(Text, X + 24.f, Below, 21.f, Dim, 0.f, false);
		Below += 28.f;
	}
}

void SBWMenu::PaintOnline(FBWDraw& D, const ABWPlayerController& Player) const
{
	const double Now = FPlatformTime::Seconds();
	if (Now - DoorsAt > 5.0)
	{
		DoorsAt = Now;
		Doors.Reset();
		for (const FBWOnline::FDoor& Door : FBWOnline::Doors(Player.GetWorld()))
		{
			Doors.Add(Door.Address + (Door.bPrivate ? TEXT("     from anywhere, over Tailscale") : TEXT("     from the same network as you")));
		}
	}
	const float W = FMath::Clamp(D.Width - ListLeft - ListWidth - 90.f, 400.f, 720.f);
	const float X = FMath::Max(ListLeft + ListWidth + 50.f, D.Width - W - 110.f);
	float Y = 236.f;
	D.Rect(X, Y, W, 560.f, FLinearColor(0.012f, 0.014f, 0.016f, 0.84f));
	D.Rect(X, Y, W, 3.f, Accent);
	++D.Layer;
	Y += 22.f;
	auto Say = [&](const FString& Text, const FLinearColor& Ink)
	{
		for (const FString& Line : D.Wrap(Text, 21.f, W - 48.f, false))
		{
			D.Text(Line, X + 24.f, Y, 21.f, Ink, 0.f, false);
			Y += 29.f;
		}
		Y += 8.f;
	};
	if (Page == EBWMenuPage::Online && !FBWOnline::News.IsEmpty()) { Say(FBWOnline::News, Danger); }
	D.Text(TEXT("ADDRESSES OF THIS PC"), X + 24.f, Y, 26.f, Accent);
	Y += 42.f;
	if (!Doors.Num()) { Say(TEXT("None. This PC doesn't seem to be on a network."), Danger); }
	for (int32 i = 0; i < FMath::Min(Doors.Num(), 5); ++i) { Say(Doors[i], White); }
	Y += 10.f;
	if (Page != EBWMenuPage::Online)
	{
		Say(TEXT("Friends can join at any time by typing one of these."), Dim);
		return;
	}
	D.Text(TEXT("HOW IT WORKS"), X + 24.f, Y, 26.f, Accent);
	Y += 42.f;
	Say(TEXT("One of you hosts and the others type that PC's address. If you are all in the same house, use the one for the same network."), Dim);
	Say(TEXT("If you aren't, everybody installs Tailscale, which is free, and the host shares their PC with the others. Then use the address marked Tailscale."), Dim);
	Say(TEXT("The first time you host, Windows asks whether to let the game through the firewall. Tick both boxes and allow it."), Dim);
}

int32 SBWMenu::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect, FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	const ABWPlayerController* Player = Owner.Get();
	if (!Player) { return LayerId; }
	FBWDraw D(AllottedGeometry, OutDrawElements, LayerId);
	const float In = FMath::Clamp((float)(FPlatformTime::Seconds() - OpenedAt) / 0.22f, 0.f, 1.f);

	const bool bFront = Parent == EBWMenuPage::Main;
	if (!bFront) { D.Rect(0.f, 0.f, D.Width, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.5f)); }
	// Dark behind the whole list, so the numbers on the right of it read over a bright map too.
	D.Gradient(0.f, 0.f, 760.f, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.86f), FLinearColor(0.f, 0.f, 0.f, 0.66f), true);
	D.Gradient(760.f, 0.f, 500.f, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.66f), FLinearColor(0.f, 0.f, 0.f, 0.f), true);
	++LayerId;
	if (Page == EBWMenuPage::Loading)
	{
		const UBWSettings* S = UBWSettings::Get();
		const int32 Index = S ? S->Map : 0;
		D.Rect(0.f, 0.f, D.Width, 1080.f, FLinearColor(0.f, 0.f, 0.f, 1.f));
		++LayerId;
		// Fills the screen whatever its shape, losing the sides or the top and bottom.
		const float W = FMath::Max(D.Width, 1920.f);
		const float H = W * 9.f / 16.f;
		if (Pictures.IsValidIndex(Index)) { D.Image(Pictures[Index].Get(), (D.Width - W) * 0.5f, (1080.f - H) * 0.5f, W, H, 0.55f); }
		++LayerId;
		if (const TCHAR* Credit = FBWData::Map(Index).Credit) { D.Text(Credit, D.Width - 24.f, 1046.f, 18.f, Dim, 1.f, false); }
		const FBWMission* Mission = S && S->Mode == EBWMode::Story ? FBWStoryBook::Mission(S->Mission) : nullptr;
		if (Mission)
		{
			// The briefing.
			D.Gradient(0.f, 0.f, 1300.f, 1080.f, FLinearColor(0.f, 0.f, 0.f, 0.8f), FLinearColor(0.f, 0.f, 0.f, 0.f), true);
			++LayerId;
			float Y = 190.f;
			for (const FString& Paragraph : Mission->Brief)
			{
				for (const FString& Text : D.Wrap(Paragraph, 28.f, 860.f, false))
				{
					D.Text(Text, ListLeft, Y, 28.f, White, 0.f, false);
					Y += 38.f;
				}
				Y += 18.f;
			}
		}
		D.Text(Mission ? *Mission->Title : FBWData::Map(Index).Name, ListLeft - 4.f, 760.f, 118.f, White);
		D.Rect(ListLeft, 906.f, 92.f, 5.f, Accent);
		D.Text(FString::Printf(TEXT("%s  /  LOADING"), S ? FBWData::Mode(S->Mode).Name : TEXT("")), ListLeft, 922.f, 23.f, Dim, 0.f, false);
		return LayerId + 1;
	}
	D.Alpha = In;

	// Title
	if (Page == EBWMenuPage::Results)
	{
		const ABWGameState* Mode = ABWGameState::Get(Player);
		const TArray<ABWPlayerState*> Table = Mode ? Mode->GetStandings() : TArray<ABWPlayerState*>();
		const int32 Result = Player->GetResult();
		const ABWStory* Story = Mode ? Mode->GetStory() : nullptr;
		const ABWPlayerState* Mine = Player->GetPlayerState<ABWPlayerState>();
		const bool bWatched = Mine && !Mine->bIn;		// joined after it was over
		D.Text(Story ? FString(TEXT("MISSION COMPLETE")) : Mode && Mode->Is(EBWMode::Survival) ? FString::Printf(TEXT("WAVE %d"), Mode->GetRound().Number) : Mode && Mode->Is(EBWMode::Royale) && !bWatched && Mine && Mine->Finish > 0 ? (Result > 0 ? FString(TEXT("LAST ONE LEFT")) : FString::Printf(TEXT("%s OF %d"), *SBWHud::Ordinal(Mine->Finish), Table.Num())) : FString(bWatched ? TEXT("MATCH OVER") : Result > 0 ? TEXT("VICTORY") : Result < 0 ? TEXT("DEFEAT") : TEXT("DRAW")), ListLeft, 84.f, 96.f, Result > 0 ? Accent : White);
		FString Line;
		if (Story) { Line = FString::Printf(TEXT("%d MINUTES   %d ELIMINATIONS   %d %s"), FMath::Max(1, FMath::RoundToInt32(Story->GetMinutes())), Story->GetKills(), Story->GetFalls(), Story->GetFalls() == 1 ? TEXT("DEATH") : TEXT("DEATHS")); }
		else if (Mode && Mode->Is(EBWMode::Survival)) { Line = FString::Printf(TEXT("Nobody was left standing. The furthest you have been is wave %d."), FMath::Max(UBWCareer::Get().BestWave, Mode->GetRound().Number)); }
		else if (Mode && Mode->Is(EBWMode::Infected)) { Line = Mode->GetTeamScore(BWTeam::Home) > 0 ? TEXT("Somebody was still themselves when the time ran out.") : TEXT("They got everybody."); }
		else if (Mode && Mode->IsTeamGame()) { Line = FString::Printf(TEXT("%s %d   %s %d%s"), Mode->TeamName(BWTeam::Home), Mode->GetTeamScore(BWTeam::Home), Mode->TeamName(BWTeam::Away), Mode->GetTeamScore(BWTeam::Away), Mode->Is(EBWMode::Search) ? TEXT("   ROUNDS") : TEXT("")); }
		else if (Mode && Mode->Is(EBWMode::Royale))
		{
			const ABWPlayerState* const* Winner = Table.FindByPredicate([](const ABWPlayerState* S) { return S->Finish == 1; });
			Line = Result > 0 ? FString::Printf(TEXT("%d went in and only you came out."), Table.Num()) : Winner ? FString::Printf(TEXT("%s was the last one left, with %d %s."), *(*Winner)->GetPlayerName(), (*Winner)->Kills, (*Winner)->Kills == 1 ? TEXT("kill") : TEXT("kills")) : FString::Printf(TEXT("%d of them were still in it when it was called."), Mode->CountLeft());
		}
		else if (Result > 0) { Line = TEXT("Nobody else came close."); }
		else if (Result == 0) { Line = TEXT("Level at the top."); }
		else if (Table.Num()) { Line = Mode && Mode->IsGunGame() ? FString::Printf(TEXT("%s got through every gun first."), *Table[0]->GetPlayerName()) : FString::Printf(TEXT("%s took it with %d eliminations."), *Table[0]->GetPlayerName(), Table[0]->Kills); }
		D.Text(Line, ListLeft + 4.f, 200.f, 27.f, Dim, 0.f, false);
		const FBWMission* Mission = Story ? Story->GetMission() : nullptr;
		if (Mission)
		{
			float Y = 286.f;
			for (const FString& Paragraph : Mission->Ending)
			{
				for (const FString& Text : D.Wrap(Paragraph, 29.f, 900.f, false))
				{
					D.Text(Text, ListLeft + 4.f, Y, 29.f, White, 0.f, false);
					Y += 39.f;
				}
				Y += 18.f;
			}
		}
		else { SBWHud::PaintStandings(D, *Player, ListLeft, 256.f, 860.f, 520.f); }
	}
	else if (Page == EBWMenuPage::Gameplay || Page == EBWMenuPage::Audio || Page == EBWMenuPage::Buttons || Page == EBWMenuPage::Graphics || Page == EBWMenuPage::Display || Page == EBWMenuPage::Controls || Page == EBWMenuPage::Options || Page == EBWMenuPage::Career || Page == EBWMenuPage::Online || Page == EBWMenuPage::Basics || Page == EBWMenuPage::Speed)
	{
		D.Text(Page == EBWMenuPage::Basics ? TEXT("HOW TO PLAY") : Page == EBWMenuPage::Speed ? TEXT("FRAME RATES") : Page == EBWMenuPage::Online ? TEXT("PLAY WITH FRIENDS") : Page == EBWMenuPage::Options ? TEXT("OPTIONS") : Page == EBWMenuPage::Career ? TEXT("CAREER") : Page == EBWMenuPage::Gameplay ? TEXT("GAMEPLAY") : Page == EBWMenuPage::Audio ? TEXT("AUDIO") : Page == EBWMenuPage::Buttons ? TEXT("EVERY BUTTON") : Page == EBWMenuPage::Graphics ? TEXT("GRAPHICS") : Page == EBWMenuPage::Display ? TEXT("DISPLAY") : TEXT("CONTROLS"), ListLeft, 96.f, 66.f, White);
	}
	else if (Page == EBWMenuPage::Keep)
	{
		D.Text(TEXT("KEEP THIS?"), ListLeft, 96.f, 66.f, White);
		D.Text(UBWSettings::DescribeSize(WantedSize), ListLeft, 208.f, 30.f, White, 0.f, false);
		D.Text(FString::Printf(TEXT("Going back to how it was in %d seconds."), FMath::Max(0, FMath::CeilToInt32(KeepUntil - FPlatformTime::Seconds()))), ListLeft, 256.f, 25.f, Dim, 0.f, false);
	}
	else
	{
		D.Text(TEXT("BREAKWATER"), ListLeft - 4.f, 150.f, 118.f, White);
		D.Rect(ListLeft, 296.f, 92.f, 5.f, Accent);
		const bool bNews = Parent == EBWMenuPage::Main && !FBWOnline::News.IsEmpty();
		FString Line = TEXT("CHOOSE A MODE AND A MAP, THEN DEPLOY");
		if (bNews) { Line = FBWOnline::News; }
		else if (Page == EBWMenuPage::Pause) { Line = Player->IsOnline() ? TEXT("THE MATCH GOES ON WITHOUT YOU") : TEXT("PAUSED"); }
		else if (Page == EBWMenuPage::Joining) { Line = Player->IsGuest() ? TEXT("THE HOST IS CHANGING MAPS") : FString::Printf(TEXT("JOINING %s   %d"), UBWSettings::Get() ? *UBWSettings::Get()->JoinAddress.ToUpper() : TEXT(""), FMath::FloorToInt32(Player->GetJoinTime())); }
		else if (Page == EBWMenuPage::Waiting) { Line = TEXT("YOU'RE IN. THE HOST IS CHOOSING WHAT TO PLAY"); }
		else if (Player->IsOnline()) { Line = TEXT("YOU ARE HOSTING. CHOOSE WHAT TO PLAY, THEN DEPLOY"); }
		D.Text(Line, ListLeft, 312.f, 23.f, bNews ? Danger : Dim, 0.f, false);
	}

	if (Page == EBWMenuPage::Main || Page == EBWMenuPage::Match) { PaintMapCard(D, *Player); }
	if (Page == EBWMenuPage::Online || (Page == EBWMenuPage::Pause && Player->IsOnline() && !Player->IsGuest())) { PaintOnline(D, *Player); }

	// Rows
	const float Row = RowHeight();
	const float TextSize = Row < 42.f ? 24.f : Row < 47.f ? 27.f : Row < 50.f ? 30.f : 34.f;
	for (int32 i = 0; i < Items.Num(); ++i)
	{
		const FItem& Item = Items[i];
		const float Y = ListTop() + i * Row;
		const bool bHere = i == Selected;
		const float Slide = bHere ? 12.f : 0.f;
		if (bHere)
		{
			D.Gradient(ListLeft - 20.f, Y, ListWidth, Row - 4.f, FLinearColor(Accent.R, Accent.G, Accent.B, 0.34f), FLinearColor(Accent.R, Accent.G, Accent.B, 0.f), true);
			D.Rect(ListLeft - 20.f, Y, 4.f, Row - 4.f, Accent);
		}
		D.Text(Item.Label, ListLeft + Slide, Y + (Row - 4.f - TextSize * 1.25f) * 0.5f, TextSize, bHere ? White : FLinearColor(0.70f, 0.72f, 0.72f, 1.f), 0.f, bHere || !Item.Value);
		if (Item.Value)
		{
			const FString Value = Item.Value();
			const float High = Y + (Row - 4.f - TextSize * 1.15f) * 0.5f;
			const float From = ArrowLeft(Item.Fill != nullptr);
			if (Item.Adjust)
			{
				const FLinearColor Colour = bHere ? White : Dim;
				const float Room = ArrowRight - From - 44.f;
				const float Fit = FMath::Min(1.f, Room / FMath::Max(1.f, (float)D.Measure(Value, TextSize * 0.9f, bHere).X));
				D.Text(Value, (From + ArrowRight) * 0.5f, High + TextSize * 0.5f * (1.f - Fit), TextSize * 0.9f * Fit, Colour, 0.5f, bHere);
				if (bHere)
				{
					D.Text(TEXT("<"), From, High, TextSize * 0.9f, Colour);
					D.Text(TEXT(">"), ArrowRight, High, TextSize * 0.9f, Colour, 1.f);
				}
			}
			else { D.Text(Value, ArrowRight, High, TextSize * 0.9f, bHere ? White : Dim, 1.f, bHere); }
			if (Item.Filled)
			{
				const float Full = Item.Filled();
				const float Middle = Y + (Row - 4.f) * 0.5f;
				D.Rect(BarLeft, Middle - 2.f, BarWidth, 4.f, FLinearColor(1.f, 1.f, 1.f, 0.16f));
				D.Rect(BarLeft, Middle - 2.f, BarWidth * Full, 4.f, bHere ? Accent : FLinearColor(0.70f, 0.72f, 0.72f, 0.7f));
				D.Rect(BarLeft + BarWidth * Full - 3.f, Middle - 9.f, 6.f, 18.f, bHere ? White : FLinearColor(0.70f, 0.72f, 0.72f, 1.f));
			}
		}
	}

	if (Page == EBWMenuPage::Buttons) { PaintControls(D); }
	if (Page == EBWMenuPage::Career) { PaintCareer(D); }
	if (Page == EBWMenuPage::Basics) { PaintBasics(D, bGamepad || Player->IsUsingGamepad()); }
	if (Page == EBWMenuPage::Speed) { PaintSpeed(D); }

	// What the highlighted row does. The weapon row describes the gun instead.
	if (Items.IsValidIndex(Selected))
	{
		FString Hint = Items[Selected].Hint;
		const UBWSettings* S = UBWSettings::Get();
		if (S && Items[Selected].Label == TEXT("Weapon")) { Hint = FBWData::Weapon(S->Loadout).Description; }
		else if (S && Items[Selected].Label == TEXT("Mode")) { Hint = FBWData::Mode(S->Mode).Description; }
		else if (S && Items[Selected].Label == TEXT("Second weapon")) { Hint = FBWData::Weapon(S->Sidearm).Description; }
		else if (S && Items[Selected].Label == TEXT("Lethal")) { Hint = FBWData::Gear(S->Lethal).Description; }
		else if (S && Items[Selected].Label == TEXT("Tactical")) { Hint = FBWData::Gear(S->Tactical).Description; }
		D.Text(Hint, ListLeft, 962.f, 23.f, Dim, 0.f, false);
	}
	if (Typing())
	{
		D.Text(TEXT("Type      Backspace  Rub out      Delete  Clear      Enter  Next      Esc  Back"), ListLeft, 1006.f, 19.f, FLinearColor(0.42f, 0.44f, 0.44f, 1.f), 0.f, false);
		return LayerId + 1;
	}
	D.Text(bGamepad || Player->IsUsingGamepad() ? TEXT("A  Select      B  Back      D-pad  Change") : TEXT("Enter  Select      Esc  Back      Left / Right  Change"), ListLeft, 1006.f, 19.f, FLinearColor(0.42f, 0.44f, 0.44f, 1.f), 0.f, false);
	return LayerId + 1;
}
