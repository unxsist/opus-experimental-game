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
	constexpr float CardHeight = 240.0f;
	constexpr float CardStrip = 6.0f;
	constexpr float CardPadLeft = 30.0f;
	constexpr float CardPadRight = 26.0f;

	constexpr float EnergyLow = 0.25f;            // below this the storm reads as weakened...
	constexpr float EnergyRecover = 0.29f;        // ...until it climbs back above this, so the edge doesn't flicker
	constexpr int32 EnergySegments = 20;

	constexpr float ReadoutWidth = 340.0f;
	constexpr float ReadoutHeight = 94.0f;
	constexpr float ReadoutColumn = 166.0f;

	constexpr float BannerTopFraction = 0.205f;   // of screen height
	constexpr float BannerHeight = 214.0f;
	constexpr float BannerExit = 3.7f;            // seconds until the banner starts to leave
	constexpr float BannerLength = 4.4f;
	constexpr float IntroBannerDelay = 1.2f;
	constexpr float FlashLength = 1.6f;

	// The collapse takes 7 s: its banner starts once the funnel visibly falters and is gone a beat
	// before the results come on.
	constexpr int32 EndOfStorm = 5;               // banner id, after the five codes
	constexpr float EndBannerDelay = 0.5f;
	constexpr float EndBannerExit = 5.0f;
	constexpr float EndBannerLength = 5.7f;

	constexpr float ResultsWidth = 1104.0f;
	constexpr float ResultsPadLeft = 56.0f;
	constexpr float ResultsPadRight = 52.0f;
	constexpr float ResultsDelay = 0.25f;         // after the run is over
	constexpr int32 TallyColumns = 3;
	constexpr int32 TallyMax = 6;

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

	/** The storm has raged out; everything it carried is on its way down. */
	const TCHAR* const EndSubtitles[3] = {
		TEXT("Vanavond buien van tuinmeubilair, later opklaringen."),
		TEXT("Wat omhoog ging, komt nu naar beneden."),
		TEXT("De wind is gaan liggen. De rest valt nog."),
	};

	// Easing, on 0..1.
	float Phase(float Time, float Start, float Duration) { return FMath::Clamp((Time - Start) / Duration, 0.0f, 1.0f); }
	float EaseOutCubic(float T) { T = 1.0f - T; return 1.0f - T * T * T; }
	float EaseInCubic(float T) { return T * T * T; }
	float EaseInOutCubic(float T) { return T < 0.5f ? 4.0f * T * T * T : 1.0f - 4.0f * (1.0f - T) * (1.0f - T) * (1.0f - T); }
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

	/** 4.25 -> "4,3"; a whole result drops its decimal ("1,0" -> "1"). */
	FString Decimal(double Value)
	{
		FString Out = FString::Printf(TEXT("%.1f"), Value).Replace(TEXT("."), TEXT(","));
		if (Out.EndsWith(TEXT(",0")))
		{
			Out.LeftChopInline(2);
		}
		return Out;
	}

	/** Dutch style, after the euro sign: "850", "850.000", "4,2" miljoen, "42" miljoen, "1,3" miljard. */
	void FormatEuros(double Euros, FString& OutNumber, FString& OutSuffix)
	{
		const int64 Whole = FMath::Max<int64>(FMath::RoundToInt64(Euros), 0);
		OutSuffix.Reset();
		if (Whole < 1000000)
		{
			OutNumber = GroupThousands(Whole);
			return;
		}
		const bool bBillions = Euros >= 999.5e6;
		const double Value = Euros / (bBillions ? 1e9 : 1e6);
		OutNumber = Value < 9.95 ? Decimal(Value) : GroupThousands(FMath::RoundToInt64(Value));
		OutSuffix = bBillions ? TEXT("miljard") : TEXT("miljoen");
	}

	/** "3,8" (km); from 100 km whole numbers. */
	FString FormatKm(double Km)
	{
		Km = FMath::Max(Km, 0.0);
		return Km < 99.95 ? FString::Printf(TEXT("%.1f"), Km).Replace(TEXT("."), TEXT(",")) : GroupThousands(FMath::RoundToInt64(Km));
	}

	/** "6:42" */
	FString FormatDuration(float Seconds)
	{
		const int32 Total = FMath::Max(FMath::FloorToInt(Seconds), 0);
		return FString::Printf(TEXT("%d:%02d"), Total / 60, Total % 60);
	}

	/** "ZONDAG 8 NOVEMBER" */
	FString DutchDate(const FDateTime& Date)
	{
		static const TCHAR* const Days[] = { TEXT("MAANDAG"), TEXT("DINSDAG"), TEXT("WOENSDAG"), TEXT("DONDERDAG"), TEXT("VRIJDAG"), TEXT("ZATERDAG"), TEXT("ZONDAG") };
		static const TCHAR* const Months[] = { TEXT("JANUARI"), TEXT("FEBRUARI"), TEXT("MAART"), TEXT("APRIL"), TEXT("MEI"), TEXT("JUNI"), TEXT("JULI"),
			TEXT("AUGUSTUS"), TEXT("SEPTEMBER"), TEXT("OKTOBER"), TEXT("NOVEMBER"), TEXT("DECEMBER") };
		return FString::Printf(TEXT("%s %d %s"), Days[FMath::Clamp(static_cast<int32>(Date.GetDayOfWeek()), 0, 6)], Date.GetDay(), Months[FMath::Clamp(Date.GetMonth() - 1, 0, 11)]);
	}

	// The results tally: prop kinds grouped into what a Dutch news report would count.
	namespace Tally
	{
		enum Type : int32
		{
			Tulp, Fiets, Huis, Molen, Wiekenkruis, Kas, Boerderij, Auto, Schuurtje, Kabouter, Tuinstoel, Tuinset, Bankje,
			Picknicktafel, Lantaarnpaal, Knotwilg, Populier, Hooibaal, Hek, Kliko, Vuilniszak, Badeend, Voetbal, Laarzen,
			Krat, Doos, Gieter, Boei, Ladder, Autoband, Gasfles, Vat, Voorwerp,
			Count
		};
	}

	struct FTallyGroup
	{
		const TCHAR* One;
		const TCHAR* Many;
		float Weight;           // how notable one of them is; roughly its value, with a thumb on the scale for comedy
	};

	const FTallyGroup TallyGroups[Tally::Count] = {
		{ TEXT("tulp"), TEXT("tulpen"), 3.0f },
		{ TEXT("fiets"), TEXT("fietsen"), 450.0f },
		{ TEXT("huis"), TEXT("huizen"), 420000.0f },
		{ TEXT("molen"), TEXT("molens"), 2800000.0f },
		{ TEXT("wiekenkruis"), TEXT("wiekenkruisen"), 250000.0f },
		{ TEXT("kas"), TEXT("kassen"), 45000.0f },
		{ TEXT("boerderij"), TEXT("boerderijen"), 650000.0f },
		{ TEXT("auto"), TEXT("auto's"), 18000.0f },
		{ TEXT("schuurtje"), TEXT("schuurtjes"), 2500.0f },
		{ TEXT("tuinkabouter"), TEXT("tuinkabouters"), 400.0f },
		{ TEXT("tuinstoel"), TEXT("tuinstoelen"), 15.0f },
		{ TEXT("tuinset"), TEXT("tuinsets"), 450.0f },
		{ TEXT("bankje"), TEXT("bankjes"), 350.0f },
		{ TEXT("picknicktafel"), TEXT("picknicktafels"), 400.0f },
		{ TEXT("lantaarnpaal"), TEXT("lantaarnpalen"), 3000.0f },
		{ TEXT("knotwilg"), TEXT("knotwilgen"), 800.0f },
		{ TEXT("populier"), TEXT("populieren"), 1200.0f },
		{ TEXT("hooibaal"), TEXT("hooibalen"), 70.0f },
		{ TEXT("hek"), TEXT("hekken"), 100.0f },
		{ TEXT("kliko"), TEXT("kliko's"), 90.0f },
		{ TEXT("vuilniszak"), TEXT("vuilniszakken"), 5.0f },
		{ TEXT("badeendje"), TEXT("badeendjes"), 30.0f },
		{ TEXT("voetbal"), TEXT("voetballen"), 25.0f },
		{ TEXT("paar laarzen"), TEXT("paar laarzen"), 40.0f },
		{ TEXT("krat"), TEXT("kratten"), 20.0f },
		{ TEXT("doos"), TEXT("dozen"), 2.0f },
		{ TEXT("gieter"), TEXT("gieters"), 30.0f },
		{ TEXT("reddingsboei"), TEXT("reddingsboeien"), 60.0f },
		{ TEXT("ladder"), TEXT("ladders"), 120.0f },
		{ TEXT("autoband"), TEXT("autobanden"), 20.0f },
		{ TEXT("gasfles"), TEXT("gasflessen"), 80.0f },
		{ TEXT("vat"), TEXT("vaten"), 150.0f },
		{ TEXT("voorwerp"), TEXT("voorwerpen"), 5.0f },
	};

	int32 TallyGroup(FName Kind)
	{
		static const TMap<FName, int32> Groups = {
			{ TEXT("tulip"), Tally::Tulp }, { TEXT("bike"), Tally::Fiets }, { TEXT("bike_b"), Tally::Fiets },
			{ TEXT("house"), Tally::Huis }, { TEXT("house_b"), Tally::Huis }, { TEXT("house_c"), Tally::Huis },
			{ TEXT("windmill"), Tally::Molen }, { TEXT("windmill_sails"), Tally::Wiekenkruis }, { TEXT("greenhouse"), Tally::Kas },
			{ TEXT("barn"), Tally::Boerderij }, { TEXT("barn_b"), Tally::Boerderij }, { TEXT("car"), Tally::Auto },
			{ TEXT("shed"), Tally::Schuurtje }, { TEXT("gnome"), Tally::Kabouter }, { TEXT("garden_chair"), Tally::Tuinstoel },
			{ TEXT("garden_set"), Tally::Tuinset }, { TEXT("bench"), Tally::Bankje }, { TEXT("picnic_table"), Tally::Picknicktafel },
			{ TEXT("street_lamp"), Tally::Lantaarnpaal }, { TEXT("willow"), Tally::Knotwilg }, { TEXT("poplar"), Tally::Populier },
			{ TEXT("haybale"), Tally::Hooibaal }, { TEXT("haybale_open"), Tally::Hooibaal }, { TEXT("fence"), Tally::Hek },
			{ TEXT("farmgate"), Tally::Hek }, { TEXT("trash_can"), Tally::Kliko }, { TEXT("trashbag"), Tally::Vuilniszak },
			{ TEXT("rubber_duck"), Tally::Badeend }, { TEXT("football"), Tally::Voetbal }, { TEXT("boots"), Tally::Laarzen },
			{ TEXT("crate"), Tally::Krat }, { TEXT("plastic_crate"), Tally::Krat }, { TEXT("cardboard_box"), Tally::Doos },
			{ TEXT("watering_can"), Tally::Gieter }, { TEXT("lifebuoy"), Tally::Boei }, { TEXT("ladder"), Tally::Ladder },
			{ TEXT("tyre"), Tally::Autoband }, { TEXT("propane"), Tally::Gasfles }, { TEXT("barrels"), Tally::Vat },
		};
		const int32* Group = Groups.Find(Kind);
		return Group ? *Group : Tally::Voorwerp;
	}

	/** The presenter's sign-off, picked by the biggest thing the storm took. */
	FString ClosingLine(const int64 (&Counts)[Tally::Count])
	{
		const auto Pick = [&Counts](int32 Group, const TCHAR* One, const TCHAR* Many) { return FString(Counts[Group] == 1 ? One : Many); };
		if (Counts[Tally::Molen] > 0)
		{
			return Pick(Tally::Molen, TEXT("De molen is niet teruggevonden."), TEXT("De molens zijn niet teruggevonden."));
		}
		if (Counts[Tally::Boerderij] > 0)
		{
			return Pick(Tally::Boerderij, TEXT("Van de boerderij ontbreekt elk spoor."), TEXT("Van de boerderijen ontbreekt elk spoor."));
		}
		if (Counts[Tally::Huis] > 0)
		{
			return TEXT("Gevonden huizen kunnen worden afgegeven bij de gemeente.");
		}
		if (Counts[Tally::Wiekenkruis] > 0)
		{
			return TEXT("De molen staat er nog. Hij draait alleen niet meer.");
		}
		if (Counts[Tally::Kas] > 0)
		{
			return TEXT("Het glas ligt verspreid over drie gemeenten.");
		}
		if (Counts[Tally::Auto] > 0)
		{
			return Pick(Tally::Auto, TEXT("De auto staat voorlopig elders geparkeerd."), TEXT("De auto's staan voorlopig elders geparkeerd."));
		}
		if (Counts[Tally::Kabouter] > 0)
		{
			return Pick(Tally::Kabouter, TEXT("De tuinkabouter wordt vermist. De familie is ingelicht."), TEXT("De tuinkabouters worden vermist. De familie is ingelicht."));
		}
		if (Counts[Tally::Fiets] >= 5)
		{
			return TEXT("Fietsen kunnen worden opgehaald in Duitsland.");
		}
		if (Counts[Tally::Tulp] >= 500)
		{
			return TEXT("De tulpenveiling van morgen gaat niet door.");
		}
		int64 Total = 0;
		for (const int64 Count : Counts)
		{
			Total += Count;
		}
		return Total == 0 ? TEXT("Niemand heeft iets gemerkt.") : TEXT("Morgen weer droog en overwegend zonnig.");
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
	StatNumberFont = Font("Light", 36, 0);
	StatUnitFont = Font("Medium", 17, 0);
	CodeTagFont = Font("Black", 13, 235);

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
	SinceDissipation += DeltaTime;
	SinceRunOver += DeltaTime;

	if (bBannerActive)
	{
		BannerTime += DeltaTime;
		if (BannerTime >= (BannerTier == EndOfStorm ? EndBannerLength : BannerLength))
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
	float Debris = Orbit ? static_cast<float>(Orbit->GetParticleCount()) : 0.0f;

	// The collapse: the wind dies and the debris rains out, and the readout counts both down.
	const bool bNowDissipating = Pawn->IsDissipating();
	if (bNowDissipating)
	{
		const float Collapse = Pawn->GetDissipationProgress();
		Wind *= 1.0f - FMath::SmoothStep(0.0f, 0.5f, Collapse);
		Debris *= 1.0f - FMath::SmoothStep(0.05f, 0.5f, Collapse);
	}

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
		StormLabel = Pawn->GetRunStats().StormName.ToUpper();
		Energy = DisplayEnergy = Pawn->GetEnergy();
		bLowEnergy = Energy < EnergyLow;
		LowBlend = bLowEnergy ? 1.0f : 0.0f;
		FeedGlow = 0.0f;
		// Seen for the first time mid-collapse: skip straight past it.
		bDissipating = bNowDissipating;
		SinceDissipation = bDissipating ? 100.0f : 0.0f;
		bEndBannerShown = bDissipating;
		bRunOver = false;
	}
	if (StormLabel.IsEmpty())
	{
		StormLabel = Pawn->GetRunStats().StormName.ToUpper();
	}
	if (NewTier != Tier)
	{
		OnTierChanged(NewTier);
	}
	PeakTier = FMath::Clamp(FMath::Max3(PeakTier, Tier, Pawn->GetRunStats().PeakTier), 0, 4);
	if (AnnouncedTier < 0 && StormTime >= IntroBannerDelay && !bNowDissipating)
	{
		AnnouncedTier = Tier;
		StartBanner(Tier);
	}
	AdvanceEnergy(Pawn->GetEnergy(), DeltaTime);

	if (bNowDissipating && !bDissipating)
	{
		bDissipating = true;
		SinceDissipation = 0.0f;
	}
	if (bDissipating && !bEndBannerShown && SinceDissipation >= EndBannerDelay)
	{
		bEndBannerShown = true;
		StartBanner(EndOfStorm);
	}
	if (Pawn->IsRunOver() && !bRunOver)
	{
		// Freeze the numbers: the run clock and odometer keep ticking while the card is up.
		bRunOver = true;
		SinceRunOver = 0.0f;
		BuildResults(Pawn->GetRunStats());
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
	if (NewTier > AnnouncedTier && !bDissipating)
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
		BannerTime = FMath::Max(BannerTime, BannerTier == EndOfStorm ? EndBannerExit : BannerExit);
		return;
	}
	bBannerActive = true;
	BannerTier = FMath::Clamp(InTier, 0, EndOfStorm);
	BannerTime = 0.0f;
	BannerLine = FMath::RandRange(0, 2);
}

