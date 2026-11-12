#include "SSparkIntro.h"

#include "Brushes/SlateImageBrush.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Misc/App.h"
#include "Rendering/DrawElements.h"
#include "SparkPaint.h"
#include "SparkProfile.h"
#include "SparkStory.h"

// Everything of this file's own lives in SparkIntroUi and is used with its name in front (see SSparkWorkbench.cpp).
namespace SparkIntroUi
{
	constexpr float Edge = 56.0f;                 // from the screen edge to the readouts in the bars
	constexpr float BarHeight = 0.105f;           // each letterbox bar, as a fraction of the screen height
	constexpr float CardLength = 2.8f;            // seconds the level card stays
	constexpr float CutOpen = 0.22f;              // seconds the gutters take to open on a cut
	constexpr float CutPunch = 0.035f;            // a new panel starts this much closer, and settles
	constexpr float CaptionStart = 0.4f;          // seconds into a panel before its first word
	constexpr float PerWord = 0.09f;              // seconds between words
	constexpr float WordIn = 0.18f;               // seconds a word takes to land
	constexpr float ReadAfter = 1.6f;             // a panel stays at least this long after its last word
	constexpr float CaptionWidth = 860.0f;        // widest line of a caption
	constexpr float CaptionInset = 150.0f;        // the narration box, from the side of the screen
	constexpr float CaptionLift = 56.0f;          // and from the bottom bar
	constexpr float CaptionPitch = 46.0f;
	constexpr float CaptionPadX = 30.0f;
	constexpr float CaptionPadY = 24.0f;
	constexpr float Debounce = 0.15f;             // a second press this soon after a cut is the same press

	constexpr uint32 CyanHex = 0x2CC6FF;
	constexpr uint32 AmberHex = 0xFF8A2A;
	constexpr uint32 InkHex = 0x030509;

	/** A caption as lines of words: "\n" breaks a line, and so does running out of width. */
	inline void BreakCaption(SparkHud::FPainter& P, const TCHAR* Text, float MaxWidth, TArray<TArray<FString>>& OutLines)
	{
		TArray<FString> Paragraphs;
		FString(Text).ParseIntoArray(Paragraphs, TEXT("\n"), true);
		const float Space = P.Measure(TEXT(" "), SparkHud::Font_Caption) + 2.0f * P.TrackingOf(SparkHud::Font_Caption);
		for (const FString& Paragraph : Paragraphs)
		{
			TArray<FString> Words;
			Paragraph.ParseIntoArray(Words, TEXT(" "), true);
			TArray<FString> Line;
			float Width = 0.0f;
			for (const FString& Word : Words)
			{
				const float WordWidth = P.Measure(Word, SparkHud::Font_Caption);
				if (Line.Num() > 0 && Width + Space + WordWidth > MaxWidth)
				{
					OutLines.Add(Line);
					Line.Reset();
					Width = 0.0f;
				}
				Width += (Line.Num() > 0 ? Space : 0.0f) + WordWidth;
				Line.Add(Word);
			}
			if (Line.Num() > 0)
			{
				OutLines.Add(Line);
			}
		}
	}

	/** A rectangle that fades from top to bottom. */
	inline void FadeDown(SparkHud::FPainter& P, const FVector2f& Min, const FVector2f& Max, const FLinearColor& Color, float AlphaTop, float AlphaBottom)
	{
		const FVector2f Points[4] = { Min, FVector2f(Max.X, Min.Y), Max, FVector2f(Min.X, Max.Y) };
		const FLinearColor Top = SparkHud::WithAlpha(Color, AlphaTop);
		const FLinearColor Bottom = SparkHud::WithAlpha(Color, AlphaBottom);
		const FLinearColor Colors[4] = { Top, Top, Bottom, Bottom };
		P.Poly(Points, Colors, 4);
	}
}

using namespace SparkHud;

SSparkIntro::SSparkIntro()
	: BoxBrush(FLinearColor::White, 0.0f)
{
}

void SSparkIntro::Construct(const FArguments& InArgs)
{
	SSparkHud::SetupFonts(Fonts, Tracking);
}

FVector2D SSparkIntro::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D(1920.0, 1080.0);
}

// ---------------------------------------------------------------------------------------------
// State

