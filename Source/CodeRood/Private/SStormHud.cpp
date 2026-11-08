#include "SStormHud.h"

#include "DebrisOrbitComponent.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/PlatformMisc.h"
#include "Misc/App.h"
#include "Rendering/DrawElements.h"
#include "Rendering/SlateRenderer.h"
#include "StormPawn.h"
#include "StormSettings.h"
#include "Styling/CoreStyle.h"

namespace StormHud
{
	// Reference layout, in Slate units on a 1920x1080 screen.
	constexpr float Margin = 48.0f;
	constexpr float PanelRadius = 14.0f;
	constexpr float PanelBlur = 10.0f;            // backdrop blur behind panels; 0 turns it off

	constexpr float CardWidth = 440.0f;
	constexpr float CardHeight = 200.0f;
	constexpr float CardStrip = 6.0f;
	constexpr float CardPadLeft = 30.0f;
	constexpr float CardPadRight = 26.0f;

	constexpr float ReadoutWidth = 340.0f;
	constexpr float ReadoutHeight = 94.0f;
	constexpr float ReadoutColumn = 166.0f;

	constexpr float BannerTopFraction = 0.205f;   // of screen height
	constexpr float BannerHeight = 214.0f;
	constexpr float BannerExit = 3.7f;            // seconds until the banner starts to leave
	constexpr float BannerLength = 4.4f;
	constexpr float IntroBannerDelay = 1.2f;
	constexpr float FlashLength = 1.6f;

	const TCHAR* const Region = TEXT("BOLLENSTREEK");