void SStormHud::AdvanceEnergy(float NewEnergy, float DeltaTime)
{
	// Every bite shows: gains light up the gauge's leading edge, more for a bigger meal.
	const float Gain = NewEnergy - Energy;
	Energy = NewEnergy;
	FeedGlow *= FMath::Exp(-DeltaTime / 0.5f);
	if (Gain > 0.0f)
	{
		FeedGlow = FMath::Min(1.0f, FeedGlow + Gain * 25.0f);
	}
	DisplayEnergy = FMath::Lerp(DisplayEnergy, Energy, 1.0f - FMath::Exp(-DeltaTime * 6.0f));

	if (bLowEnergy ? Energy > EnergyRecover : Energy < EnergyLow)
	{
		bLowEnergy = !bLowEnergy;
	}
	LowBlend = FMath::Lerp(LowBlend, bLowEnergy ? 1.0f : 0.0f, 1.0f - FMath::Exp(-DeltaTime * 6.0f));
	if (LowBlend > 0.005f)
	{
		// The heartbeat quickens as the storm starves.
		LowPhase += DeltaTime / FMath::Lerp(0.7f, 1.4f, FMath::Clamp(Energy / EnergyLow, 0.0f, 1.0f));
	}
	else
	{
		LowPhase = 0.0f;
	}
}