void SSparkIntro::Restart()
{
	ShownLevel = FSparkFlow::Level();
	Stage = -1;
	StageClock = 0.0f;
	DoneClock = 0.0f;
	bDone = false;
	bSkipHot = false;
	LineTimes.Reset();
	LinesCued = 0;

	// The pictures: loaded here, kept alive by the strong pointers until the next intro.
	const TConstArrayView<FSparkPanel> Panels = (FSparkFlow::IsEnding() ? SparkStory::Ending() : SparkStory::Intro(ShownLevel));
	Art.Reset();
	for (const FSparkPanel& Panel : Panels)
	{
		FArt Picture;
		if (Panel.Image && Panel.Image[0] != 0)
		{
			if (UTexture2D* Texture = LoadObject<UTexture2D>(nullptr, *FString::Printf(TEXT("/Game/Generated/Story/%s.%s"), Panel.Image, Panel.Image)))
			{
				const float Width = static_cast<float>(FMath::Max(Texture->GetSizeX(), 1));
				const float Height = static_cast<float>(FMath::Max(Texture->GetSizeY(), 1));
				Picture.Texture.Reset(Texture);
				Picture.Brush = FSlateImageBrush(Texture, FVector2D(Width, Height));
				Picture.Size = FVector2f(Width, Height);
			}
		}
		Art.Add(MoveTemp(Picture));
	}
}

void SSparkIntro::BeginPanel(int32 Index)
{
	const TConstArrayView<FSparkPanel> Panels = (FSparkFlow::IsEnding() ? SparkStory::Ending() : SparkStory::Intro(ShownLevel));
	if (!Panels.IsValidIndex(Index))
	{
		Finish();
		return;
	}
	Stage = Index;
	StageClock = 0.0f;
	LinesCued = 0;
	LineTimes.Reset();
	// When each written line starts, for its sound; and how long the whole caption takes to land.
	int32 Words = 0;
	TArray<FString> Paragraphs;
	FString(Panels[Index].Text).ParseIntoArray(Paragraphs, TEXT("\n"), true);
	for (const FString& Paragraph : Paragraphs)
	{
		TArray<FString> InLine;
		Paragraph.ParseIntoArray(InLine, TEXT(" "), true);
		LineTimes.Add(SparkIntroUi::CaptionStart + Words * SparkIntroUi::PerWord);
		Words += InLine.Num();
	}
	Hold = FMath::Max(Panels[Index].Seconds, SparkIntroUi::CaptionStart + Words * SparkIntroUi::PerWord + SparkIntroUi::ReadAfter);
	FSparkFlow::Cue(FSparkFlow::ECue::PanelIn);
}

void SSparkIntro::Next()
{
	if (bDone || (Stage >= 0 && StageClock < SparkIntroUi::Debounce))
	{
		return;
	}
	BeginPanel(Stage + 1);
}

void SSparkIntro::Finish()
{
	if (!bDone)
	{
		bDone = true;
		DoneClock = 0.0f;
		FSparkFlow::StartLevelNow();
	}
}

void SSparkIntro::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Slate can tick a widget more than once in an engine frame (a capture draws the UI twice): time moves once.
	static uint64 TickedFrame = 0;
	if (TickedFrame == GFrameCounter)
	{
		return;
	}
	const bool bCameBack = GFrameCounter > TickedFrame + 2;
	TickedFrame = GFrameCounter;
	// Hidden widgets are not ticked: a gap means the screen has just come up, for whatever level is next.
	if (!bEverTicked || bCameBack)
	{
		Restart();
	}
	bEverTicked = true;
	LastTick = InCurrentTime;
	// Engine frame time rather than Slate's wall clock, so fixed-step captures animate at the right speed.
	Advance(FMath::Clamp(static_cast<float>(FApp::GetDeltaTime()), 0.0f, 0.1f));
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SSparkIntro::Advance(float DeltaTime)
{
	Clock += DeltaTime;
	if (bDone)
	{
		DoneClock += DeltaTime;
		return;
	}
	StageClock += DeltaTime;
	if (Stage < 0)
	{
		if (StageClock >= SparkIntroUi::CardLength)
		{
			BeginPanel(0);
		}
		return;
	}
	while (LinesCued < LineTimes.Num() && StageClock >= LineTimes[LinesCued])
	{
		FSparkFlow::Cue(FSparkFlow::ECue::PanelText);
		++LinesCued;
	}
	if (StageClock >= Hold)
	{
		BeginPanel(Stage + 1);
	}
}