	FLinearColor Srgb(uint32 Rgb, float Alpha = 1.0f)
	{
		FLinearColor Color(FColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF));
		Color.A = Alpha;
		return Color;
	}

	FLinearColor White(float Alpha) { return FLinearColor(1.0f, 1.0f, 1.0f, Alpha); }

	FLinearColor WithAlpha(FLinearColor Color, float Alpha)
	{
		Color.A *= Alpha;
		return Color;
	}

	FLinearColor PanelFill() { return Srgb(0x0A0E14, 0.78f); }

	struct FTierStyle
	{
		const TCHAR* Kicker;
		const TCHAR* Prefix;    // light part of the name ("CODE"); may be empty
		const TCHAR* Word;      // heavy part ("ORANJE")
		FLinearColor Accent;    // solid blocks: tag, flash
		FLinearColor Line;      // thin elements on dark glass: strip, bars, dots
		FLinearColor Text;      // the heavy word on dark glass
		FLinearColor OnAccent;  // text on an accent block
	};

	const FTierStyle& Style(int32 Tier)
	{
		static const FTierStyle Styles[] = {
			{ TEXT("WEERBERICHT"), TEXT(""), TEXT("STOFHOOS"), Srgb(0xF3E9D7), Srgb(0xF3E9D7), Srgb(0xF3E9D7), Srgb(0x111418) },
			{ TEXT("WEERALARM"), TEXT("CODE"), TEXT("GEEL"), Srgb(0xFFD200), Srgb(0xFFD200), Srgb(0xFFD200), Srgb(0x111418) },
			{ TEXT("WEERALARM"), TEXT("CODE"), TEXT("ORANJE"), Srgb(0xFF7A00), Srgb(0xFF7A00), Srgb(0xFF8F26), Srgb(0x111418) },
			{ TEXT("WEERALARM"), TEXT("CODE"), TEXT("ROOD"), Srgb(0xE3001B), Srgb(0xF0142E), Srgb(0xFF3B4E), Srgb(0xFFFFFF) },
			{ TEXT("NOODBERICHT"), TEXT("WINDKRACHT"), TEXT("12"), Srgb(0x5B1E8C), Srgb(0x8E44E0), Srgb(0xB98AFF), Srgb(0xFFFFFF) },
		};
		return Styles[FMath::Clamp(Tier, 0, 4)];
	}

	/** One deadpan line per banner, picked at random. */
	const TCHAR* const Subtitles[5][3] = {
		{ TEXT("Plaatselijk opwaaiende tulpenblaadjes."), TEXT("Verder overwegend zonnig."), TEXT("Lokaal kans op een omgewaaid tuinstoeltje.") },
		{ TEXT("Losse voorwerpen kunnen gaan vliegen. Ze vliegen al."), TEXT("Schapen wordt verzocht binnen te blijven."), TEXT("Zet uw fiets vast. Of neem er afscheid van.") },
		{ TEXT("Fietsen worden niet meer teruggevonden."), TEXT("Koeien wordt verzocht zich ergens aan vast te houden."), TEXT("Caravans gelden tot nader order als luchtvaartuig.") },
		{ TEXT("Blijf binnen, zolang er een binnen is."), TEXT("Daken zijn tot nader order optioneel."), TEXT("Verzekeraars nemen voorlopig de telefoon niet op.") },
		{ TEXT("Dit is geen oefening. Dit is ook geen weer meer."), TEXT("De kerktoren is zonder afscheid vertrokken."), TEXT("Nederland wordt tijdelijk verplaatst.") },
	};

	// Easing, on 0..1.
	float Phase(float Time, float Start, float Duration) { return FMath::Clamp((Time - Start) / Duration, 0.0f, 1.0f); }
	float EaseOutCubic(float T) { T = 1.0f - T; return 1.0f - T * T * T; }
	float EaseInCubic(float T) { return T * T * T; }
	float EaseOutExpo(float T) { return T >= 1.0f ? 1.0f : 1.0f - FMath::Pow(2.0f, -10.0f * T); }
	float EaseInExpo(float T) { return T <= 0.0f ? 0.0f : FMath::Pow(2.0f, 10.0f * (T - 1.0f)); }

	FSlateFontInfo Font(const ANSICHAR* Typeface, int32 Size, int32 Tracking)
	{
		FSlateFontInfo Info = FCoreStyle::GetDefaultFontStyle(Typeface, Size);
		Info.LetterSpacing = Tracking;
		return Info;
	}

	/** Roboto cap height for a Slate font size (points at 96 dpi). */
	float CapHeight(float Size) { return Size * (96.0f / 72.0f) * 0.711f; }

	/** 1250000 -> "1.250.000" */
	FString GroupThousands(int64 Value)
	{
		const FString Digits = FString::Printf(TEXT("%lld"), FMath::Abs(Value));
		FString Out;
		for (int32 i = 0; i < Digits.Len(); ++i)
		{
			if (i > 0 && (Digits.Len() - i) % 3 == 0)
			{
				Out.AppendChar(TEXT('.'));
			}
			Out.AppendChar(Digits[i]);
		}
		return Value < 0 ? TEXT("-") + Out : Out;
	}

	/** Dutch style: "4,2 kg", "850 kg", "1,4 ton", "62 ton", "1.250 ton". */
	void FormatMass(float Kg, FString& OutNumber, FString& OutUnit)
	{
		Kg = FMath::Max(Kg, 0.0f);
		if (Kg < 9.95f)
		{
			OutNumber = Kg < 0.05f ? FString(TEXT("0")) : FString::Printf(TEXT("%.1f"), Kg).Replace(TEXT("."), TEXT(","));
			OutUnit = TEXT("kg");
		}
		else if (Kg < 999.5f)
		{
			OutNumber = FString::FromInt(FMath::RoundToInt(Kg));
			OutUnit = TEXT("kg");
		}
		else if (Kg < 9950.0f)
		{
			OutNumber = FString::Printf(TEXT("%.1f"), Kg / 1000.0f).Replace(TEXT("."), TEXT(","));
			OutUnit = TEXT("ton");
		}
		else
		{
			OutNumber = GroupThousands(FMath::RoundToInt64(Kg / 1000.0f));
			OutUnit = TEXT("ton");
		}
	}

	/** Shaped text, measured in local (unscaled) units. */
	struct FRun
	{
		FShapedGlyphSequencePtr Glyphs;
		float Width = 0.0f;
		float Height = 0.0f;
		float Ascent = 0.0f;
	};

	/** Thin immediate-mode layer over the Slate draw elements. Every call gets its own layer, in call order. */
	class FPainter
	{
	public:
		FPainter(const FGeometry& InGeometry, FSlateWindowElementList& InElements, int32 InLayer, FSlateRoundedBoxBrush& InBrush)
			: Layer(InLayer)
			, Geometry(InGeometry)
			, Elements(InElements)
			, Brush(InBrush)
			, Scale(FMath::Max(InGeometry.Scale, 0.01f))
			, FontCache(FSlateApplication::Get().GetRenderer()->GetFontCache())
		{
		}

		int32 Layer;

		void Box(const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Fill, float Radius,
			const FLinearColor& Outline = FLinearColor::Transparent, float OutlineWidth = 0.0f)
		{
			const bool bOutline = OutlineWidth > 0.0f && Outline.A > 0.002f;
			if (Size.X <= 0.0f || Size.Y <= 0.0f || (Fill.A <= 0.002f && !bOutline))
			{
				return;
			}
			Radius = FMath::Min(Radius, 0.5f * FMath::Min(Size.X, Size.Y));
			Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
			Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			Brush.OutlineSettings.Color = bOutline ? Outline : FLinearColor::Transparent;
			Brush.OutlineSettings.Width = bOutline ? OutlineWidth : 0.0f;
			Brush.OutlineSettings.bUseBrushTransparency = false;
			FSlateDrawElement::MakeBox(Elements, ++Layer, Paint(Pos, Size), &Brush, ESlateDrawEffect::None, Fill);
		}

		/** Stops are in the rectangle's local space; Orient_Vertical runs left to right, Orient_Horizontal top to bottom. */
		void Gradient(const FVector2f& Pos, const FVector2f& Size, TArray<FSlateGradientStop> Stops, EOrientation Orientation, float Radius = 0.0f)
		{
			if (Size.X <= 0.0f || Size.Y <= 0.0f)
			{
				return;
			}
			FSlateDrawElement::MakeGradient(Elements, ++Layer, Paint(Pos, Size), MoveTemp(Stops), Orientation, ESlateDrawEffect::None, FVector4f(Radius));
		}

		/** Frosted glass: blurs what is already on screen behind the rectangle. */
		void Blur(const FVector2f& Pos, const FVector2f& Size, float Strength, float Radius)
		{
			if (Strength < 0.1f || Size.X < 1.0f || Size.Y < 1.0f || !FPlatformMisc::SupportsBackbufferSampling())
			{
				return;
			}
			// Same kernel and downsampling choice as SBackgroundBlur.
			const FGeometry Child = Geometry.MakeChild(Size, FSlateLayoutTransform(Pos));
			const FSlateRect Rect = Child.GetRenderBoundingRect();
			int32 Kernel = FMath::RoundToInt(Strength * 3.0f);
			int32 Downsample = 0;
			if (Kernel > 9)
			{
				Downsample = Kernel >= 64 ? (Kernel >= 96 ? 4 : 3) : 2;
				Kernel /= Downsample;
			}
			Kernel = FMath::Clamp(Kernel % 2 == 0 ? Kernel + 1 : Kernel, 3, 255);
			float Computed = FMath::Max(0.5f, Strength);
			int32 Width = FMath::RoundToInt(Rect.GetSize().X);
			int32 Height = FMath::RoundToInt(Rect.GetSize().Y);
			if (Downsample > 0)
			{
				Width = FMath::DivideAndRoundUp(Width, Downsample);
				Height = FMath::DivideAndRoundUp(Height, Downsample);
				Computed /= Downsample;
			}
			if (Width <= 0 || Height <= 0)
			{
				return;
			}
			const FPaintGeometry BlurGeometry(Rect.GetTopLeft(), Rect.GetSize(), Child.GetAccumulatedLayoutTransform().GetScale());
			Elements.PushClip(FSlateClippingZone(Child));
			FSlateDrawElement::MakePostProcessBlur(Elements, ++Layer, BlurGeometry,
				FVector4f(static_cast<float>(Kernel), Computed, static_cast<float>(Width), static_cast<float>(Height)), Downsample, FVector4f(Radius * Scale));
			Elements.PopClip();
		}

		void PushClip(const FVector2f& Pos, const FVector2f& Size)
		{
			Elements.PushClip(FSlateClippingZone(Paint(Pos, FVector2f(FMath::Max(Size.X, 0.0f), FMath::Max(Size.Y, 0.0f)))));
		}

		void PopClip() { Elements.PopClip(); }

		/** Shapes at the final render scale, so glyphs are rasterized crisp and letter spacing is applied. */
		FRun Shape(const FString& String, const FSlateFontInfo& FontInfo) const
		{
			FRun Run;
			if (String.IsEmpty())
			{
				return Run;
			}
			const FShapedGlyphSequenceRef Glyphs = FontCache->ShapeUnidirectionalText(String, FontInfo, Scale, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::Auto);
			Run.Glyphs = Glyphs;
			Run.Width = Glyphs->GetMeasuredWidth() / Scale;
			Run.Height = Glyphs->GetMaxTextHeight() / Scale;
			Run.Ascent = (Glyphs->GetMaxTextHeight() + Glyphs->GetTextBaseline()) / Scale;
			return Run;
		}

		/** Draws a run with its baseline at Baseline. */
		void Text(const FRun& Run, float X, float Baseline, const FLinearColor& Color)
		{
			if (!Run.Glyphs.IsValid() || Color.A <= 0.002f)
			{
				return;
			}
			FSlateDrawElement::MakeShapedText(Elements, ++Layer, Paint(FVector2f(X, Baseline - Run.Ascent), FVector2f(Run.Width, Run.Height)),
				Run.Glyphs.ToSharedRef(), ESlateDrawEffect::None, Color, FLinearColor::Transparent);
		}

	private:
		FPaintGeometry Paint(const FVector2f& Pos, const FVector2f& Size) const
		{
			return Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos));
		}

		const FGeometry& Geometry;
		FSlateWindowElementList& Elements;
		FSlateRoundedBoxBrush& Brush;
		float Scale;
		TSharedRef<FSlateFontCache> FontCache;
	};
}