void SStormHud::BuildResults(const FStormRunStats& Stats)
{
	Results = FResults();
	Results.Name = Stats.StormName.IsEmpty() ? FString(TEXT("DE STORM")) : Stats.StormName.ToUpper();
	Results.Date = DutchDate(FDateTime::Now());
	Results.Tier = FMath::Clamp(FMath::Max(Stats.PeakTier, PeakTier), 0, 4);
	Results.Seconds = Stats.DurationSeconds;
	Results.Km = Stats.DistanceKm;
	Results.MassKg = Stats.PeakMassKg;
	Results.Euros = Stats.DamageEuros;

	int64 Counts[Tally::Count] = {};
	for (const TPair<FName, int32>& Pair : Stats.Taken)
	{
		Counts[TallyGroup(Pair.Key)] += FMath::Max(Pair.Value, 0);
	}
	TArray<int32> Order;
	for (int32 Group = 0; Group < Tally::Count; ++Group)
	{
		if (Counts[Group] > 0)
		{
			Order.Add(Group);
		}
	}
	// Biggest impact first: one windmill outranks a thousand tulips, forty thousand tulips outrank a car.
	Order.Sort([&Counts](int32 A, int32 B)
	{
		const double ImpactA = static_cast<double>(Counts[A]) * TallyGroups[A].Weight;
		const double ImpactB = static_cast<double>(Counts[B]) * TallyGroups[B].Weight;
		return ImpactA != ImpactB ? ImpactA > ImpactB : TallyGroups[A].Weight > TallyGroups[B].Weight;
	});
	for (int32 i = 0; i < FMath::Min(Order.Num(), TallyMax); ++i)
	{
		FTallyLine& Line = Results.Tally.AddDefaulted_GetRef();
		Line.Count = Counts[Order[i]];
		Line.Noun = Line.Count == 1 ? TallyGroups[Order[i]].One : TallyGroups[Order[i]].Many;
	}
	Results.Closing = ClosingLine(Counts);
}