// ---------------------------------------------------------------------------------------------
// Input

bool SSparkIntro::OverSkip(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent) const
{
	const auto Local = MyGeometry.AbsoluteToLocal(MouseEvent.GetScreenSpacePosition());
	const float X = static_cast<float>(Local.X);
	const float Y = static_cast<float>(Local.Y);
	return X >= SkipMin.X && X <= SkipMax.X && Y >= SkipMin.Y && Y <= SkipMax.Y;
}

FReply SSparkIntro::OnKeyDown(const FGeometry& MyGeometry, const FKeyEvent& InKeyEvent)
{
	const FKey Pressed = InKeyEvent.GetKey();
	const bool bSkip = Pressed == EKeys::Escape || Pressed == EKeys::Gamepad_FaceButton_Right || Pressed == EKeys::Gamepad_Special_Right;
	const bool bNext = Pressed == EKeys::Enter || Pressed == EKeys::SpaceBar || Pressed == EKeys::Gamepad_FaceButton_Bottom
		|| Pressed == EKeys::Right || Pressed == EKeys::D || Pressed == EKeys::Gamepad_DPad_Right || Pressed == EKeys::E;
	if (!bSkip && !bNext)
	{
		return FReply::Unhandled();
	}
	bPad = Pressed.IsGamepadKey();
	if (InKeyEvent.IsRepeat())
	{
		return FReply::Handled();   // a held key is one press
	}
	if (bSkip)
	{
		FSparkFlow::Cue(FSparkFlow::ECue::Back);
		Finish();
	}
	else
	{
		Next();
	}
	return FReply::Handled();
}

FReply SSparkIntro::OnMouseMove(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	const bool bOver = OverSkip(MyGeometry, MouseEvent);
	if (bOver && !bSkipHot)
	{
		FSparkFlow::Cue(FSparkFlow::ECue::Hover);
	}
	bSkipHot = bOver;
	return FReply::Handled();
}

FReply SSparkIntro::OnMouseButtonDown(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	if (MouseEvent.GetEffectingButton() == EKeys::LeftMouseButton)
	{
		bPad = false;
		if (OverSkip(MyGeometry, MouseEvent))
		{
			FSparkFlow::Cue(FSparkFlow::ECue::Back);
			Finish();
		}
		else
		{
			Next();
		}
	}
	return FReply::Handled();
}

FReply SSparkIntro::OnMouseButtonDoubleClick(const FGeometry& MyGeometry, const FPointerEvent& MouseEvent)
{
	return OnMouseButtonDown(MyGeometry, MouseEvent);
}

FCursorReply SSparkIntro::OnCursorQuery(const FGeometry& MyGeometry, const FPointerEvent& CursorEvent) const
{
	return FCursorReply::Cursor(EMouseCursor::Default);
}

// ---------------------------------------------------------------------------------------------
// Painting