using namespace StormHud;

SStormHud::SStormHud()
	: BoxBrush(FLinearColor::White, 0.0f)
{
}

void SStormHud::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);

	// Tracking is in 1/1000 of the point size and Slate truncates it to whole pixels, so these values
	// are picked to land on whole pixels at both 1080p and 1440p.
	KickerFont = Font("Bold", 10, 300);
	PrefixFont = Font("Light", 32, 32);
	WordFont = Font("Black", 32, 32);
	NumberFont = Font("Light", 30, 0);
	UnitFont = Font("Medium", 15, 0);
	FooterFont = Font("Bold", 10, 150);
	FooterStrongFont = Font("Black", 10, 150);
	TagFont = Font("Black", 11, 280);
	BannerPrefixFont = Font("Light", 64, 24);
	BannerWordFont = Font("Black", 64, 24);
	BannerSubFont = Font("Regular", 19, 0);
	CaptionFont = Font("Bold", 9, 340);

	PreviousAccent = Style(0).Line;
	FlashColor = Style(0).Accent;
}

void SStormHud::SetStorm(AStormPawn* InStorm)
{
	if (Storm.Get() != InStorm)
	{
		Storm = InStorm;
		bHasStorm = false;
	}
}

FVector2D SStormHud::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D(1920.0, 1080.0);
}

// ---------------------------------------------------------------------------------------------
// State