float SStormHud::CardOut() const
{
	return bDissipating ? EaseInOutCubic(Phase(SinceDissipation, 0.3f, 1.1f)) : 0.0f;
}

float SStormHud::ReadoutOut() const
{
	return bDissipating ? EaseInOutCubic(Phase(SinceDissipation, 3.4f, 0.9f)) : 0.0f;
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
	if (bRunOver)
	{
		PaintResults(P, Screen);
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
	// Slides in from the left at the start and back out when the storm collapses.
	const float In = EaseOutCubic(Phase(StormTime, 0.35f, 0.7f));
	const float Out = CardOut();
	const float A = In * (1.0f - Out);
	if (A <= 0.0f)
	{
		return;
	}
	const FTierStyle& Now = Style(Tier);
	const FLinearColor Line = FMath::Lerp(PreviousAccent, Now.Line, EaseOutCubic(Phase(SinceTierChange, 0.0f, 0.5f)));
	const float Pulse = SinceTierUp < 4.0f ? FMath::Exp(-SinceTierUp / 0.7f) : 0.0f;
	// A starving storm gives the card a slow warning-colored heartbeat; a new code still wins.
	const float Heart = 0.5f + 0.5f * FMath::Cos(UE_TWO_PI * LowPhase);
	const float Weak = LowBlend * 0.22f * (0.35f + 0.65f * Heart);

	const FVector2f Pos(Margin - 24.0f * (1.0f - In) - 24.0f * Out, Screen.Y - Margin - CardHeight);
	const FVector2f Size(CardWidth, CardHeight);
	PaintPanel(P, Pos, Size, A, Weak > Pulse ? Style(3).Line : Now.Line, FMath::Max(Pulse, Weak));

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
	// The storm's name, the way the weather service names it; the region shows on the banners.
	const FRun Name = P.Shape(StormLabel.IsEmpty() ? FString(Region) : StormLabel, KickerFont);
	P.Text(Name, Right - Name.Width, KickerBase, White(0.5f * A));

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

	// Energy, below a hairline: what keeps the storm alive.
	const float RuleY = FootBase + 15.0f;
	P.Box(FVector2f(X, RuleY), FVector2f(Right - X, 1.0f), White(0.07f * A), 0.0f);
	PaintEnergy(P, X, Right, RuleY + 16.0f + CapHeight(10.0f), A);
}

void SStormHud::PaintEnergy(FPainter& P, float X, float Right, float Baseline, float A) const
{
	const FTierStyle& Warn = Style(3);
	const float Heart = 0.5f + 0.5f * FMath::Cos(UE_TWO_PI * LowPhase);

	// Label: "ENERGIE" hands over to "VERZWAKT" in the warning color when the storm starves.
	const FRun Fed = P.Shape(TEXT("ENERGIE"), KickerFont);
	const FRun Weak = P.Shape(TEXT("VERZWAKT"), KickerFont);
	P.Text(Fed, X, Baseline - 4.0f * LowBlend, White(0.5f * A * (1.0f - LowBlend)));
	P.Text(Weak, X, Baseline + 4.0f * (1.0f - LowBlend), WithAlpha(Warn.Text, A * LowBlend * (0.72f + 0.28f * Heart)));

	// Never reads 0% while the storm is still alive.
	const float Level01 = FMath::Clamp(DisplayEnergy, 0.0f, 1.0f);
	const FRun Percent = P.Shape(FString::Printf(TEXT("%d%%"), FMath::CeilToInt(Level01 * 100.0f - 0.01f)), FooterFont);
	P.Text(Percent, Right - Percent.Width, Baseline, WithAlpha(FMath::Lerp(White(0.7f), Warn.Text, LowBlend), A));

	// Segmented gauge, in fixed columns so it doesn't shift when the label changes.
	constexpr float Gap = 3.0f;
	constexpr float Height = 8.0f;
	constexpr float Radius = 2.0f;
	const float GaugeX = X + FMath::Max(Fed.Width, Weak.Width) + 14.0f;
	const float GaugeRight = Right - P.Shape(TEXT("100%"), FooterFont).Width - 14.0f;
	const float Pitch = (GaugeRight - GaugeX + Gap) / EnergySegments;
	const float SegWidth = Pitch - Gap;
	const float Y = Baseline - 0.5f * CapHeight(10.0f) - 0.5f * Height;
	const float Level = Level01 * EnergySegments;

	const FLinearColor Fill = FMath::Lerp(Style(0).Line, Warn.Line, LowBlend);
	const float FillAlpha = A * (1.0f - 0.45f * LowBlend * (1.0f - Heart));
	const FLinearColor Track = FMath::Lerp(White(0.10f), WithAlpha(Warn.Line, 0.16f), LowBlend);

	// Feeding: a soft glow behind the leading segments.
	constexpr float GlowSpan = 3.0f;
	if (FeedGlow > 0.01f && Level > 0.0f)
	{
		const float From = FMath::Max(0.0f, Level - GlowSpan);
		P.Box(FVector2f(GaugeX + From * Pitch - 3.0f, Y - 3.0f), FVector2f((Level - From) * Pitch - Gap + 6.0f, Height + 6.0f),
			WithAlpha(Fill, 0.24f * FeedGlow * FillAlpha), Radius + 3.0f);
	}
	for (int32 i = 0; i < EnergySegments; ++i)
	{
		const FVector2f SegPos(GaugeX + i * Pitch, Y);
		const FVector2f SegSize(SegWidth, Height);
		// The last lit segment dims as it drains rather than shrinking.
		const float Lit = FMath::Clamp(Level - i, 0.0f, 1.0f);
		if (Lit < 1.0f)
		{
			P.Box(SegPos, SegSize, WithAlpha(Track, A), Radius);
		}
		if (Lit > 0.0f)
		{
			const float Edge = FeedGlow * FMath::Clamp(1.0f - (Level - (i + 0.5f)) / GlowSpan, 0.0f, 1.0f);
			P.Box(SegPos, SegSize, WithAlpha(FMath::Lerp(Fill, FLinearColor::White, 0.6f * Edge), FillAlpha * (0.2f + 0.8f * Lit)), Radius);
		}
	}
}

void SStormHud::PaintReadout(FPainter& P, const FVector2f& Screen) const
{
	const float In = EaseOutCubic(Phase(StormTime, 0.5f, 0.7f));
	const float Out = ReadoutOut();
	const float A = In * (1.0f - Out);
	if (A <= 0.0f)
	{
		return;
	}
	const FVector2f Pos(Screen.X - Margin - ReadoutWidth + 24.0f * (1.0f - In) + 24.0f * Out, Margin);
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
	// The codes announce themselves in their own colors; the last banner says the storm has raged
	// out, in the calm colors of an ordinary weather report.
	const bool bEnd = BannerTier == EndOfStorm;
	const FTierStyle& S = Style(bEnd ? 0 : BannerTier);
	const float T = BannerTime;
	const float Exit = bEnd ? EndBannerExit : BannerExit;
	const float W = Screen.X;
	const float Top = FMath::RoundToFloat(Screen.Y * BannerTopFraction);
	constexpr float LineHeight = 3.0f;

	// The accent line leads the band in from the left; both leave to the right.
	const float LineLeft = W * EaseInExpo(Phase(T, Exit + 0.2f, 0.5f));
	const float LineRight = W * EaseOutExpo(Phase(T, 0.0f, 0.5f));
	const float BandLeft = W * EaseInExpo(Phase(T, Exit + 0.1f, 0.5f));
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
	const float Leave = EaseInCubic(Phase(T, Exit, 0.35f));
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

		// Who and where. The end banner has the name in its title.
		const float InfoAlpha = Fade * TagIn;
		const float InfoBase = TagBase - 0.5f * (CapHeight(11.0f) - CapHeight(10.0f));
		float InfoX = X + TagWidth + 16.0f;
		const bool bNamed = !bEnd && !StormLabel.IsEmpty();
		if (bNamed)
		{
			const FRun Name = P.Shape(StormLabel, KickerFont);
			P.Text(Name, InfoX, InfoBase, White(0.9f * InfoAlpha));
			constexpr float Dot = 4.0f;
			InfoX += Name.Width + 8.0f;
			P.Box(FVector2f(InfoX, InfoBase - 0.5f * CapHeight(10.0f) - 0.5f * Dot), FVector2f(Dot, Dot), White(0.4f * InfoAlpha), 0.5f * Dot);
			InfoX += Dot + 11.0f;
		}
		P.Text(P.Shape(Region, KickerFont), InfoX, InfoBase, White((bNamed ? 0.55f : 0.6f) * InfoAlpha));
	}

	// Title: slides out from behind the margin while its letter spacing tightens. A title too long
	// for the screen (a long storm name) is set smaller, and moves the ladder out of its way.
	const FString TitlePrefix = bEnd ? (StormLabel.IsEmpty() ? FString(TEXT("DE STORM")) : StormLabel) + TEXT(" IS") : FString(S.Prefix);
	const FString TitleWord = bEnd ? FString(TEXT("UITGERAASD")) : FString(S.Word);
	const float PrefixGap = 64.0f * (96.0f / 72.0f) * 0.26f;
	const float SetWidth = P.Shape(TitleWord, BannerWordFont).Width + (TitlePrefix.IsEmpty() ? 0.0f : P.Shape(TitlePrefix, BannerPrefixFont).Width + PrefixGap);
	const float Fit = FMath::Min(1.0f, (W - 2.0f * Margin) / FMath::Max(SetWidth, 1.0f));
	const float TitleBase = TagTop + TagHeight + 22.0f + CapHeight(64.0f);
	const float TitleT = Phase(T, 0.30f, 0.75f);
	if (TitleT > 0.0f)
	{
		const float TitleIn = EaseOutCubic(TitleT);
		FSlateFontInfo TitlePrefixFont = BannerPrefixFont;
		FSlateFontInfo TitleWordFont = BannerWordFont;
		if (Fit < 1.0f)
		{
			TitlePrefixFont.Size = TitleWordFont.Size = FMath::FloorToFloat(64.0f * Fit);
		}
		TitlePrefixFont.LetterSpacing = TitleWordFont.LetterSpacing = FMath::RoundToInt(FMath::Lerp(420.0f, 24.0f, TitleIn));
		const float TitleAlpha = Fade * FMath::Clamp(TitleT * 2.5f, 0.0f, 1.0f);
		float TitleX = X - 40.0f * (1.0f - TitleIn);
		if (!TitlePrefix.IsEmpty())
		{
			const FRun Prefix = P.Shape(TitlePrefix, TitlePrefixFont);
			P.Text(Prefix, TitleX, TitleBase, White(0.95f * TitleAlpha));
			TitleX += Prefix.Width + PrefixGap * Fit;
		}
		P.Text(P.Shape(TitleWord, TitleWordFont), TitleX, TitleBase, WithAlpha(S.Text, TitleAlpha));
	}

	// Deadpan subtitle.
	const float SubIn = EaseOutCubic(Phase(T, 0.62f, 0.5f));
	if (SubIn > 0.0f)
	{
		const TCHAR* Subtitle = bEnd ? EndSubtitles[BannerLine] : Subtitles[BannerTier][BannerLine];
		P.Text(P.Shape(Subtitle, BannerSubFont), X, TitleBase + 46.0f + 8.0f * (1.0f - SubIn), White(0.86f * Fade * SubIn));
	}
	P.PopClip();

	// The warning ladder on the right: Geel, Oranje, Rood and one more nobody talks about. At the
	// end it shows how far this storm got, then the warnings are lifted again, top code first.
	constexpr int32 Chips = 4;
	constexpr float ChipWidth = 58.0f;
	constexpr float ChipHeight = 6.0f;
	constexpr float ChipGap = 6.0f;
	const float LadderWidth = Chips * ChipWidth + (Chips - 1) * ChipGap;
	if (W < 1400.0f || Margin + SetWidth * Fit + 48.0f > W - Margin - LadderWidth)
	{
		return;
	}
	const int32 Reached = bEnd ? PeakTier : BannerTier;
	const auto LiftAt = [Reached](int32 ChipTier) { return 1.7f + 0.16f * (Reached - ChipTier); };
	const float Lifted = bEnd && Reached > 0 ? EaseOutCubic(Phase(T, LiftAt(1) + 0.3f, 0.4f)) : 0.0f;

	const float LadderX = W - Margin - LadderWidth - 60.0f * Leave;
	const float ChipY = TitleBase - 0.5f * CapHeight(64.0f) - 0.5f * ChipHeight;
	const float LadderIn = EaseOutCubic(Phase(T, 0.4f, 0.4f));
	const FRun Caption = P.Shape(TEXT("WAARSCHUWINGSNIVEAU"), CaptionFont);
	P.Text(Caption, LadderX + LadderWidth - Caption.Width, ChipY - 14.0f, White(0.45f * Fade * LadderIn * (1.0f - Lifted)));
	if (Lifted > 0.0f)
	{
		const FRun Withdrawn = P.Shape(TEXT("WAARSCHUWINGEN INGETROKKEN"), CaptionFont);
		P.Text(Withdrawn, LadderX + LadderWidth - Withdrawn.Width, ChipY - 14.0f, White(0.6f * Fade * Lifted));
	}
	for (int32 i = 0; i < Chips; ++i)
	{
		const int32 ChipTier = i + 1;
		const float Appear = EaseOutCubic(Phase(T, 0.45f + 0.06f * i, 0.35f)) * Fade;
		const FVector2f ChipPos(LadderX + i * (ChipWidth + ChipGap), ChipY);
		P.Box(ChipPos, FVector2f(ChipWidth, ChipHeight), White(0.12f * Appear), 0.5f * ChipHeight);
		if (ChipTier > Reached)
		{
			continue;
		}
		const bool bNew = !bEnd && ChipTier == BannerTier;
		const float FillIn = bEnd ? 1.0f - EaseInCubic(Phase(T, LiftAt(ChipTier), 0.3f)) : bNew ? EaseOutCubic(Phase(T, 0.85f, 0.4f)) : 1.0f;
		if (FillIn <= 0.0f)
		{
			continue;
		}
		const FLinearColor ChipColor = Style(ChipTier).Line;
		if (bNew && T > 0.85f)
		{
			const float Glow = FMath::Exp(-(T - 0.85f) / 0.8f);
			P.Box(ChipPos - FVector2f(4.0f, 4.0f), FVector2f(ChipWidth + 8.0f, ChipHeight + 8.0f), WithAlpha(ChipColor, 0.35f * Glow * Appear), 0.5f * ChipHeight + 4.0f);
		}
		P.Box(ChipPos, FVector2f(ChipWidth * FillIn, ChipHeight), WithAlpha(ChipColor, Appear), FMath::Min(0.5f * ChipHeight, 0.5f * ChipWidth * FillIn));
	}
}