int32 SSparkIntro::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return LayerId;
	}
	const FVector2f Screen = AllottedGeometry.GetLocalSize();
	const TConstArrayView<FSparkPanel> Panels = (FSparkFlow::IsEnding() ? SparkStory::Ending() : SparkStory::Intro(ShownLevel));
	const float Bar = FMath::RoundToFloat(Screen.Y * SparkIntroUi::BarHeight);
	int32 Layer = LayerId;
	// The picture is bigger than the screen, and so are some glows: keep them inside the viewport.
	OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry));
	{
		FPainter P(AllottedGeometry, OutDrawElements, LayerId, BoxBrush, Fonts, Tracking, Glyphs, GlyphScale);
		P.Box(FVector2f::ZeroVector, Screen, Srgb(0x020306), 0.0f);
		if (Stage < 0 || !Panels.IsValidIndex(Stage))
		{
			PaintCard(P, Screen);
		}
		else
		{
			const FSparkPanel& Panel = Panels[Stage];
			// The two lights take turns: cyan, amber, cyan...
			const FLinearColor Tint = Srgb((Stage % 2) == 0 ? SparkIntroUi::CyanHex : SparkIntroUi::AmberHex);
			if (Art.IsValidIndex(Stage) && Art[Stage].Texture.IsValid())
			{
				// Cropped to fill, with room to drift; it pushes in (or pulls out) over the panel's time,
				// and arrives a little closer than it settles.
				const FArt& Picture = Art[Stage];
				const float U = FMath::Clamp(StageClock / FMath::Max(Hold, 0.1f), 0.0f, 1.0f);
				const float Cover = FMath::Max(Screen.X / Picture.Size.X, Screen.Y / Picture.Size.Y);
				const float Drift = FMath::Clamp(FMath::Max(FMath::Abs(Panel.PanX), FMath::Abs(Panel.PanY)), 0.0f, 0.2f);
				const float EndZoom = FMath::Clamp(Panel.Zoom, 0.7f, 1.5f);
				const float Zoom = FMath::Lerp(1.0f, EndZoom, U) / FMath::Min(1.0f, EndZoom);
				const float Punch = 1.0f + SparkIntroUi::CutPunch * (1.0f - EaseOut(Phase(StageClock, 0.0f, 0.35f)));
				const FVector2f Size = Picture.Size * (Cover * Zoom * Punch * (1.0f / (1.0f - Drift) + 0.005f));
				// The view moves by Pan over the panel's time (so the picture slides the other way).
				const FVector2f Pos = (Screen - Size) * 0.5f - FVector2f(Panel.PanX * Size.X, Panel.PanY * Size.Y) * (U - 0.5f);
				++P.Layer;
				FSlateDrawElement::MakeBox(OutDrawElements, P.Layer, AllottedGeometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos)),
					&Picture.Brush, ESlateDrawEffect::None, FLinearColor::White);
			}
			else
			{
				PaintBackdrop(P, Screen, Tint);
			}
			P.Vignette(Screen, FLinearColor::Black, 0.6f, 0.45f);

			// The cut: the gutters slam open from the middle; a white frame is gone in a blink.
			const float Open = EaseOut(Phase(StageClock, 0.0f, SparkIntroUi::CutOpen));
			if (Open < 1.0f)
			{
				const float Half = 0.5f * Screen.X * (1.0f - Open);
				P.Box(FVector2f::ZeroVector, FVector2f(Half, Screen.Y), FLinearColor::Black, 0.0f);
				P.Box(FVector2f(Screen.X - Half, 0.0f), FVector2f(Half, Screen.Y), FLinearColor::Black, 0.0f);
				P.Line(FVector2f(Half, 0.0f), FVector2f(Half, Screen.Y), 2.0f, White(1.0f - Open), White(1.0f - Open));
				P.Line(FVector2f(Screen.X - Half, 0.0f), FVector2f(Screen.X - Half, Screen.Y), 2.0f, White(1.0f - Open), White(1.0f - Open));
			}
			P.Box(FVector2f::ZeroVector, Screen, White(0.5f * FMath::Exp(-16.0f * StageClock)), 0.0f);

			// Letterbox.
			P.Box(FVector2f::ZeroVector, FVector2f(Screen.X, Bar), FLinearColor::Black, 0.0f);
			P.Box(FVector2f(0.0f, Screen.Y - Bar), FVector2f(Screen.X, Bar), FLinearColor::Black, 0.0f);
			P.Line(FVector2f(0.0f, Bar), FVector2f(Screen.X, Bar), 1.0f, White(0.16f), White(0.16f));
			P.Line(FVector2f(0.0f, Screen.Y - Bar), FVector2f(Screen.X, Screen.Y - Bar), 1.0f, White(0.16f), White(0.16f));

			PaintCaption(P, Screen, Bar, Tint);
			PaintFrame(P, Screen, Bar, Tint);
		}
		if (bDone)
		{
			// The level is loading: to black.
			P.Box(FVector2f::ZeroVector, Screen, Black(Phase(DoneClock, 0.0f, 0.25f)), 0.0f);
		}
		// The painter flushes its last batch when it goes out of scope, before the clip is popped.
		Layer = P.Layer + 1;
	}
	OutDrawElements.PopClip();
	return Layer;
}