void SStormHud::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Engine frame time rather than Slate's wall clock, so fixed-step captures animate at the right speed.
	Advance(FMath::Clamp(static_cast<float>(FApp::GetDeltaTime()), 0.0f, 0.1f));
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SStormHud::Advance(float DeltaTime)
{
	HudTime += DeltaTime;
	StormTime += DeltaTime;
	SinceTierChange += DeltaTime;
	SinceTierUp += DeltaTime;
	FlashTime += DeltaTime;

	if (bBannerActive)
	{
		BannerTime += DeltaTime;
		if (BannerTime >= BannerLength)
		{
			bBannerActive = false;
			if (PendingBannerTier >= 0)
			{
				const int32 Next = PendingBannerTier;
				PendingBannerTier = -1;
				StartBanner(Next);
			}
		}
	}

	const AStormPawn* Pawn = Storm.Get();
	if (!Pawn)
	{
		bHasStorm = false;
		return;
	}

	const TArray<float>& Thresholds = UStormSettings::Get().TierThresholdsKg;
	const int32 NewTier = Pawn->GetTier();
	MassKg = Pawn->GetAbsorbedKg();
	const float Lo = Thresholds.IsValidIndex(NewTier - 1) ? Thresholds[NewTier - 1] : 0.0f;
	const float Hi = Thresholds.IsValidIndex(NewTier) ? Thresholds[NewTier] : 0.0f;
	Progress = Hi > Lo ? FMath::Clamp((MassKg - Lo) / (Hi - Lo), 0.0f, 1.0f) : 1.0f;
	NextThresholdKg = Hi;

	// Wind gauge: dramatic but plausible. Each code starts at a real-world speed (dust devil, EF0, EF2,
	// EF3, EF5) and climbs log-wise with mass; travel speed adds on the leading flank; a slow wobble
	// keeps the needle alive.
	static const float WindAnchors[] = { 35.0f, 110.0f, 175.0f, 250.0f, 330.0f, 420.0f };
	const float WindLo = FMath::Max(Lo, 1.0f);
	const float WindHi = Hi > Lo ? Hi : WindLo * 4.0f;
	const float Along = FMath::Clamp(FMath::Loge(FMath::Max(MassKg, 1.0f) / WindLo) / FMath::Loge(WindHi / WindLo), 0.0f, 1.0f);
	const int32 Anchor = FMath::Clamp(NewTier, 0, 4);
	float Wind = FMath::Lerp(WindAnchors[Anchor], WindAnchors[Anchor + 1], Along);
	Wind += Pawn->GetStormVelocity().Size2D() * 0.036f * 0.6f;
	Wind *= 1.0f + 0.035f * FMath::Sin(HudTime * 0.83f) * FMath::Sin(HudTime * 0.31f + 1.3f) + 0.012f * FMath::Sin(HudTime * 2.7f);

	const UDebrisOrbitComponent* Orbit = Pawn->GetDebrisOrbit();
	const float Debris = Orbit ? static_cast<float>(Orbit->GetParticleCount()) : 0.0f;

	if (!bHasStorm)
	{
		// First sight of this storm: show it as it is, no catch-up animation.
		bHasStorm = true;
		StormTime = 0.0f;
		Tier = NewTier;
		DisplayMassKg = MassKg;
		DisplayProgress = Progress;
		DisplayWindKmh = Wind;
		DisplayDebris = Debris;
		PreviousAccent = Style(Tier).Line;
	}
	if (NewTier != Tier)
	{
		OnTierChanged(NewTier);
	}
	if (AnnouncedTier < 0 && StormTime >= IntroBannerDelay)
	{
		AnnouncedTier = Tier;
		StartBanner(Tier);
	}

	// Rolling counters. Mass rolls in log space so a jump from 2 to 2000 kg still reads as a roll.
	const float MassBlend = 1.0f - FMath::Exp(-DeltaTime * 6.0f);
	DisplayMassKg = FMath::Exp(FMath::Lerp(FMath::Loge(1.0f + DisplayMassKg), FMath::Loge(1.0f + MassKg), MassBlend)) - 1.0f;
	DisplayProgress = FMath::Lerp(DisplayProgress, Progress, 1.0f - FMath::Exp(-DeltaTime * 5.0f));
	DisplayWindKmh = FMath::Lerp(DisplayWindKmh, Wind, 1.0f - FMath::Exp(-DeltaTime * 2.5f));
	DisplayDebris = FMath::Lerp(DisplayDebris, Debris, 1.0f - FMath::Exp(-DeltaTime * 8.0f));
}

void SStormHud::OnTierChanged(int32 NewTier)
{
	// Cross-fade the accent from whatever is on screen right now.
	PreviousAccent = FMath::Lerp(PreviousAccent, Style(Tier).Line, EaseOutCubic(Phase(SinceTierChange, 0.0f, 0.5f)));
	SinceTierChange = 0.0f;
	if (NewTier > Tier)
	{
		SinceTierUp = 0.0f;
		DisplayProgress = 0.0f;
	}
	else
	{
		DisplayProgress = 1.0f;
	}
	Tier = NewTier;

	// Only a new record gets the broadcast; dropping a code and climbing back just pulses the card.
	if (NewTier > AnnouncedTier)
	{
		AnnouncedTier = NewTier;
		FlashTime = 0.0f;
		FlashColor = Style(NewTier).Accent;
		StartBanner(NewTier);
	}
}

void SStormHud::StartBanner(int32 InTier)
{
	if (bBannerActive)
	{
		// A new code while one is still on air: hurry it off, then show the new one.
		PendingBannerTier = InTier;
		BannerTime = FMath::Max(BannerTime, BannerExit);
		return;
	}
	bBannerActive = true;
	BannerTier = FMath::Clamp(InTier, 0, 4);
	BannerTime = 0.0f;
	BannerLine = FMath::RandRange(0, 2);
}

// ---------------------------------------------------------------------------------------------
// Paint