void SStormHud::PaintResults(FPainter& P, const FVector2f& Screen) const
{
	const float R = SinceRunOver - ResultsDelay;
	if (R <= 0.0f)
	{
		return;
	}
	const FResults& Res = Results;
	const FTierStyle& Code = Style(Res.Tier);
	const FTierStyle& Report = Style(0);

	// Layout, top down from the card's top edge: kicker, name, numbers, tally, sign-off.
	constexpr float TagHeight = 28.0f;
	constexpr float TagTopY = 36.0f;
	const float TitleY = TagTopY + TagHeight + 24.0f + CapHeight(64.0f);
	const float Rule1Y = TitleY + 34.0f;
	const float StatLabelY = Rule1Y + 30.0f + CapHeight(10.0f);
	const float StatValueY = StatLabelY + 16.0f + CapHeight(36.0f);
	const float Rule2Y = StatValueY + 30.0f;
	const float TallyLabelY = Rule2Y + 30.0f + CapHeight(10.0f);
	const float TallyRowY = TallyLabelY + 18.0f + CapHeight(30.0f);
	const float TallyStep = 22.0f + CapHeight(30.0f);
	const int32 TallyRows = FMath::Max(1, FMath::DivideAndRoundUp(Res.Tally.Num(), TallyColumns));
	const float Rule3Y = TallyRowY + (TallyRows - 1) * TallyStep + 30.0f;
	const float ClosingY = Rule3Y + 28.0f + CapHeight(19.0f);
	const float Height = ClosingY + 32.0f;

	// The broadcast takes over: the world dims a little and the card rises into place.
	const float In = EaseOutCubic(Phase(R, 0.0f, 0.6f));
	P.Box(FVector2f(0.0f, 0.0f), Screen, Srgb(0x06090D, 0.3f * In), 0.0f);
	const FVector2f Size(ResultsWidth, Height);
	const FVector2f Pos(FMath::RoundToFloat(0.5f * (Screen.X - ResultsWidth)), FMath::RoundToFloat(0.5f * (Screen.Y - Height) - 12.0f) + 28.0f * (1.0f - In));

	// The highest code lands with the halo a new code gives the warning card.
	const float CodeLands = 0.85f + 0.12f * Res.Tier;
	const float Halo = Res.Tier > 0 && R > CodeLands ? 0.8f * FMath::Exp(-(R - CodeLands) / 0.7f) : 0.0f;
	PaintPanel(P, Pos, Size, In, Code.Line, Halo);

	// Color strip in the highest code's color, drawn down the card's edge.
	P.PushClip(Pos, FVector2f(CardStrip, Height * EaseOutExpo(Phase(R, 0.1f, 0.8f))));
	P.Box(Pos, Size, WithAlpha(Code.Line, In), PanelRadius);
	P.PopClip();

	const float X = Pos.X + ResultsPadLeft;
	const float Right = Pos.X + ResultsWidth - ResultsPadRight;
	const float InnerWidth = Right - X;

	// Kicker row: the report's tag, the region and today's date.
	const float TagTop = Pos.Y + TagTopY;
	const float TagBase = TagTop + 0.5f * TagHeight + 0.5f * CapHeight(11.0f);
	const float InfoBase = TagBase - 0.5f * (CapHeight(11.0f) - CapHeight(10.0f));
	const float TagIn = EaseOutCubic(Phase(R, 0.2f, 0.4f));
	if (TagIn > 0.0f)
	{
		const FRun Kicker = P.Shape(TEXT("WEEROVERZICHT"), TagFont);
		const float TagWidth = Kicker.Width + 26.0f;
		P.PushClip(FVector2f(X, TagTop - 2.0f), FVector2f(TagWidth * TagIn, TagHeight + 4.0f));
		P.Box(FVector2f(X, TagTop), FVector2f(TagWidth, TagHeight), WithAlpha(Report.Accent, In), 4.0f);
		P.Text(Kicker, X + 13.0f, TagBase, WithAlpha(Report.OnAccent, In));
		P.PopClip();
		P.Text(P.Shape(Region, KickerFont), X + TagWidth + 16.0f, InfoBase, White(0.6f * TagIn));
		const FRun Date = P.Shape(Res.Date, KickerFont);
		P.Text(Date, Right - Date.Width, InfoBase, White(0.4f * TagIn));
	}

	// The highest code reached, set against the title on the right: the warning ladder climbing once
	// more, over the code's own tag.
	constexpr int32 Chips = 4;
	constexpr float ChipWidth = 58.0f;
	constexpr float ChipHeight = 6.0f;
	constexpr float ChipGap = 6.0f;
	constexpr float CodeTagHeight = 30.0f;
	const float LadderWidth = Chips * ChipWidth + (Chips - 1) * ChipGap;
	const float LadderX = Right - LadderWidth;
	const float TitleBase = Pos.Y + TitleY;
	const float CaptionBase = TitleBase - CapHeight(64.0f) + CapHeight(9.0f);
	const float CodeTagTop = TitleBase - CodeTagHeight;
	const float ChipY = FMath::RoundToFloat(0.5f * (CaptionBase + CodeTagTop) - 0.5f * ChipHeight);

	const FRun Caption = P.Shape(TEXT("HOOGSTE CODE"), CaptionFont);
	P.Text(Caption, Right - Caption.Width, CaptionBase, White(0.45f * EaseOutCubic(Phase(R, 0.5f, 0.4f))));
	for (int32 i = 0; i < Chips; ++i)
	{
		const int32 ChipTier = i + 1;
		const float Appear = EaseOutCubic(Phase(R, 0.55f + 0.06f * i, 0.35f));
		const FVector2f ChipPos(LadderX + i * (ChipWidth + ChipGap), ChipY);
		P.Box(ChipPos, FVector2f(ChipWidth, ChipHeight), White(0.12f * Appear), 0.5f * ChipHeight);
		if (ChipTier > Res.Tier)
		{
			continue;
		}
		const float FillAt = 0.85f + 0.12f * (ChipTier - 1);
		const float FillIn = EaseOutCubic(Phase(R, FillAt, 0.3f));
		if (FillIn <= 0.0f)
		{
			continue;
		}
		const FLinearColor ChipColor = Style(ChipTier).Line;
		if (ChipTier == Res.Tier)
		{
			const float Glow = FMath::Exp(-FMath::Max(R - FillAt - 0.2f, 0.0f) / 0.8f) * FillIn;
			P.Box(ChipPos - FVector2f(4.0f, 4.0f), FVector2f(ChipWidth + 8.0f, ChipHeight + 8.0f), WithAlpha(ChipColor, 0.35f * Glow), 0.5f * ChipHeight + 4.0f);
		}
		P.Box(ChipPos, FVector2f(ChipWidth * FillIn, ChipHeight), ChipColor, FMath::Min(0.5f * ChipHeight, 0.5f * ChipWidth * FillIn));
	}
	const FString CodeName = *Code.Prefix ? FString::Printf(TEXT("%s %s"), Code.Prefix, Code.Word) : FString(Code.Word);
	const FRun CodeRun = P.Shape(CodeName, CodeTagFont);
	const float CodeTagWidth = CodeRun.Width + 25.0f;
	const float CodeTagX = Right - CodeTagWidth;
	const float CodeIn = EaseOutCubic(Phase(R, CodeLands - 0.15f, 0.4f));
	if (CodeIn > 0.0f)
	{
		P.PushClip(FVector2f(CodeTagX, CodeTagTop - 2.0f), FVector2f(CodeTagWidth * CodeIn, CodeTagHeight + 4.0f));
		P.Box(FVector2f(CodeTagX, CodeTagTop), FVector2f(CodeTagWidth, CodeTagHeight), Code.Accent, 4.0f);
		P.Text(CodeRun, CodeTagX + 14.0f, CodeTagTop + 0.5f * CodeTagHeight + 0.5f * CapHeight(13.0f), Code.OnAccent);
		P.PopClip();
	}

	// Title: the storm's name, with the banner's typography and entrance.
	const float TitleT = Phase(R, 0.3f, 0.75f);
	if (TitleT > 0.0f)
	{
		int32 Split = INDEX_NONE;
		Res.Name.FindLastChar(TEXT(' '), Split);
		const FString NamePrefix = Split > 0 ? Res.Name.Left(Split) : FString();
		const FString NameWord = Split > 0 ? Res.Name.Mid(Split + 1) : Res.Name;
		const float TitleIn = EaseOutCubic(TitleT);
		FSlateFontInfo TitlePrefixFont = BannerPrefixFont;
		FSlateFontInfo TitleWordFont = BannerWordFont;
		TitlePrefixFont.LetterSpacing = TitleWordFont.LetterSpacing = FMath::RoundToInt(FMath::Lerp(420.0f, 24.0f, TitleIn));
		const float TitleAlpha = FMath::Clamp(TitleT * 2.5f, 0.0f, 1.0f);
		float TitleX = X - 40.0f * (1.0f - TitleIn);
		P.PushClip(FVector2f(X - 6.0f, TitleBase - CapHeight(64.0f) - 24.0f), FVector2f(LadderX - 24.0f - (X - 6.0f), CapHeight(64.0f) + 48.0f));
		if (!NamePrefix.IsEmpty())
		{
			const FRun Prefix = P.Shape(NamePrefix, TitlePrefixFont);
			P.Text(Prefix, TitleX, TitleBase, White(0.95f * TitleAlpha));
			TitleX += Prefix.Width + 64.0f * (96.0f / 72.0f) * 0.26f;
		}
		P.Text(P.Shape(NameWord, TitleWordFont), TitleX, TitleBase, White(TitleAlpha));
		P.PopClip();
	}

	// Hairlines between the sections, drawn in from the left.
	const auto Rule = [&](float RelY, float Start)
	{
		P.Box(FVector2f(X, Pos.Y + RelY), FVector2f(InnerWidth * EaseOutExpo(Phase(R, Start, 0.9f)), 1.0f), White(0.08f * In), 0.0f);
	};
	Rule(Rule1Y, 0.6f);
	Rule(Rule2Y, 0.75f);
	Rule(Rule3Y, 0.9f);

	// The numbers, rolling up one column after the other.
	const float StatWidth = InnerWidth / 4.0f;
	for (int32 i = 0; i < 4; ++i)
	{
		const float ColIn = EaseOutCubic(Phase(R, 0.85f + 0.08f * i, 0.45f));
		if (ColIn <= 0.0f)
		{
			continue;
		}
		const float K = EaseOutExpo(Phase(R, 0.9f + 0.08f * i, 1.6f));
		const TCHAR* Label = TEXT("");
		FString Lead, Number, Unit;
		switch (i)
		{
		case 0: Label = TEXT("DUUR"); Number = FormatDuration(Res.Seconds * K); break;
		case 1: Label = TEXT("AFSTAND"); Number = FormatKm(Res.Km * K); Unit = TEXT("km"); break;
		case 2: Label = TEXT("PIEKGEWICHT"); FormatMass(Res.MassKg * K, Number, Unit); break;
		default: Label = TEXT("SCHADE"); Lead = TEXT("€"); FormatEuros(Res.Euros * K, Number, Unit); break;
		}
		const float ColX = X + i * StatWidth;
		const float Rise = 8.0f * (1.0f - ColIn);
		P.Text(P.Shape(Label, KickerFont), ColX, Pos.Y + StatLabelY + Rise, White(0.5f * ColIn));
		const float ValueBase = Pos.Y + StatValueY + Rise;
		float ValueX = ColX - 1.0f;
		if (!Lead.IsEmpty())
		{
			const FRun LeadRun = P.Shape(Lead, StatUnitFont);
			P.Text(LeadRun, ColX, ValueBase, White(0.6f * ColIn));
			ValueX = ColX + LeadRun.Width + 6.0f;
		}
		const FRun Digits = P.Shape(Number, StatNumberFont);
		P.Text(Digits, ValueX, ValueBase, White(0.97f * ColIn));
		if (!Unit.IsEmpty())
		{
			P.Text(P.Shape(Unit, StatUnitFont), ValueX + Digits.Width + 7.0f, ValueBase, White(0.6f * ColIn));
		}
	}

	// What it took, biggest impact first, counted up like the card's mass.
	P.Text(P.Shape(TEXT("MEEGENOMEN"), KickerFont), X, Pos.Y + TallyLabelY, White(0.5f * EaseOutCubic(Phase(R, 1.25f, 0.4f))));
	if (Res.Tally.Num() == 0)
	{
		P.Text(P.Shape(TEXT("Niets. Helemaal niets."), BannerSubFont), X, Pos.Y + TallyRowY, White(0.7f * EaseOutCubic(Phase(R, 1.35f, 0.5f))));
	}
	const float CellWidth = InnerWidth / TallyColumns;
	for (int32 i = 0; i < Res.Tally.Num(); ++i)
	{
		const float CellIn = EaseOutCubic(Phase(R, 1.3f + 0.07f * i, 0.45f));
		if (CellIn <= 0.0f)
		{
			continue;
		}
		const float K = EaseOutExpo(Phase(R, 1.35f + 0.07f * i, 1.5f));
		const FTallyLine& Line = Res.Tally[i];
		const float CellX = X + (i % TallyColumns) * CellWidth;
		const float CellBase = Pos.Y + TallyRowY + (i / TallyColumns) * TallyStep + 8.0f * (1.0f - CellIn);
		const FRun Digits = P.Shape(GroupThousands(FMath::RoundToInt64(static_cast<double>(Line.Count) * K)), NumberFont);
		P.Text(Digits, CellX - 1.0f, CellBase, White(0.97f * CellIn));
		P.Text(P.Shape(Line.Noun, UnitFont), CellX - 1.0f + Digits.Width + 7.0f, CellBase, White(0.6f * CellIn));
	}

	// The presenter's sign-off.
	const float ClosingBase = Pos.Y + ClosingY;
	const FRun Closing = P.Shape(Res.Closing, BannerSubFont);
	const float ClosingIn = EaseOutCubic(Phase(R, 2.9f, 0.6f));
	if (ClosingIn > 0.0f)
	{
		P.Text(Closing, X, ClosingBase + 8.0f * (1.0f - ClosingIn), White(0.86f * ClosingIn));
	}

	// Restart prompt: keycaps for mouse and pad, right-aligned on the sign-off's line, or under the
	// card if the line is long. It breathes once it's up.
	const float PromptIn = EaseOutCubic(Phase(R, 3.4f, 0.5f));
	if (PromptIn > 0.0f)
	{
		const float Breathe = R > 3.9f ? 0.82f + 0.18f * FMath::Cos(UE_TWO_PI * (R - 3.9f) / 2.4f) : 1.0f;
		const float PA = PromptIn * Breathe;
		const FRun Click = P.Shape(TEXT("KLIK"), FooterStrongFont);
		const FRun Trigger = P.Shape(TEXT("RT"), FooterStrongFont);
		const FRun Or = P.Shape(TEXT("/"), FooterFont);
		const FRun Action = P.Shape(TEXT("VOOR EEN NIEUWE STORM"), FooterFont);
		constexpr float KeyPad = 9.0f;
		constexpr float KeyHeight = 22.0f;
		constexpr float Space = 10.0f;
		const float Total = Click.Width + Trigger.Width + 4.0f * KeyPad + Or.Width + Action.Width + 3.0f * Space + 2.0f;
		const bool bOwnLine = Closing.Width + 48.0f + Total > InnerWidth;
		const float PromptBase = bOwnLine ? Pos.Y + Height + 34.0f + CapHeight(10.0f) : ClosingBase;
		float PX = Right - Total;
		const float KeyTop = PromptBase - 0.5f * CapHeight(10.0f) - 0.5f * KeyHeight;
		const auto Key = [&](const FRun& Run)
		{
			const float KeyWidth = Run.Width + 2.0f * KeyPad;
			P.Box(FVector2f(PX, KeyTop), FVector2f(KeyWidth, KeyHeight), White(0.06f * PA), 5.0f, White(0.34f * PA), 1.0f);
			P.Text(Run, PX + KeyPad, PromptBase, White(0.92f * PA));
			PX += KeyWidth + Space;
		};
		Key(Click);
		P.Text(Or, PX, PromptBase, White(0.45f * PA));
		PX += Or.Width + Space;
		Key(Trigger);
		P.Text(Action, PX + 2.0f, PromptBase, White(0.72f * PA));
	}
}