void SSparkIntro::PaintCard(FPainter& P, const FVector2f& Screen) const
{
	// Before the first panel: the level's number, its name between two lines, its tagline.
	const TConstArrayView<FSparkLevelInfo> Levels = SparkData::Levels();
	if (!Levels.IsValidIndex(ShownLevel))
	{
		return;
	}
	const FLinearColor Cy = Srgb(SparkIntroUi::CyanHex);
	const FLinearColor Lt = Mix(Cy, FLinearColor::White, 0.45f);
	const float T = StageClock;
	const float CX = 0.5f * Screen.X;
	const float CY = 0.5f * Screen.Y;
	const float Leave = Stage < 0 ? 1.0f - Phase(T, SparkIntroUi::CardLength - 0.3f, 0.3f) : 1.0f;
	const float A = EaseOut(Phase(T, 0.15f, 0.5f)) * Leave;
	const float Settle = EaseOut(Phase(T, 0.15f, 0.7f));
	const float Spread = 30.0f * FMath::Square(1.0f - Settle) + 3.0f * T;
	const bool bEnding = FSparkFlow::IsEnding();
	const FString Name = bEnding ? FString(TEXT("THE LANTERN")) : FString(Levels[ShownLevel].Name);

	P.Glow(FVector2f(CX, CY - 20.0f), 760.0f, 300.0f, Cy, 0.10f * A);
	P.Vignette(Screen, FLinearColor::Black, 0.7f, 0.3f);
	P.Text(bEnding ? TEXT("THE END OF") : TEXT("LEVEL"), Font_Kicker, CX, CY - 196.0f, White(0.5f * A), 0.5f);
	P.Text(bEnding ? FString(TEXT("I")) : FString::Printf(TEXT("%02d"), ShownLevel + 1), Font_Hero, CX, CY - 86.0f, WithAlpha(Lt, 0.9f * A), 0.5f);
	P.Text(Name, Font_Moment, CX, CY + 14.0f, White(A), 0.5f, Spread);
	const float Half = 0.5f * P.Measure(Name, Font_Moment, Spread) + 30.0f;
	const float Reach = 60.0f + 300.0f * EaseOut(Phase(T, 0.2f, 0.6f)) + 20.0f * T;
	const float LineY = CY + 14.0f - 0.5f * CapHeight(50.0f);
	const FVector2f Left(CX - Half, LineY);
	const FVector2f Right(CX + Half, LineY);
	P.Line(Left - FVector2f(Reach, 0.0f), Left, 1.5f, WithAlpha(Lt, 0.0f), WithAlpha(Lt, A));
	P.Line(Right, Right + FVector2f(Reach, 0.0f), 1.5f, WithAlpha(Lt, A), WithAlpha(Lt, 0.0f));
	P.Diamond(Left, 3.5f, White(A), true);
	P.Diamond(Right, 3.5f, White(A), true);
	P.Text(bEnding ? TEXT("Chapter one. What the Warden was guarding.") : Levels[ShownLevel].Tagline, Font_Body, CX, CY + 66.0f, White(0.8f * EaseOut(Phase(T, 0.6f, 0.5f)) * Leave), 0.5f);
}

void SSparkIntro::PaintBackdrop(FPainter& P, const FVector2f& Screen, const FLinearColor& Tint) const
{
	// No picture: a dark room with a far light, so the caption still has somewhere to be.
	const float Bar = Screen.Y * SparkIntroUi::BarHeight;
	P.Box(FVector2f::ZeroVector, Screen, Srgb(0x05080D), 0.0f);
	SparkIntroUi::FadeDown(P, FVector2f::ZeroVector, Screen, Tint, 0.0f, 0.10f);
	P.Glow(FVector2f(0.5f * Screen.X, 0.45f * Screen.Y), 760.0f, 400.0f, Tint, 0.12f);
	for (int32 i = -4; i <= 4; ++i)
	{
		P.Line(FVector2f(0.5f * Screen.X + i * 150.0f, Bar), FVector2f(0.5f * Screen.X + i * 420.0f, Screen.Y - Bar), 1.0f, White(0.0f), White(0.05f));
	}
}