int32 SStormHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return LayerId;
	}

	FPainter P(AllottedGeometry, OutDrawElements, LayerId, BoxBrush);
	const FVector2f Screen = AllottedGeometry.GetLocalSize();

	PaintEdgeFlash(P, Screen);
	if (bHasStorm)
	{
		PaintReadout(P, Screen);
		PaintCard(P, Screen);
	}
	if (bBannerActive)
	{
		PaintBanner(P, Screen);
	}
	return P.Layer;
}

void SStormHud::PaintEdgeFlash(FPainter& P, const FVector2f& Screen) const
{
	if (FlashTime >= FlashLength)
	{
		return;
	}
	const float Envelope = FlashTime < 0.07f ? FlashTime / 0.07f : FMath::Exp(-(FlashTime - 0.07f) / 0.42f);
	const FLinearColor Edge = WithAlpha(FlashColor, 0.5f * Envelope);
	const FLinearColor Mid = WithAlpha(FlashColor, 0.14f * Envelope);
	const FLinearColor Clear = WithAlpha(FlashColor, 0.0f);
	const float Depth = Screen.Y * 0.16f;

	P.Gradient(FVector2f(0.0f, 0.0f), FVector2f(Depth, Screen.Y),
		{ FSlateGradientStop(FVector2f(0.0f, 0.0f), Edge), FSlateGradientStop(FVector2f(Depth * 0.35f, 0.0f), Mid), FSlateGradientStop(FVector2f(Depth, 0.0f), Clear) }, Orient_Vertical);
	P.Gradient(FVector2f(Screen.X - Depth, 0.0f), FVector2f(Depth, Screen.Y),
		{ FSlateGradientStop(FVector2f(0.0f, 0.0f), Clear), FSlateGradientStop(FVector2f(Depth * 0.65f, 0.0f), Mid), FSlateGradientStop(FVector2f(Depth, 0.0f), Edge) }, Orient_Vertical);
	P.Gradient(FVector2f(0.0f, 0.0f), FVector2f(Screen.X, Depth),
		{ FSlateGradientStop(FVector2f(0.0f, 0.0f), Edge), FSlateGradientStop(FVector2f(0.0f, Depth * 0.35f), Mid), FSlateGradientStop(FVector2f(0.0f, Depth), Clear) }, Orient_Horizontal);
	P.Gradient(FVector2f(0.0f, Screen.Y - Depth), FVector2f(Screen.X, Depth),
		{ FSlateGradientStop(FVector2f(0.0f, 0.0f), Clear), FSlateGradientStop(FVector2f(0.0f, Depth * 0.65f), Mid), FSlateGradientStop(FVector2f(0.0f, Depth), Edge) }, Orient_Horizontal);
}

void SStormHud::PaintPanel(FPainter& P, const FVector2f& Pos, const FVector2f& Size, float Alpha, const FLinearColor& Glow, float GlowAmount) const
{
	// Soft drop shadow: stacked rounded boxes, each wider and fainter.
	static const float Spread[] = { 2.0f, 6.0f, 12.0f, 20.0f };
	static const float Opacity[] = { 0.10f, 0.07f, 0.045f, 0.025f };
	for (int32 i = 0; i < 4; ++i)
	{
		const float S = Spread[i];
		P.Box(Pos + FVector2f(-S, 6.0f - S), Size + FVector2f(2.0f * S, 2.0f * S), FLinearColor(0.0f, 0.0f, 0.0f, Opacity[i] * Alpha), PanelRadius + S);
	}
	// Accent halo when the code changes.
	if (GlowAmount > 0.01f)
	{
		for (int32 i = 0; i < 3; ++i)
		{
			const float S = Spread[i];
			P.Box(Pos - FVector2f(S, S), Size + FVector2f(2.0f * S, 2.0f * S), WithAlpha(Glow, Opacity[i] * 3.5f * GlowAmount * Alpha), PanelRadius + S);
		}
	}

	P.Blur(Pos, Size, PanelBlur * Alpha, PanelRadius);
	const FLinearColor Outline = FMath::Lerp(White(0.09f), WithAlpha(Glow, 0.9f), GlowAmount);
	P.Box(Pos, Size, WithAlpha(PanelFill(), Alpha), PanelRadius, WithAlpha(Outline, Alpha), 1.0f);

	// Glass sheen along the top edge.
	P.Gradient(Pos, FVector2f(Size.X, Size.Y * 0.5f),
		{ FSlateGradientStop(FVector2f(0.0f, 0.0f), White(0.055f * Alpha)), FSlateGradientStop(FVector2f(0.0f, Size.Y * 0.5f), White(0.0f)) },
		Orient_Horizontal, PanelRadius);
}

void SStormHud::PaintCard(FPainter& P, const FVector2f& Screen) const
{
	const float A = EaseOutCubic(Phase(StormTime, 0.35f, 0.7f));
	if (A <= 0.0f)
	{
		return;
	}
	const FTierStyle& Now = Style(Tier);
	const FLinearColor Line = FMath::Lerp(PreviousAccent, Now.Line, EaseOutCubic(Phase(SinceTierChange, 0.0f, 0.5f)));
	const float Pulse = SinceTierUp < 4.0f ? FMath::Exp(-SinceTierUp / 0.7f) : 0.0f;

	const FVector2f Pos(Margin - 24.0f * (1.0f - A), Screen.Y - Margin - CardHeight);
	const FVector2f Size(CardWidth, CardHeight);
	PaintPanel(P, Pos, Size, A, Now.Line, Pulse);

	// Color strip: the card's own rounded shape, clipped to its left edge.
	P.PushClip(Pos, FVector2f(CardStrip, CardHeight));
	P.Box(Pos, Size, WithAlpha(Line, A), PanelRadius);
	P.PopClip();

	const float X = Pos.X + CardPadLeft;
	const float Right = Pos.X + CardWidth - CardPadRight;

	// Kicker row, with a live dot.
	const float KickerBase = Pos.Y + 24.0f + CapHeight(10.0f);
	constexpr float Dot = 7.0f;
	const float DotY = KickerBase - CapHeight(10.0f) * 0.5f - Dot * 0.5f;
	const float Beat = FMath::Fmod(HudTime, 1.6f) / 1.6f;
	const float Ring = Dot + 10.0f * EaseOutCubic(Beat);
	P.Box(FVector2f(X + 0.5f * (Dot - Ring), DotY + 0.5f * (Dot - Ring)), FVector2f(Ring, Ring), WithAlpha(Line, 0.45f * (1.0f - Beat) * A), 0.5f * Ring);
	P.Box(FVector2f(X, DotY), FVector2f(Dot, Dot), WithAlpha(Line, A), 0.5f * Dot);
	P.Text(P.Shape(Now.Kicker, KickerFont), X + Dot + 9.0f, KickerBase, White(0.62f * A));
	const FRun Where = P.Shape(Region, KickerFont);
	P.Text(Where, Right - Where.Width, KickerBase, White(0.36f * A));

	// Code name: light prefix, heavy word in the code's color. A new name rises into place.
	const float NameIn = EaseOutCubic(Phase(SinceTierChange, 0.0f, 0.45f));
	const float NameBase = KickerBase + 16.0f + CapHeight(32.0f);
	float NameX = X;
	if (*Now.Prefix)
	{
		const FRun Prefix = P.Shape(Now.Prefix, PrefixFont);
		P.Text(Prefix, NameX, NameBase + 8.0f * (1.0f - NameIn), White(0.92f * A * NameIn));
		NameX += Prefix.Width + 32.0f * (96.0f / 72.0f) * 0.26f;
	}
	P.Text(P.Shape(Now.Word, WordFont), NameX, NameBase + 8.0f * (1.0f - NameIn), WithAlpha(Now.Text, A * NameIn));

	// Carried mass.
	FString Number, Unit;
	FormatMass(DisplayMassKg, Number, Unit);
	const float MassBase = NameBase + 22.0f + CapHeight(30.0f);
	const FRun Digits = P.Shape(Number, NumberFont);
	P.Text(Digits, X - 1.0f, MassBase, White(0.97f * A));
	P.Text(P.Shape(Unit, UnitFont), X - 1.0f + Digits.Width + 7.0f, MassBase, White(0.6f * A));
	const FRun Carried = P.Shape(TEXT("MEEGEVOERD"), KickerFont);
	P.Text(Carried, Right - Carried.Width, MassBase, White(0.36f * A));

	// Progress to the next code, in the next code's color.
	constexpr float BarHeight = 5.0f;
	const float BarY = MassBase + 18.0f;
	const float BarWidth = Right - X;
	const FLinearColor BarColor = Tier < 3 ? Style(Tier + 1).Line : Now.Line;
	P.Box(FVector2f(X, BarY), FVector2f(BarWidth, BarHeight), White(0.10f * A), 0.5f * BarHeight);
	const float Fill = BarWidth * (Tier >= 4 ? 1.0f : FMath::Clamp(DisplayProgress, 0.0f, 1.0f));
	if (Fill >= 1.0f)
	{
		P.Box(FVector2f(X, BarY - 3.0f), FVector2f(Fill, BarHeight + 6.0f), WithAlpha(BarColor, 0.16f * A), 0.5f * (BarHeight + 6.0f));
		P.Box(FVector2f(X, BarY), FVector2f(Fill, BarHeight), WithAlpha(BarColor, A), FMath::Min(0.5f * BarHeight, 0.5f * Fill));

		// A slow sheen travels along the filled part.
		constexpr float SheenWidth = 80.0f;
		const float Travel = FMath::Fmod(HudTime, 2.8f) / 2.8f;
		P.PushClip(FVector2f(X, BarY), FVector2f(Fill, BarHeight));
		P.Gradient(FVector2f(X - SheenWidth + (Fill + SheenWidth) * Travel, BarY), FVector2f(SheenWidth, BarHeight),
			{ FSlateGradientStop(FVector2f(0.0f, 0.0f), White(0.0f)), FSlateGradientStop(FVector2f(0.5f * SheenWidth, 0.0f), White(0.45f * A)), FSlateGradientStop(FVector2f(SheenWidth, 0.0f), White(0.0f)) },
			Orient_Vertical);
		P.PopClip();
	}

	// Footer: how far it is to the next code. Code Rood keeps quiet about what lies beyond it.
	const float FootBase = BarY + BarHeight + 15.0f + CapHeight(10.0f);
	if (Tier < 3)
	{
		FString RemainNumber, RemainUnit;
		FormatMass(FMath::Max(NextThresholdKg - DisplayMassKg, 0.0f), RemainNumber, RemainUnit);
		const FRun Lead = P.Shape(FString::Printf(TEXT("NOG %s %s TOT "), *RemainNumber, *RemainUnit.ToUpper()), FooterFont);
		P.Text(Lead, X, FootBase, White(0.5f * A));
		const FTierStyle& Next = Style(Tier + 1);
		P.Text(P.Shape(FString::Printf(TEXT("%s %s"), Next.Prefix, Next.Word), FooterStrongFont), X + Lead.Width, FootBase, WithAlpha(Next.Text, A));
		const FRun Percent = P.Shape(FString::Printf(TEXT("%d%%"), FMath::FloorToInt(FMath::Clamp(DisplayProgress, 0.0f, 1.0f) * 100.0f)), FooterFont);
		P.Text(Percent, Right - Percent.Width, FootBase, White(0.7f * A));
	}
	else
	{
		P.Text(P.Shape(Tier == 3 ? TEXT("HOOGSTE CODE BEREIKT") : TEXT("BUITEN DE SCHAAL"), FooterFont), X, FootBase, White(0.55f * A));
	}
}