void SSparkIntro::PaintCaption(FPainter& P, const FVector2f& Screen, float Bar, const FLinearColor& Tint) const
{
	const TConstArrayView<FSparkPanel> Panels = (FSparkFlow::IsEnding() ? SparkStory::Ending() : SparkStory::Intro(ShownLevel));
	if (!Panels.IsValidIndex(Stage) || !Panels[Stage].Text || Panels[Stage].Text[0] == 0)
	{
		return;
	}
	// A narration box in a bottom corner (left, then right, turn about), its words landing one by one.
	const FLinearColor Ink = Srgb(SparkIntroUi::InkHex);
	const FLinearColor Soft = Mix(Tint, FLinearColor::White, 0.45f);
	const float T = StageClock;
	const float Space = P.Measure(TEXT(" "), Font_Caption) + 2.0f * P.TrackingOf(Font_Caption);
	const float Cap = CapHeight(25.0f);
	TArray<TArray<FString>> Lines;
	SparkIntroUi::BreakCaption(P, Panels[Stage].Text, FMath::Min(SparkIntroUi::CaptionWidth, Screen.X - 2.0f * SparkIntroUi::CaptionInset - 2.0f * SparkIntroUi::CaptionPadX), Lines);
	float TextWidth = 0.0f;
	for (const TArray<FString>& Line : Lines)
	{
		float Width = 0.0f;
		for (int32 w = 0; w < Line.Num(); ++w)
		{
			Width += (w > 0 ? Space : 0.0f) + P.Measure(Line[w], Font_Caption);
		}
		TextWidth = FMath::Max(TextWidth, Width);
	}
	const float BoxW = TextWidth + 2.0f * SparkIntroUi::CaptionPadX;
	const float BoxH = (Lines.Num() - 1) * SparkIntroUi::CaptionPitch + Cap + 2.0f * SparkIntroUi::CaptionPadY;
	const bool bRight = (Stage % 2) == 1;
	const float Slide = (1.0f - EaseOut(Phase(T, 0.12f, 0.3f))) * (bRight ? 40.0f : -40.0f);
	const float A = Phase(T, 0.12f, 0.2f);
	const float BX = (bRight ? Screen.X - SparkIntroUi::CaptionInset - BoxW : SparkIntroUi::CaptionInset) + Slide;
	const float BY = Screen.Y - Bar - SparkIntroUi::CaptionLift - BoxH;
	P.Glow(FVector2f(BX + 0.5f * BoxW, BY + 0.5f * BoxH), BoxW * 0.75f, BoxH * 1.5f, FLinearColor::Black, 0.55f * A);
	P.Box(FVector2f(BX, BY), FVector2f(BoxW, BoxH), WithAlpha(Ink, 0.86f * A), 2.0f, White(0.14f * A), 1.0f);
	P.Box(FVector2f(BX - 5.0f, BY), FVector2f(5.0f, BoxH), WithAlpha(Soft, A), 0.0f);
	P.Glow(FVector2f(BX - 3.0f, BY + 0.5f * BoxH), 26.0f, BoxH * 0.7f, Tint, 0.6f * A);

	int32 WordIndex = 0;
	for (int32 l = 0; l < Lines.Num(); ++l)
	{
		const float Y = BY + SparkIntroUi::CaptionPadY + Cap + l * SparkIntroUi::CaptionPitch;
		float X = BX + SparkIntroUi::CaptionPadX;
		for (const FString& Word : Lines[l])
		{
			const float Landing = Phase(T, SparkIntroUi::CaptionStart + WordIndex * SparkIntroUi::PerWord, SparkIntroUi::WordIn);
			const float In = EaseOut(Landing);
			const float Width = P.Measure(Word, Font_Caption);
			if (Landing > 0.0f && Landing < 1.0f)
			{
				P.Glow(FVector2f(X + 0.5f * Width, Y - 12.0f), 90.0f, 34.0f, Tint, 0.5f * (1.0f - Landing));
			}
			P.Text(Word, Font_Caption, X, Y + 9.0f * (1.0f - In), WithAlpha(Mix(Soft, FLinearColor::White, In), In));
			X += Width + Space;
			++WordIndex;
		}
	}
	// All said: a small light in the corner of the box, waiting.
	const float Said = Phase(T, SparkIntroUi::CaptionStart + WordIndex * SparkIntroUi::PerWord, 0.3f);
	if (Said > 0.0f)
	{
		const FVector2f Mark(BX + BoxW - 16.0f, BY + BoxH - 14.0f);
		P.Glow(Mark, 12.0f, Tint, 0.8f * Said);
		P.Diamond(Mark, 4.0f + 0.5f * FMath::Sin(Clock * 5.0f), White(Said), true);
	}
}