void SStormHud::PaintReadout(FPainter& P, const FVector2f& Screen) const
{
	const float A = EaseOutCubic(Phase(StormTime, 0.5f, 0.7f));
	if (A <= 0.0f)
	{
		return;
	}
	const FVector2f Pos(Screen.X - Margin - ReadoutWidth + 24.0f * (1.0f - A), Margin);
	PaintPanel(P, Pos, FVector2f(ReadoutWidth, ReadoutHeight), A, FLinearColor::White, 0.0f);

	const float X1 = Pos.X + 24.0f;
	const float X2 = X1 + ReadoutColumn;
	const float LabelBase = Pos.Y + 22.0f + CapHeight(10.0f);
	const float ValueBase = LabelBase + 14.0f + CapHeight(30.0f);

	P.Box(FVector2f(X2 - 22.0f, Pos.Y + 20.0f), FVector2f(1.0f, ReadoutHeight - 40.0f), White(0.10f * A), 0.0f);

	P.Text(P.Shape(TEXT("WIND"), KickerFont), X1, LabelBase, White(0.5f * A));
	const FRun Wind = P.Shape(FString::FromInt(FMath::RoundToInt(DisplayWindKmh)), NumberFont);
	P.Text(Wind, X1 - 1.0f, ValueBase, White(0.97f * A));
	P.Text(P.Shape(TEXT("km/h"), UnitFont), X1 - 1.0f + Wind.Width + 7.0f, ValueBase, White(0.6f * A));

	P.Text(P.Shape(TEXT("IN DE LUCHT"), KickerFont), X2, LabelBase, White(0.5f * A));
	P.Text(P.Shape(GroupThousands(FMath::RoundToInt64(DisplayDebris)), NumberFont), X2 - 1.0f, ValueBase, White(0.97f * A));
}