void SSparkIntro::PaintFrame(FPainter& P, const FVector2f& Screen, float Bar, const FLinearColor& Tint) const
{
	// In the bars: the level's name, a dash per panel, "02 / 04", the time left as a hairline, the prompts.
	const TConstArrayView<FSparkPanel> Panels = (FSparkFlow::IsEnding() ? SparkStory::Ending() : SparkStory::Intro(ShownLevel));
	const TConstArrayView<FSparkLevelInfo> Levels = SparkData::Levels();
	const FLinearColor Lt = Mix(Srgb(SparkIntroUi::CyanHex), FLinearColor::White, 0.45f);
	const FLinearColor Soft = Mix(Tint, FLinearColor::White, 0.45f);
	const float BarMidY = 0.5f * Bar;
	const float BottomY = Screen.Y - 0.5f * Bar;
	const int32 Count = Panels.Num();
	if (Levels.IsValidIndex(ShownLevel))
	{
		P.Text(FSparkFlow::IsEnding() ? TEXT("THE LANTERN") : Levels[ShownLevel].Name, Font_Kicker, SparkIntroUi::Edge, BarMidY + 0.5f * CapHeight(10.0f), WithAlpha(Lt, 0.9f));
	}
	for (int32 i = 0; i < Count; ++i)
	{
		const float X = 0.5f * Screen.X + (i - 0.5f * (Count - 1)) * 34.0f;
		const float Lit = i <= Stage ? 0.9f : 0.22f;
		if (i == Stage)
		{
			P.Glow(FVector2f(X, BarMidY), 26.0f, 10.0f, Tint, 0.9f);
		}
		P.Line(FVector2f(X - 13.0f, BarMidY), FVector2f(X + 13.0f, BarMidY), 2.0f, White(Lit), White(Lit));
	}
	P.Text(FString::Printf(TEXT("%02d / %02d"), Stage + 1, Count), Font_Label, Screen.X - SparkIntroUi::Edge, BarMidY + 0.5f * CapHeight(8.0f), White(0.6f), 1.0f);
	P.Line(FVector2f(0.0f, Screen.Y - Bar), FVector2f(Screen.X * FMath::Clamp(StageClock / FMath::Max(Hold, 0.1f), 0.0f, 1.0f), Screen.Y - Bar), 2.0f, WithAlpha(Soft, 0.2f), WithAlpha(Soft, 0.95f));

	// The prompts, from the right: SKIP (which can be clicked), then NEXT.
	const FString SkipKey = bPad ? TEXT("B") : TEXT("ESC");
	const FString NextKey = bPad ? TEXT("A") : TEXT("SPACE");
	float X = Screen.X - SparkIntroUi::Edge;
	X -= P.Measure(TEXT("SKIP"), Font_Prompt);
	P.Text(TEXT("SKIP"), Font_Prompt, X, BottomY + 0.5f * CapHeight(9.0f), White(bSkipHot ? 1.0f : 0.6f));
	X -= KeyWidth(P, SkipKey, bPad) + 10.0f;
	Key(P, SkipKey, X, BottomY, bPad, bSkipHot ? 1.0f : 0.8f);
	SkipMin = FVector2f(X - 14.0f, BottomY - 24.0f);
	SkipMax = FVector2f(Screen.X - SparkIntroUi::Edge + 14.0f, BottomY + 24.0f);
	if (bSkipHot)
	{
		P.Line(FVector2f(SkipMin.X + 14.0f, BottomY + 20.0f), FVector2f(SkipMax.X - 14.0f, BottomY + 20.0f), 1.0f, WithAlpha(Lt, 0.9f), WithAlpha(Lt, 0.9f));
	}
	X -= 34.0f + P.Measure(TEXT("NEXT"), Font_Prompt);
	P.Text(TEXT("NEXT"), Font_Prompt, X, BottomY + 0.5f * CapHeight(9.0f), White(0.8f));
	X -= KeyWidth(P, NextKey, bPad) + 10.0f;
	Key(P, NextKey, X, BottomY, bPad, 1.0f);
}