void SStormHud::PaintBanner(FPainter& P, const FVector2f& Screen) const
{
	const FTierStyle& S = Style(BannerTier);
	const float T = BannerTime;
	const float W = Screen.X;
	const float Top = FMath::RoundToFloat(Screen.Y * BannerTopFraction);
	constexpr float LineHeight = 3.0f;

	// The accent line leads the band in from the left; both leave to the right.
	const float LineLeft = W * EaseInExpo(Phase(T, BannerExit + 0.2f, 0.5f));
	const float LineRight = W * EaseOutExpo(Phase(T, 0.0f, 0.5f));
	const float BandLeft = W * EaseInExpo(Phase(T, BannerExit + 0.1f, 0.5f));
	const float BandRight = W * EaseOutExpo(Phase(T, 0.06f, 0.6f));

	if (BandRight - BandLeft > 1.0f)
	{
		const FVector2f BandPos(BandLeft, Top + LineHeight);
		const FVector2f BandSize(BandRight - BandLeft, BannerHeight - LineHeight);
		P.Blur(BandPos, BandSize, PanelBlur, 0.0f);
		// Dark glass that thins out to the right, so the sky keeps reading through. Fixed to the screen
		// and revealed by the clip, so the wipe doesn't drag the gradient along.
		P.PushClip(BandPos, BandSize);
		P.Gradient(FVector2f(0.0f, Top + LineHeight), FVector2f(W, BannerHeight - LineHeight),
			{ FSlateGradientStop(FVector2f(0.0f, 0.0f), Srgb(0x0A0E14, 0.86f)), FSlateGradientStop(FVector2f(0.6f * W, 0.0f), Srgb(0x0A0E14, 0.74f)), FSlateGradientStop(FVector2f(W, 0.0f), Srgb(0x0A0E14, 0.5f)) },
			Orient_Vertical);
		P.Box(FVector2f(0.0f, Top + BannerHeight - 1.0f), FVector2f(W, 1.0f), White(0.08f), 0.0f);
		P.PopClip();
	}
	if (LineRight - LineLeft > 1.0f)
	{
		P.Box(FVector2f(LineLeft, Top), FVector2f(LineRight - LineLeft, LineHeight), S.Line, 0.0f);
	}

	// Content leaves a beat before the band does, sliding back behind the margin it came from.
	const float Leave = EaseInCubic(Phase(T, BannerExit, 0.35f));
	const float Fade = 1.0f - Leave;
	if (Fade <= 0.0f)
	{
		return;
	}
	const float X = Margin - 60.0f * Leave;
	P.PushClip(FVector2f(Margin - 6.0f, Top), FVector2f(W, BannerHeight));

	// Kicker tag, wiped on from the left.
	constexpr float TagHeight = 28.0f;
	const float TagTop = Top + LineHeight + 28.0f;
	const float TagBase = TagTop + 0.5f * TagHeight + 0.5f * CapHeight(11.0f);
	const float TagIn = EaseOutCubic(Phase(T, 0.22f, 0.4f));
	const FRun KickerTag = P.Shape(S.Kicker, TagFont);
	const float TagWidth = KickerTag.Width + 26.0f;
	if (TagIn > 0.0f)
	{
		P.PushClip(FVector2f(X, TagTop - 2.0f), FVector2f(TagWidth * TagIn, TagHeight + 4.0f));
		P.Box(FVector2f(X, TagTop), FVector2f(TagWidth, TagHeight), WithAlpha(S.Accent, Fade), 4.0f);
		P.Text(KickerTag, X + 13.0f, TagBase, WithAlpha(S.OnAccent, Fade));
		P.PopClip();
		P.Text(P.Shape(Region, KickerFont), X + TagWidth + 16.0f, TagBase - 0.5f * (CapHeight(11.0f) - CapHeight(10.0f)), White(0.6f * Fade * TagIn));
	}

	// Title: slides out from behind the margin while its letter spacing tightens.
	const float TitleBase = TagTop + TagHeight + 22.0f + CapHeight(64.0f);
	const float TitleT = Phase(T, 0.30f, 0.75f);
	if (TitleT > 0.0f)
	{
		const float TitleIn = EaseOutCubic(TitleT);
		FSlateFontInfo TitlePrefixFont = BannerPrefixFont;
		FSlateFontInfo TitleWordFont = BannerWordFont;
		TitlePrefixFont.LetterSpacing = TitleWordFont.LetterSpacing = FMath::RoundToInt(FMath::Lerp(420.0f, 24.0f, TitleIn));
		const float TitleAlpha = Fade * FMath::Clamp(TitleT * 2.5f, 0.0f, 1.0f);
		float TitleX = X - 40.0f * (1.0f - TitleIn);
		if (*S.Prefix)
		{
			const FRun Prefix = P.Shape(S.Prefix, TitlePrefixFont);
			P.Text(Prefix, TitleX, TitleBase, White(0.95f * TitleAlpha));
			TitleX += Prefix.Width + 64.0f * (96.0f / 72.0f) * 0.26f;
		}
		P.Text(P.Shape(S.Word, TitleWordFont), TitleX, TitleBase, WithAlpha(S.Text, TitleAlpha));
	}

	// Deadpan subtitle.
	const float SubIn = EaseOutCubic(Phase(T, 0.62f, 0.5f));
	if (SubIn > 0.0f)
	{
		P.Text(P.Shape(Subtitles[BannerTier][BannerLine], BannerSubFont), X, TitleBase + 46.0f + 8.0f * (1.0f - SubIn), White(0.86f * Fade * SubIn));
	}
	P.PopClip();

	// The warning ladder on the right: Geel, Oranje, Rood and one more nobody talks about.
	constexpr int32 Chips = 4;
	constexpr float ChipWidth = 58.0f;
	constexpr float ChipHeight = 6.0f;
	constexpr float ChipGap = 6.0f;
	const float LadderWidth = Chips * ChipWidth + (Chips - 1) * ChipGap;
	if (W < 1400.0f)
	{
		return;
	}
	const float LadderX = W - Margin - LadderWidth - 60.0f * Leave;
	const float ChipY = TitleBase - 0.5f * CapHeight(64.0f) - 0.5f * ChipHeight;
	const float LadderIn = EaseOutCubic(Phase(T, 0.4f, 0.4f));
	const FRun Caption = P.Shape(TEXT("WAARSCHUWINGSNIVEAU"), CaptionFont);
	P.Text(Caption, LadderX + LadderWidth - Caption.Width, ChipY - 14.0f, White(0.45f * Fade * LadderIn));
	for (int32 i = 0; i < Chips; ++i)
	{
		const int32 ChipTier = i + 1;
		const float Appear = EaseOutCubic(Phase(T, 0.45f + 0.06f * i, 0.35f)) * Fade;
		const FVector2f ChipPos(LadderX + i * (ChipWidth + ChipGap), ChipY);
		P.Box(ChipPos, FVector2f(ChipWidth, ChipHeight), White(0.12f * Appear), 0.5f * ChipHeight);
		if (ChipTier > BannerTier)
		{
			continue;
		}
		const bool bNew = ChipTier == BannerTier;
		const float FillIn = bNew ? EaseOutCubic(Phase(T, 0.85f, 0.4f)) : 1.0f;
		const FLinearColor ChipColor = Style(ChipTier).Line;
		if (bNew && T > 0.85f)
		{
			const float Glow = FMath::Exp(-(T - 0.85f) / 0.8f);
			P.Box(ChipPos - FVector2f(4.0f, 4.0f), FVector2f(ChipWidth + 8.0f, ChipHeight + 8.0f), WithAlpha(ChipColor, 0.35f * Glow * Appear), 0.5f * ChipHeight + 4.0f);
		}
		P.Box(ChipPos, FVector2f(ChipWidth * FillIn, ChipHeight), WithAlpha(ChipColor, Appear), FMath::Min(0.5f * ChipHeight, 0.5f * ChipWidth * FillIn));
	}
}
