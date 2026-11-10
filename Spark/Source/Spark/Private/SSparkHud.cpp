#include "SSparkHud.h"

#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "Misc/App.h"
#include "Misc/CommandLine.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Textures/SlateShaderResource.h"

namespace SparkHud
{
	// ---------------------------------------------------------------------------------------------
	// Tunables. Layout is in Slate units on a 1920x1080 reference.

	constexpr float Margin = 56.0f;               // from the screen edge to the corner readouts
	constexpr float TopY = 52.0f;
	constexpr float GaugeWidth = 168.0f;          // the hairline under the motes and the time
	constexpr float DashFromBottom = 62.0f;       // center of the dash ring
	constexpr float DashRadius = 13.0f;
	constexpr float PipOffset = 52.0f;            // light pips, left and right of the ring
	constexpr float HintFromBottom = 150.0f;
	constexpr float HintPitch = 196.0f;

	constexpr float TitleY = 0.36f;               // baseline, fraction of the screen height
	constexpr float TitleFadeIn = 1.5f;           // seconds
	constexpr float TitleHoldFirst = 2.6f;        // the title stays at least this long on the first run...
	constexpr float TitleHoldAgain = 1.2f;        // ...and on a rerun
	constexpr float TitleMaxHold = 10.0f;         // and leaves by itself after this
	constexpr float TitleFadeOut = 1.1f;

	constexpr float HintMinShow = 3.0f;           // a hint stays at least this long, then leaves once its move was used
	constexpr float HintAfterUse = 1.0f;
	constexpr float HintMaxShow = 18.0f;

	constexpr float NoticeY = 0.235f;
	constexpr float NoticeLength = 2.4f;
	constexpr float FlyTime = 0.55f;              // a collected mote's flight to the counter
	constexpr float DeathPeak = 0.42f;            // strongest edge tint when dying

	constexpr float FinishDelay = 0.5f;           // the end card starts this long after the exit
	constexpr int32 GoalMaxDeaths = 3;
	constexpr float ParSecondsPerCell = 0.5f;     // par time = level width in cells x this, rounded to 5 s
	constexpr float ParMinimum = 30.0f;

	const TCHAR* const Subtitle = TEXT("A SMALL LIGHT IN A VAST DARK MACHINE");
	const TCHAR* const FinishKicker = TEXT("THE LIGHT IS HOME");
	const TCHAR* const Ratings[4] = { TEXT("A FLICKER"), TEXT("GLOWING"), TEXT("BRILLIANT"), TEXT("RADIANT") };

	/** The first run of a session gets the full title and the controls; reruns get on with it. */
	static int32 RunsStarted = 0;

	// ---------------------------------------------------------------------------------------------

	FLinearColor Srgb(uint32 Rgb, float Alpha = 1.0f)
	{
		FLinearColor Color(FColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF));
		Color.A = Alpha;
		return Color;
	}

	FLinearColor White(float Alpha) { return FLinearColor(1.0f, 1.0f, 1.0f, Alpha); }
	FLinearColor Black(float Alpha) { return FLinearColor(0.0f, 0.0f, 0.0f, Alpha); }

	FLinearColor WithAlpha(FLinearColor Color, float Alpha)
	{
		Color.A = Alpha;
		return Color;
	}

	FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float T) { return A + (B - A) * T; }

	FLinearColor LightColor(ESparkPolarity Polarity) { return Polarity == ESparkPolarity::Cyan ? Srgb(0x2CC6FF) : Srgb(0xFF8A2A); }

	float Phase(float Time, float Start, float Duration) { return FMath::Clamp((Time - Start) / Duration, 0.0f, 1.0f); }
	float EaseOut(float T) { T = 1.0f - T; return 1.0f - T * T * T; }
	float Smooth(float T) { return T * T * (3.0f - 2.0f * T); }

	/** Roboto cap height for a Slate font size (points at 96 dpi). */
	float CapHeight(float Size) { return Size * (96.0f / 72.0f) * 0.711f; }

	/** "1:23.4" */
	FString FormatTime(float Seconds)
	{
		const int32 Tenths = FMath::Max(FMath::FloorToInt(Seconds * 10.0f), 0);
		return FString::Printf(TEXT("%d:%02d.%d"), Tenths / 600, (Tenths / 10) % 60, Tenths % 10);
	}

	/**
	 * Thin immediate-mode layer over the Slate draw elements. Shapes are triangles with vertex colors
	 * and a one pixel feathered edge (Slate has no MSAA); they are batched until something else
	 * (text, a box) has to go on top. Colors are linear with straight alpha.
	 */
	class FPainter
	{
	public:
		FPainter(const FGeometry& InGeometry, FSlateWindowElementList& InElements, int32 InLayer, FSlateRoundedBoxBrush& InBrush,
			const FSlateFontInfo* InFonts, const float* InTracking, TMap<uint32, FGlyph>& InGlyphs, float& InGlyphScale)
			: Layer(InLayer)
			, Scale(FMath::Max(InGeometry.Scale, 0.01f))
			, Feather(1.0f / FMath::Max(InGeometry.Scale, 0.01f))
			, Geometry(InGeometry)
			, Elements(InElements)
			, Brush(InBrush)
			, Fonts(InFonts)
			, Tracking(InTracking)
			, Glyphs(InGlyphs)
			, Transform(InGeometry.GetAccumulatedRenderTransform())
			, FontCache(FSlateApplication::Get().GetRenderer()->GetFontCache())
		{
			// Any opaque white texel will do for vertex-colored triangles.
			if (const FSlateBrush* WhiteBrush = FCoreStyle::Get().GetBrush("GenericWhiteBox"))
			{
				Handle = FSlateApplication::Get().GetRenderer()->GetResourceHandle(*WhiteBrush);
				if (const FSlateShaderResourceProxy* Proxy = Handle.GetResourceProxy())
				{
					WhiteUV = FVector2f(Proxy->StartUV) + FVector2f(Proxy->SizeUV) * 0.5f;
				}
			}
			if (!FMath::IsNearlyEqual(InGlyphScale, Scale))
			{
				Glyphs.Reset();
				InGlyphScale = Scale;
			}
			static const bool bSafeMode = FParse::Param(FCommandLine::Get(), TEXT("hudsafe"));
			bSafe = bSafeMode;
		}

		~FPainter() { Flush(); }

		int32 Layer;

		// ---- shapes ----

		/** A soft radial light: brightest in the middle, gone at the radius. */
		void Glow(const FVector2f& C, float RadiusX, float RadiusY, const FLinearColor& Color, float Alpha)
		{
			if (Alpha <= 0.002f || RadiusX <= 0.0f || RadiusY <= 0.0f)
			{
				return;
			}
			static const float Stops[] = { 0.0f, 0.12f, 0.3f, 0.55f, 0.8f, 1.0f };
			static const float Falloff[] = { 1.0f, 0.72f, 0.36f, 0.12f, 0.03f, 0.0f };
			if (bSafe)
			{
				for (int32 i = 1; i < 5; ++i)
				{
					Box(C - FVector2f(RadiusX, RadiusY) * Stops[i], FVector2f(RadiusX, RadiusY) * (2.0f * Stops[i]), WithAlpha(Color, Alpha * (Falloff[i - 1] - Falloff[i])), RadiusX);
				}
				return;
			}
			const int32 N = FMath::Clamp(FMath::RoundToInt(FMath::Max(RadiusX, RadiusY) * Scale * 0.4f), 20, 64);
			const int32 Base = Verts.Num();
			Vert(C, WithAlpha(Color, Alpha));
			for (int32 r = 1; r < 6; ++r)
			{
				const FLinearColor Col = WithAlpha(Color, Alpha * Falloff[r]);
				for (int32 i = 0; i < N; ++i)
				{
					const float A = i * (2.0f * PI / N);
					Vert(C + FVector2f(FMath::Cos(A) * RadiusX, FMath::Sin(A) * RadiusY) * Stops[r], Col);
				}
			}
			for (int32 i = 0; i < N; ++i)
			{
				const int32 J = (i + 1) % N;
				Tri(Base, Base + 1 + i, Base + 1 + J);
				for (int32 r = 1; r < 5; ++r)
				{
					const int32 In = Base + 1 + (r - 1) * N;
					const int32 Out = In + N;
					Quad(In + i, In + J, Out + J, Out + i);
				}
			}
			Budget();
		}

		void Glow(const FVector2f& C, float Radius, const FLinearColor& Color, float Alpha) { Glow(C, Radius, Radius, Color, Alpha); }

		/** A convex shape with a feathered edge; one color per corner. */
		void Poly(const FVector2f* Points, const FLinearColor* Colors, int32 N)
		{
			if (N < 3)
			{
				return;
			}
			FVector2f Center = FVector2f::ZeroVector;
			for (int32 i = 0; i < N; ++i)
			{
				Center += Points[i];
			}
			Center /= static_cast<float>(N);
			const int32 Base = Verts.Num();
			for (int32 i = 0; i < N; ++i)
			{
				Vert(Points[i], Colors[i]);
			}
			for (int32 i = 0; i < N; ++i)
			{
				// Push the corner outward along the average of its two edge normals.
				const FVector2f& Prev = Points[(i + N - 1) % N];
				const FVector2f& Next = Points[(i + 1) % N];
				FVector2f N0 = Normal(Prev, Points[i], Center);
				FVector2f N1 = Normal(Points[i], Next, Center);
				FVector2f Dir = N0 + N1;
				const float Len = Dir.Size();
				Dir = Len > 1.e-4f ? Dir / Len : N0;
				const float Miter = FMath::Min(1.0f / FMath::Max(FVector2f::DotProduct(Dir, N0), 0.34f), 3.0f);
				Vert(Points[i] + Dir * (Feather * Miter), WithAlpha(Colors[i], 0.0f));
			}
			for (int32 i = 1; i + 1 < N; ++i)
			{
				Tri(Base, Base + i, Base + i + 1);
			}
			for (int32 i = 0; i < N; ++i)
			{
				const int32 J = (i + 1) % N;
				Quad(Base + i, Base + J, Base + N + J, Base + N + i);
			}
			Budget();
		}

		void Disc(const FVector2f& C, float Radius, const FLinearColor& Color)
		{
			if (Color.A <= 0.002f || Radius <= 0.0f)
			{
				return;
			}
			if (bSafe)
			{
				Box(C - FVector2f(Radius, Radius), FVector2f(Radius, Radius) * 2.0f, Color, Radius);
				return;
			}
			FVector2f Points[40];
			FLinearColor Colors[40];
			const int32 N = FMath::Clamp(FMath::RoundToInt(Radius * Scale * 1.2f) + 10, 12, 40);
			const float Core = FMath::Max(Radius - 0.5f * Feather, 0.1f * Feather);
			for (int32 i = 0; i < N; ++i)
			{
				const float A = i * (2.0f * PI / N);
				Points[i] = C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Core;
				Colors[i] = Color;
			}
			Poly(Points, Colors, N);
		}

		/** A ring, or the part of it from From to To (turns, clockwise from the top). */
		void Ring(const FVector2f& C, float Radius, float Thickness, const FLinearColor& Color, float From = 0.0f, float To = 1.0f)
		{
			if (Color.A <= 0.002f || To - From <= 0.001f || Radius <= 0.0f)
			{
				return;
			}
			if (bSafe)
			{
				Box(C - FVector2f(Radius, Radius), FVector2f(Radius, Radius) * 2.0f, FLinearColor::Transparent, Radius, WithAlpha(Color, Color.A * (To - From)), Thickness);
				return;
			}
			const float Half = FMath::Max(0.5f * (Thickness - Feather), 0.0f);
			const FLinearColor Core = WithAlpha(Color, Color.A * FMath::Min(Thickness / Feather, 1.0f));
			const FLinearColor Clear = WithAlpha(Color, 0.0f);
			const float Radii[4] = { Radius - Half - Feather, Radius - Half, Radius + Half, Radius + Half + Feather };
			const int32 N = FMath::Clamp(FMath::RoundToInt(Radius * Scale * 1.4f * (To - From)) + 8, 8, 96);
			const int32 Base = Verts.Num();
			for (int32 i = 0; i <= N; ++i)
			{
				const float A = (FMath::Lerp(From, To, static_cast<float>(i) / N) - 0.25f) * 2.0f * PI;
				const FVector2f Dir(FMath::Cos(A), FMath::Sin(A));
				for (int32 r = 0; r < 4; ++r)
				{
					Vert(C + Dir * FMath::Max(Radii[r], 0.0f), (r == 1 || r == 2) ? Core : Clear);
				}
			}
			for (int32 i = 0; i < N; ++i)
			{
				const int32 A = Base + i * 4;
				for (int32 r = 0; r < 3; ++r)
				{
					Quad(A + r, A + r + 1, A + 4 + r + 1, A + 4 + r);
				}
			}
			Budget();
		}

		/** A straight line with a color at each end. */
		void Line(const FVector2f& A, const FVector2f& B, float Thickness, const FLinearColor& ColorA, const FLinearColor& ColorB)
		{
			if ((ColorA.A <= 0.002f && ColorB.A <= 0.002f) || Thickness <= 0.0f)
			{
				return;
			}
			if (bSafe)
			{
				Box(FVector2f(FMath::Min(A.X, B.X), FMath::Min(A.Y, B.Y) - 0.5f * Thickness), FVector2f(FMath::Abs(B.X - A.X), FMath::Abs(B.Y - A.Y) + Thickness), Mix(ColorA, ColorB, 0.5f), 0.0f);
				return;
			}
			FVector2f Along = B - A;
			const float Len = Along.Size();
			if (Len < 1.e-3f)
			{
				return;
			}
			// A level or upright hairline has to sit on whole pixels, or it smears over two rows and dims.
			FVector2f Shift = FVector2f::ZeroVector;
			const float Pixels = FMath::Max(FMath::RoundToFloat(Thickness * Scale), 1.0f);
			if (FMath::Abs(Along.Y) < 1.e-3f)
			{
				Shift.Y = (FMath::RoundToFloat(A.Y * Scale - 0.5f * Pixels) + 0.5f * Pixels) / Scale - A.Y;
			}
			else if (FMath::Abs(Along.X) < 1.e-3f)
			{
				Shift.X = (FMath::RoundToFloat(A.X * Scale - 0.5f * Pixels) + 0.5f * Pixels) / Scale - A.X;
			}
			Along /= Len;
			const FVector2f Side(-Along.Y, Along.X);
			const float Half = FMath::Max(0.5f * (Thickness - Feather), 0.0f);
			const float Coverage = FMath::Min(Thickness / Feather, 1.0f);
			const FLinearColor CA = WithAlpha(ColorA, ColorA.A * Coverage);
			const FLinearColor CB = WithAlpha(ColorB, ColorB.A * Coverage);
			const float Offsets[4] = { -Half - Feather, -Half, Half, Half + Feather };
			const int32 Base = Verts.Num();
			for (int32 r = 0; r < 4; ++r)
			{
				const bool bCore = r == 1 || r == 2;
				Vert(A + Shift + Side * Offsets[r], bCore ? CA : WithAlpha(CA, 0.0f));
				Vert(B + Shift + Side * Offsets[r], bCore ? CB : WithAlpha(CB, 0.0f));
			}
			for (int32 r = 0; r < 3; ++r)
			{
				Quad(Base + r * 2, Base + r * 2 + 1, Base + r * 2 + 3, Base + r * 2 + 2);
			}
			Budget();
		}

		/** A horizontal line, brightest in the middle and gone at both ends. */
		void FadeLine(const FVector2f& C, float Half, float Thickness, const FLinearColor& Color)
		{
			if (Half <= 0.2f)
			{
				return;
			}
			const FLinearColor Clear = WithAlpha(Color, 0.0f);
			Line(C - FVector2f(Half, 0.0f), C, Thickness, Clear, Color);
			Line(C, C + FVector2f(Half, 0.0f), Thickness, Color, Clear);
		}

		void Diamond(const FVector2f& C, float Radius, const FLinearColor& Color, bool bFilled, float Thickness = 1.25f)
		{
			if (Color.A <= 0.002f)
			{
				return;
			}
			const FVector2f Points[4] = { C + FVector2f(0.0f, -Radius), C + FVector2f(Radius, 0.0f), C + FVector2f(0.0f, Radius), C + FVector2f(-Radius, 0.0f) };
			if (bSafe)
			{
				Box(C - FVector2f(Radius, Radius) * 0.7f, FVector2f(Radius, Radius) * 1.4f, bFilled ? Color : FLinearColor::Transparent, 0.0f, Color, bFilled ? 0.0f : Thickness);
			}
			else if (bFilled)
			{
				const FLinearColor Colors[4] = { Color, Color, Color, Color };
				Poly(Points, Colors, 4);
			}
			else
			{
				for (int32 i = 0; i < 4; ++i)
				{
					Line(Points[i], Points[(i + 1) % 4], Thickness, Color, Color);
				}
			}
		}

		/** A four-point spark: two crossed needles. */
		void Spark(const FVector2f& C, float Radius, const FLinearColor& Color, float Rotation = 0.0f)
		{
			if (Color.A <= 0.002f)
			{
				return;
			}
			if (bSafe)
			{
				Disc(C, Radius * 0.4f, Color);
				return;
			}
			const FVector2f X(FMath::Cos(Rotation), FMath::Sin(Rotation));
			const FVector2f Y(-X.Y, X.X);
			const float Waist = Radius * 0.2f;
			const FLinearColor Colors[4] = { Color, Color, Color, Color };
			const FVector2f Tall[4] = { C - Y * Radius, C + X * Waist, C + Y * Radius, C - X * Waist };
			const FVector2f Wide[4] = { C - X * (Radius * 0.7f), C + Y * Waist, C + X * (Radius * 0.7f), C - Y * Waist };
			Poly(Tall, Colors, 4);
			Poly(Wide, Colors, 4);
		}

		/** Tints the screen towards its edges; clear inside Inner (fraction of the half diagonal). */
		void Vignette(const FVector2f& Screen, const FLinearColor& Color, float Alpha, float Inner)
		{
			if (Alpha <= 0.002f)
			{
				return;
			}
			if (bSafe)
			{
				Box(FVector2f::ZeroVector, Screen, FLinearColor::Transparent, 0.0f, WithAlpha(Color, Alpha * 0.6f), 0.06f * Screen.Y);
				return;
			}
			const FVector2f C = Screen * 0.5f;
			const float D = C.Size();
			const float Radii[3] = { Inner * D, FMath::Lerp(Inner, 1.0f, 0.55f) * D, D };
			const float Alphas[3] = { 0.0f, 0.3f * Alpha, Alpha };
			const int32 N = 56;
			const int32 Base = Verts.Num();
			for (int32 r = 0; r < 3; ++r)
			{
				const FLinearColor Col = WithAlpha(Color, Alphas[r]);
				for (int32 i = 0; i < N; ++i)
				{
					const float A = i * (2.0f * PI / N);
					Vert(C + FVector2f(FMath::Cos(A), FMath::Sin(A)) * Radii[r], Col);
				}
			}
			for (int32 i = 0; i < N; ++i)
			{
				const int32 J = (i + 1) % N;
				for (int32 r = 0; r < 2; ++r)
				{
					Quad(Base + r * N + i, Base + r * N + J, Base + (r + 1) * N + J, Base + (r + 1) * N + i);
				}
			}
			Budget();
		}

		/** A rounded box from the stock Slate brush (crisp at any scale): fills, key caps. */
		void Box(const FVector2f& Pos, const FVector2f& Size, const FLinearColor& Fill, float Radius,
			const FLinearColor& Outline = FLinearColor::Transparent, float OutlineWidth = 0.0f)
		{
			const bool bOutline = OutlineWidth > 0.0f && Outline.A > 0.002f;
			if (Size.X <= 0.0f || Size.Y <= 0.0f || (Fill.A <= 0.002f && !bOutline))
			{
				return;
			}
			Flush();
			Radius = FMath::Min(Radius, 0.5f * FMath::Min(Size.X, Size.Y));
			Brush.OutlineSettings.CornerRadii = FVector4(Radius, Radius, Radius, Radius);
			Brush.OutlineSettings.RoundingType = ESlateBrushRoundingType::FixedRadius;
			Brush.OutlineSettings.Color = bOutline ? Outline : FLinearColor::Transparent;
			Brush.OutlineSettings.Width = bOutline ? OutlineWidth : 0.0f;
			Brush.OutlineSettings.bUseBrushTransparency = false;
			FSlateDrawElement::MakeBox(Elements, ++Layer, Paint(Pos, Size), &Brush, ESlateDrawEffect::None, Fill);
		}

		// ---- text: one glyph at a time, with our own tracking, so centering is exact at any scale ----

		float TrackingOf(EFont Font) const { return Tracking[Font] * 0.001f * Fonts[Font].Size * (96.0f / 72.0f); }

		float Measure(const FString& String, EFont Font, float Spread = 0.0f)
		{
			float Width = 0.0f;
			for (int32 i = 0; i < String.Len(); ++i)
			{
				Width += Glyph(Font, String[i]).Advance;
			}
			return Width + FMath::Max(String.Len() - 1, 0) * (TrackingOf(Font) + Spread);
		}

		/** Draws a string with its baseline at Baseline. Align: 0 starts at X, 0.5 centers on it, 1 ends at it. Returns the width. */
		float Text(const FString& String, EFont Font, float X, float Baseline, const FLinearColor& Color, float Align = 0.0f, float Spread = 0.0f)
		{
			const float Width = Measure(String, Font, Spread);
			if (Color.A <= 0.002f || String.IsEmpty())
			{
				return Width;
			}
			Flush();
			++Layer;
			const float Step = TrackingOf(Font) + Spread;
			float Pen = X - Width * Align;
			for (int32 i = 0; i < String.Len(); ++i)
			{
				const FGlyph& G = Glyph(Font, String[i]);
				if (G.Glyphs.IsValid() && String[i] != TEXT(' '))
				{
					// Whole pixels, or the rasterized glyph is resampled and goes soft.
					const FVector2f Pos(FMath::RoundToFloat(Pen * Scale) / Scale, FMath::RoundToFloat((Baseline - G.Ascent) * Scale) / Scale);
					FSlateDrawElement::MakeShapedText(Elements, Layer, Paint(Pos, FVector2f(G.Advance, G.Height)),
						G.Glyphs.ToSharedRef(), ESlateDrawEffect::None, Color, FLinearColor::Transparent);
				}
				Pen += G.Advance + Step;
			}
			return Width;
		}

		float Scale;
		float Feather;   // one physical pixel, in local units

	private:
		const FGlyph& Glyph(EFont Font, TCHAR Char)
		{
			const uint32 Key = (static_cast<uint32>(Font) << 16) | static_cast<uint32>(Char & 0xFFFF);
			if (const FGlyph* Found = Glyphs.Find(Key))
			{
				return *Found;
			}
			FGlyph G;
			const FShapedGlyphSequenceRef Shaped = FontCache->ShapeUnidirectionalText(FString::Chr(Char), Fonts[Font], Scale, TextBiDi::ETextDirection::LeftToRight, ETextShapingMethod::Auto);
			G.Glyphs = Shaped;
			G.Advance = Shaped->GetMeasuredWidth() / Scale;
			G.Height = Shaped->GetMaxTextHeight() / Scale;
			G.Ascent = (Shaped->GetMaxTextHeight() + Shaped->GetTextBaseline()) / Scale;
			return Glyphs.Add(Key, MoveTemp(G));
		}

		static FVector2f Normal(const FVector2f& A, const FVector2f& B, const FVector2f& Inside)
		{
			FVector2f N(-(B.Y - A.Y), B.X - A.X);
			const float Len = N.Size();
			N = Len > 1.e-5f ? N / Len : FVector2f(0.0f, -1.0f);
			return FVector2f::DotProduct(N, A - Inside) < 0.0f ? -N : N;
		}

		void Vert(const FVector2f& Pos, const FLinearColor& Color)
		{
			Verts.Add(FSlateVertex::Make<ESlateVertexRounding::Disabled>(Transform, Pos, WhiteUV, Color.GetClamped().ToFColorSRGB()));
		}

		void Tri(int32 A, int32 B, int32 C)
		{
			Indices.Add(static_cast<SlateIndex>(A));
			Indices.Add(static_cast<SlateIndex>(B));
			Indices.Add(static_cast<SlateIndex>(C));
		}

		void Quad(int32 A, int32 B, int32 C, int32 D)
		{
			Tri(A, B, C);
			Tri(A, C, D);
		}

		/** Index type may be 16 bit: never let a batch grow near that. */
		void Budget()
		{
			if (Verts.Num() > 40000)
			{
				Flush();
			}
		}

		void Flush()
		{
			if (Indices.Num() > 0)
			{
				FSlateDrawElement::MakeCustomVerts(Elements, ++Layer, Handle, Verts, Indices, nullptr, 0, 0);
			}
			Verts.Reset();
			Indices.Reset();
		}

		FPaintGeometry Paint(const FVector2f& Pos, const FVector2f& Size) const
		{
			return Geometry.ToPaintGeometry(Size, FSlateLayoutTransform(Pos));
		}

		const FGeometry& Geometry;
		FSlateWindowElementList& Elements;
		FSlateRoundedBoxBrush& Brush;
		const FSlateFontInfo* Fonts;
		const float* Tracking;
		TMap<uint32, FGlyph>& Glyphs;
		FSlateRenderTransform Transform;
		TSharedRef<FSlateFontCache> FontCache;
		FSlateResourceHandle Handle;
		FVector2f WhiteUV = FVector2f(0.5f, 0.5f);
		TArray<FSlateVertex> Verts;
		TArray<SlateIndex> Indices;
		bool bSafe = false;
	};

	/** A key cap (rounded) or a pad button (round), with its label. Returns the width. */
	float KeyWidth(FPainter& P, const FString& Label, bool bRound)
	{
		return bRound ? 24.0f : FMath::Max(26.0f, P.Measure(Label, Font_Key) + 18.0f);
	}

	void Key(FPainter& P, const FString& Label, float X, float CenterY, bool bRound, float Alpha)
	{
		const float Width = KeyWidth(P, Label, bRound);
		P.Box(FVector2f(X, CenterY - 12.0f), FVector2f(Width, 24.0f), Srgb(0x080C12, 0.4f * Alpha), bRound ? 12.0f : 5.0f, White(0.5f * Alpha), 1.0f);
		P.Text(Label, Font_Key, X + 0.5f * Width, CenterY + 0.5f * CapHeight(10.0f), White(0.92f * Alpha), 0.5f);
	}
}

using namespace SparkHud;

SSparkHud::SSparkHud()
	: BoxBrush(FLinearColor::White, 0.0f)
{
}

void SSparkHud::Construct(const FArguments& InArgs)
{
	SetVisibility(EVisibility::HitTestInvisible);

	const auto Set = [this](EFont Font, const ANSICHAR* Typeface, float Size, float Track)
	{
		Fonts[Font] = FCoreStyle::GetDefaultFontStyle(Typeface, Size);
		Tracking[Font] = Track;
	};
	//  font              face       pt     tracking (em/1000)
	Set(Font_Title,      "Light",   80.0f, 520.0f);
	Set(Font_Sub,        "Regular", 11.0f, 620.0f);
	Set(Font_Count,      "Light",   30.0f, 20.0f);
	Set(Font_CountTotal, "Regular", 13.0f, 40.0f);
	Set(Font_Label,      "Bold",    8.0f,  460.0f);
	Set(Font_Timer,      "Light",   22.0f, 30.0f);
	Set(Font_Notice,     "Medium",  12.0f, 640.0f);
	Set(Font_Key,        "Medium",  10.0f, 80.0f);
	Set(Font_Kicker,     "Bold",    10.0f, 700.0f);
	Set(Font_Hero,       "Light",   92.0f, 10.0f);
	Set(Font_Stat,       "Light",   32.0f, 20.0f);
	Set(Font_StatSmall,  "Regular", 15.0f, 40.0f);
	Set(Font_Rating,     "Light",   24.0f, 560.0f);
	Set(Font_Goal,       "Bold",    8.0f,  380.0f);
	Set(Font_Prompt,     "Bold",    9.0f,  420.0f);

	Light = LightColor(ESparkPolarity::Cyan);
	DeathColor = Light;
	bFirstRun = RunsStarted == 0;
	bHints = bFirstRun;
	++RunsStarted;
}

FVector2D SSparkHud::ComputeDesiredSize(float LayoutScaleMultiplier) const
{
	return FVector2D(1920.0, 1080.0);
}

// ---------------------------------------------------------------------------------------------
// State

void SSparkHud::HandleEvent(ESparkEvent Type, float Value)
{
	const auto Used = [this](int32 Index)
	{
		if (!bUsed[Index])
		{
			bUsed[Index] = true;
			UsedTime[Index] = HintTime;
		}
	};
	switch (Type)
	{
	case ESparkEvent::Jump:
	case ESparkEvent::WallJump:
		Used(1);
		break;
	case ESparkEvent::DashStart:
		Used(2);
		break;
	case ESparkEvent::Switch:
		Used(3);
		SwitchBloom = 1.0f;
		break;
	case ESparkEvent::MoteCollected:
	{
		for (FFly& Fly : Flies)
		{
			if (!Fly.bActive)
			{
				Fly.bActive = true;
				Fly.From = Frame.PlayerScreen;
				Fly.T = 0.0f;
				break;
			}
		}
		break;
	}
	case ESparkEvent::CheckpointLit:
		ShowNotice(TEXT("CHECKPOINT"));
		break;
	case ESparkEvent::Die:
		SinceDeath = 0.0f;
		DeathColor = Light;
		break;
	case ESparkEvent::Respawn:
		RespawnFlash = 1.0f;
		break;
	case ESparkEvent::ChaseStart:
		ShowNotice(TEXT("RUN"));
		break;
	case ESparkEvent::SurgeStart:
		ShowNotice(TEXT("CLIMB"));
		break;
	case ESparkEvent::Hint:
	{
		static const TCHAR* Hints[] = { TEXT(""), TEXT("DASH THROUGH ENEMIES"), TEXT("HOLD JUMP TO GLIDE"), TEXT("LIGHT EVERY SOCKET"), TEXT("YOUR OWN COLOR CANNOT HURT YOU"), TEXT("THE GATE NEEDS ITS POWER CELLS") };
		const int32 Id = FMath::RoundToInt(Value);
		if (Id > 0 && Id < UE_ARRAY_COUNT(Hints))
		{
			ShowNotice(Hints[Id]);
		}
		break;
	}
	case ESparkEvent::CellCollected:
		ShowNotice(TEXT("POWER CELL"));
		break;
	case ESparkEvent::EnemyKilled:
		ChainPulse = 1.0f;
		break;
	default:
		break;
	}
}

void SSparkHud::ShowNotice(const TCHAR* Text)
{
	if (NoticeTime < NoticeLength)
	{
		if (NoticeQueue.Num() < 3 && Notice != Text && !NoticeQueue.Contains(Text))
		{
			NoticeQueue.Add(Text);
		}
		return;
	}
	Notice = Text;
	NoticeTime = 0.0f;
}

void SSparkHud::Tick(const FGeometry& AllottedGeometry, const double InCurrentTime, const float InDeltaTime)
{
	SLeafWidget::Tick(AllottedGeometry, InCurrentTime, InDeltaTime);
	// Engine frame time rather than Slate's wall clock, so fixed-step captures animate at the right speed.
	Advance(FMath::Clamp(static_cast<float>(FApp::GetDeltaTime()), 0.0f, 0.1f));
	Invalidate(EInvalidateWidgetReason::Paint);
}

void SSparkHud::Advance(float DeltaTime)
{
	HudTime += DeltaTime;
	NoticeTime += DeltaTime;
	SinceDeath += DeltaTime;
	if (!Frame.bValid)
	{
		return;
	}

	Light = Mix(Light, LightColor(Frame.Polarity), 1.0f - FMath::Exp(-14.0f * DeltaTime));
	SwitchBloom = FMath::Max(0.0f, SwitchBloom - DeltaTime * 2.4f);
	RespawnFlash = FMath::Max(0.0f, RespawnFlash - DeltaTime * 4.0f);
	MotePulse = FMath::Max(0.0f, MotePulse - DeltaTime * 2.8f);
	ChainPulse = FMath::Max(0.0f, ChainPulse - DeltaTime * 3.5f);
	// The chain counter lingers a moment after the chain ends.
	if (Frame.Chain >= 2)
	{
		ChainShown = Frame.Chain;
		ChainShow = 1.6f;
	}
	else
	{
		ChainShow = FMath::Max(0.0f, ChainShow - DeltaTime);
	}

	// Title: fades in, holds until the player moves, then makes room for the live HUD.
	TitleIn = Phase(HudTime, 0.25f, TitleFadeIn);
	if (Frame.Speed > 80.0f)
	{
		if (!bMoved)
		{
			bUsed[0] = true;
			UsedTime[0] = HintTime;
		}
		bMoved = true;
	}
	const float Hold = bFirstRun ? TitleHoldFirst : TitleHoldAgain;
	if ((bMoved && HudTime > Hold) || HudTime > TitleMaxHold)
	{
		TitleOut = FMath::Min(1.0f, TitleOut + DeltaTime / TitleFadeOut);
	}
	HudIn = Smooth(Phase(TitleOut, 0.25f, 0.75f));

	// Controls: each leaves once its move has been used.
	if (bHints && HudIn > 0.0f)
	{
		HintTime += DeltaTime;
		bool bAnyLeft = false;
		for (int32 i = 0; i < 4; ++i)
		{
			const bool bLeave = HintTime > HintMaxShow || (bUsed[i] && HintTime > HintMinShow && HintTime > UsedTime[i] + HintAfterUse);
			HintAlpha[i] = FMath::Clamp(HintAlpha[i] + (bLeave ? -DeltaTime / 0.7f : DeltaTime / 0.6f), 0.0f, 1.0f);
			bAnyLeft |= !bLeave || HintAlpha[i] > 0.0f;
		}
		bHints = bAnyLeft;
	}

	// Dash: empties at once, refills with a flash and a ripple.
	if (Frame.bHasDash)
	{
		if (!bHadDash)
		{
			DashFlash = 1.0f;
			DashRipple = 0.0f;
		}
		DashFill = FMath::Min(1.0f, DashFill + DeltaTime / 0.16f);
	}
	else
	{
		DashFill = FMath::Max(0.0f, DashFill - DeltaTime / 0.07f);
	}
	bHadDash = Frame.bHasDash;
	DashFlash = FMath::Max(0.0f, DashFlash - DeltaTime * 3.2f);
	DashRipple = FMath::Min(1.0f, DashRipple + DeltaTime / 0.45f);

	// Motes: the counter ticks when the spark arrives.
	bool bFlying = false;
	for (FFly& Fly : Flies)
	{
		if (Fly.bActive)
		{
			Fly.T += DeltaTime / FlyTime;
			if (Fly.T >= 1.0f)
			{
				Fly.bActive = false;
				ShownMotes = FMath::Min(ShownMotes + 1, Frame.Motes);
				MotePulse = 1.0f;
			}
			else
			{
				bFlying = true;
			}
		}
	}
	if (!bFlying && ShownMotes != Frame.Motes)
	{
		ShownMotes = Frame.Motes;
		MotePulse = 1.0f;
	}
	if (!bAllMotesAnnounced && Frame.MoteTotal > 0 && ShownMotes >= Frame.MoteTotal)
	{
		bAllMotesAnnounced = true;
		ShowNotice(TEXT("EVERY MOTE FOUND"));
	}

	if (NoticeTime >= NoticeLength && NoticeQueue.Num() > 0)
	{
		Notice = NoticeQueue[0];
		NoticeQueue.RemoveAt(0);
		NoticeTime = 0.0f;
	}

	if (Frame.bFinished && !bFinished)
	{
		bFinished = true;
		SinceFinish = 0.0f;
		FinalTime = Frame.RunTime;
		FinalMotes = Frame.Motes;
		FinalTotal = Frame.MoteTotal;
		FinalDeaths = Frame.Deaths;
		ParSeconds = FMath::Max(ParMinimum, FMath::RoundToFloat(Frame.LevelWidth * ParSecondsPerCell / 5.0f) * 5.0f);
	}
	if (bFinished)
	{
		SinceFinish += DeltaTime;
	}
}

float SSparkHud::DeathAmount() const
{
	// A quick double flicker, like a tube failing, then gone.
	if (SinceDeath > 0.9f)
	{
		return 0.0f;
	}
	float Amount = FMath::Exp(-5.0f * SinceDeath);
	if (SinceDeath > 0.05f && SinceDeath < 0.085f)
	{
		Amount *= 0.3f;
	}
	if (SinceDeath > 0.14f && SinceDeath < 0.165f)
	{
		Amount *= 0.55f;
	}
	return Amount;
}

// ---------------------------------------------------------------------------------------------
// Painting

int32 SSparkHud::OnPaint(const FPaintArgs& Args, const FGeometry& AllottedGeometry, const FSlateRect& MyCullingRect,
	FSlateWindowElementList& OutDrawElements, int32 LayerId, const FWidgetStyle& InWidgetStyle, bool bParentEnabled) const
{
	if (!FSlateApplication::IsInitialized() || !FSlateApplication::Get().GetRenderer())
	{
		return LayerId;
	}

	const FVector2f Screen = AllottedGeometry.GetLocalSize();
	int32 Layer = LayerId;
	// Glows and the vignette reach past the edges: keep them inside the viewport (matters in the editor).
	OutDrawElements.PushClip(FSlateClippingZone(AllottedGeometry));
	{
		FPainter P(AllottedGeometry, OutDrawElements, LayerId, BoxBrush, Fonts, Tracking, Glyphs, GlyphScale);
		PaintDeath(P, Screen);
		PaintLive(P, Screen);
		PaintNotice(P, Screen);
		PaintTitle(P, Screen);
		PaintFinish(P, Screen);
		// The painter flushes its last batch when it goes out of scope, before the clip is popped.
		Layer = P.Layer + 1;
	}
	OutDrawElements.PopClip();
	return Layer;
}

void SSparkHud::PaintDeath(FPainter& P, const FVector2f& Screen) const
{
	const float Death = DeathAmount();
	if (Death > 0.002f)
	{
		P.Vignette(Screen, DeathColor, DeathPeak * Death, 0.35f);
		P.Box(FVector2f::ZeroVector, Screen, WithAlpha(DeathColor, 0.06f * Death), 0.0f);
	}
	if (RespawnFlash > 0.002f)
	{
		// The light re-forms where the robot comes back.
		const FVector2f At = Frame.PlayerScreen * Screen;
		const float Grow = 1.0f - RespawnFlash;
		P.Glow(At, 120.0f + 260.0f * Grow, Light, 0.3f * RespawnFlash);
		P.Ring(At, 30.0f + 150.0f * EaseOut(Grow), 1.5f, WithAlpha(Mix(Light, FLinearColor::White, 0.5f), 0.55f * RespawnFlash));
	}
}

void SSparkHud::PaintLive(FPainter& P, const FVector2f& Screen) const
{
	const float A = HudIn * (bFinished ? 1.0f - Phase(SinceFinish, 0.0f, 0.5f) : 1.0f);
	if (A <= 0.002f)
	{
		return;
	}
	const FLinearColor Lt = Mix(Light, FLinearColor::White, 0.45f);
	const FLinearColor Cyan = LightColor(ESparkPolarity::Cyan);
	const FLinearColor Amber = LightColor(ESparkPolarity::Amber);

	// --- motes, top left ---
	{
		const float X = Margin;
		const float Y = TopY;
		const float Breath = 0.5f + 0.5f * FMath::Sin(HudTime * 2.1f);
		const FVector2f Icon(X + 12.0f, Y + 16.0f);
		P.Glow(FVector2f(X + 70.0f, Y + 30.0f), 190.0f, 90.0f, FLinearColor::Black, 0.45f * A);
		P.Glow(Icon, 22.0f + 16.0f * MotePulse, Light, A * (0.30f + 0.10f * Breath + 0.5f * MotePulse));
		P.Spark(Icon, 11.0f + 4.0f * MotePulse, White(A));
		const float Width = P.Text(FString::Printf(TEXT("%02d"), ShownMotes), Font_Count, X + 36.0f, Y + 30.0f - 3.0f * MotePulse, White(0.96f * A));
		P.Text(FString::Printf(TEXT("/ %02d"), Frame.MoteTotal), Font_CountTotal, X + 36.0f + Width + 10.0f, Y + 30.0f, White(0.5f * A));
		// The gauge: a hairline that fills with light.
		const float LineY = Y + 48.0f;
		const float Fraction = Frame.MoteTotal > 0 ? FMath::Clamp(static_cast<float>(ShownMotes) / Frame.MoteTotal, 0.0f, 1.0f) : 0.0f;
		const FVector2f Tip(X + GaugeWidth * Fraction, LineY);
		P.Line(FVector2f(X, LineY), FVector2f(X + GaugeWidth, LineY), 1.0f, White(0.2f * A), White(0.05f * A));
		P.Line(FVector2f(X, LineY), Tip, 1.5f, WithAlpha(Light, 0.55f * A), WithAlpha(Light, A));
		P.Glow(Tip, 9.0f + 8.0f * MotePulse, Light, A * (0.7f + 0.3f * MotePulse));
		P.Disc(Tip, 1.6f, White(A));
		P.Text(TEXT("MOTES"), Font_Label, X, LineY + 19.0f, White(0.46f * A));
		// Power cells, when the level has them: small lozenges that light as they are found.
		for (int32 i = 0; i < Frame.CellTotal; ++i)
		{
			const FVector2f At(X + 6.0f + 20.0f * i, LineY + 46.0f);
			const bool bHave = i < Frame.Cells;
			const FLinearColor Violet(0.75f, 0.5f, 1.0f);
			if (bHave)
			{
				P.Glow(At, 14.0f, Violet, 0.8f * A);
			}
			P.Ring(At, 5.0f, 1.2f, bHave ? WithAlpha(Mix(Violet, FLinearColor::White, 0.5f), A) : White(0.3f * A));
			if (bHave)
			{
				P.Disc(At, 2.6f, White(A));
			}
		}
		if (Frame.CellTotal > 0)
		{
			P.Text(TEXT("CELLS"), Font_Label, X + 20.0f * Frame.CellTotal + 6.0f, LineY + 49.0f, White(0.46f * A));
		}
	}

	// --- chain, beside the robot: kills without touching the ground ---
	if (ChainShow > 0.0f && ChainShown >= 2)
	{
		const float Ac = A * FMath::Clamp(ChainShow / 0.4f, 0.0f, 1.0f);
		const FVector2f At(Frame.PlayerScreen.X * Screen.X, Frame.PlayerScreen.Y * Screen.Y - 86.0f - 10.0f * ChainPulse);
		const FLinearColor Hot = Mix(FLinearColor(1.0f, 0.45f, 0.12f), FLinearColor::White, 0.35f + 0.4f * ChainPulse);
		P.Glow(At - FVector2f(0.0f, 10.0f), 60.0f + 40.0f * ChainPulse, FLinearColor(1.0f, 0.4f, 0.1f), Ac * (0.25f + 0.45f * ChainPulse));
		P.Text(FString::Printf(TEXT("x%d"), ChainShown), Font_Count, At.X, At.Y, WithAlpha(Hot, Ac), 0.5f);
		P.Text(TEXT("CHAIN"), Font_Label, At.X, At.Y + 17.0f, White(0.7f * Ac), 0.5f);
	}

	// --- time, top right ---
	{
		const float X = Screen.X - Margin;
		const float Y = TopY;
		P.Glow(FVector2f(X - 70.0f, Y + 30.0f), 190.0f, 90.0f, FLinearColor::Black, 0.45f * A);
		P.Text(FormatTime(Frame.RunTime), Font_Timer, X, Y + 30.0f, White(0.86f * A), 1.0f);
		P.Line(FVector2f(X - GaugeWidth, Y + 48.0f), FVector2f(X, Y + 48.0f), 1.0f, White(0.05f * A), White(0.2f * A));
		P.Text(TEXT("TIME"), Font_Label, X, Y + 67.0f, White(0.46f * A), 1.0f);
	}

	// --- dash ring between the two light pips, bottom center ---
	{
		const FVector2f C(0.5f * Screen.X, Screen.Y - DashFromBottom);
		P.Glow(C, 150.0f, 60.0f, FLinearColor::Black, 0.45f * A);
		P.Glow(C, 30.0f + 14.0f * DashFlash, Light, A * FMath::Min(0.42f * DashFill + 0.6f * DashFlash, 1.0f));
		P.Ring(C, DashRadius, 1.5f, White(0.22f * A));
		P.Ring(C, DashRadius, 1.5f, WithAlpha(Lt, 0.95f * A), 0.0f, DashFill);
		P.Disc(C, 4.5f * DashFill + 3.0f * DashFlash, White(A * DashFill));
		if (DashRipple < 1.0f)
		{
			P.Ring(C, DashRadius + 24.0f * EaseOut(DashRipple), 1.2f, WithAlpha(Lt, 0.7f * A * (1.0f - DashRipple)));
		}
		for (int32 Side = -1; Side <= 1; Side += 2)
		{
			const FLinearColor& Pip = Side < 0 ? Cyan : Amber;
			const bool bOn = (Side < 0) == (Frame.Polarity == ESparkPolarity::Cyan);
			const FVector2f At = C + FVector2f(Side * PipOffset, 0.0f);
			P.Line(C + FVector2f(Side * 21.0f, 0.0f), At - FVector2f(Side * 10.0f, 0.0f), 1.0f, White(0.26f * A), White(0.06f * A));
			if (bOn)
			{
				P.Glow(At, 20.0f + 26.0f * SwitchBloom, Pip, A * (0.6f + 0.4f * SwitchBloom));
				P.Diamond(At, 5.5f + 1.5f * SwitchBloom, WithAlpha(Mix(Pip, FLinearColor::White, 0.55f), A), true);
				if (SwitchBloom > 0.0f)
				{
					P.Ring(At, 6.0f + 22.0f * EaseOut(1.0f - SwitchBloom), 1.0f, WithAlpha(Pip, 0.6f * A * SwitchBloom));
				}
			}
			else
			{
				P.Diamond(At, 4.5f, WithAlpha(Pip, 0.5f * A), false);
			}
		}
	}

	PaintHints(P, Screen, A);

	// --- collected motes fly to the counter ---
	const FVector2f Target(Margin + 12.0f, TopY + 16.0f);
	for (const FFly& Fly : Flies)
	{
		if (!Fly.bActive)
		{
			continue;
		}
		const FVector2f From = Fly.From * Screen;
		const FVector2f Control = (From + Target) * 0.5f + FVector2f(-120.0f, -160.0f);
		const auto At = [&](float T)
		{
			T = FMath::Clamp(T, 0.0f, 1.0f);
			return From * ((1.0f - T) * (1.0f - T)) + Control * (2.0f * (1.0f - T) * T) + Target * (T * T);
		};
		const float E = Smooth(FMath::Clamp(Fly.T, 0.0f, 1.0f));
		for (int32 k = 8; k >= 1; --k)
		{
			const float Tail0 = 1.0f - k / 9.0f;
			const float Tail1 = 1.0f - (k - 1) / 9.0f;
			P.Line(At(E - k * 0.025f), At(E - (k - 1) * 0.025f), 2.2f * Tail1, WithAlpha(Light, 0.7f * Tail0 * A), WithAlpha(Light, 0.7f * Tail1 * A));
		}
		const FVector2f Head = At(E);
		P.Glow(Head, 20.0f, Light, 0.8f * A);
		P.Spark(Head, 8.0f, White(A), E * 3.0f);
	}
}

void SSparkHud::PaintHints(FPainter& P, const FVector2f& Screen, float Alpha) const
{
	if (!bHints)
	{
		return;
	}
	struct FHint
	{
		const TCHAR* Caption;
		const TCHAR* Keys[2];
		const TCHAR* Pad;
	};
	static const FHint Hints[4] = {
		{ TEXT("MOVE"), { TEXT("A"), TEXT("D") }, TEXT("L") },
		{ TEXT("JUMP"), { TEXT("SPACE"), nullptr }, TEXT("A") },
		{ TEXT("DASH"), { TEXT("SHIFT"), nullptr }, TEXT("X") },
		{ TEXT("LIGHT"), { TEXT("E"), nullptr }, TEXT("Y") },
	};
	const FLinearColor Lt = Mix(Light, FLinearColor::White, 0.45f);
	const float CenterY = Screen.Y - HintFromBottom;
	const float X0 = 0.5f * Screen.X - 1.5f * HintPitch;
	for (int32 i = 0; i < 4; ++i)
	{
		const float A = Alpha * Smooth(HintAlpha[i]);
		if (A <= 0.002f)
		{
			continue;
		}
		const FHint& Hint = Hints[i];
		const float CenterX = X0 + i * HintPitch;
		P.Glow(FVector2f(CenterX, CenterY - 6.0f), 110.0f, 50.0f, FLinearColor::Black, 0.3f * A);
		P.Text(Hint.Caption, Font_Label, CenterX, CenterY - 20.0f, WithAlpha(Lt, 0.8f * A), 0.5f);
		// The row: key caps, a dot, the pad button.
		float Total = 12.0f + 24.0f;
		for (const TCHAR* KeyLabel : Hint.Keys)
		{
			if (KeyLabel)
			{
				Total += KeyWidth(P, KeyLabel, false) + 5.0f;
			}
		}
		float X = CenterX - 0.5f * Total;
		for (const TCHAR* KeyLabel : Hint.Keys)
		{
			if (KeyLabel)
			{
				Key(P, KeyLabel, X, CenterY, false, A);
				X += KeyWidth(P, KeyLabel, false) + 5.0f;
			}
		}
		P.Disc(FVector2f(X + 3.5f, CenterY), 1.2f, White(0.4f * A));
		Key(P, Hint.Pad, X + 12.0f, CenterY, true, A);
	}
}

void SSparkHud::PaintNotice(FPainter& P, const FVector2f& Screen) const
{
	if (NoticeTime >= NoticeLength || Notice.IsEmpty())
	{
		return;
	}
	const float In = Phase(NoticeTime, 0.0f, 0.35f);
	const float Out = Phase(NoticeTime, NoticeLength - 0.5f, 0.5f);
	const float A = EaseOut(In) * (1.0f - Out) * (bFinished ? 1.0f - Phase(SinceFinish, 0.0f, 0.4f) : 1.0f);
	const float CenterX = 0.5f * Screen.X;
	const float Y = Screen.Y * NoticeY;
	const float Spread = 6.0f * (1.0f - In) + 8.0f * Out;
	const float Half = 0.5f * P.Measure(Notice, Font_Notice, Spread) + 22.0f;
	const float LineY = Y - 0.5f * CapHeight(12.0f);
	const float Length = 96.0f * EaseOut(In);
	P.Glow(FVector2f(CenterX, LineY), Half + 120.0f, 46.0f, FLinearColor::Black, 0.5f * A);
	P.Text(Notice, Font_Notice, CenterX, Y, White(A), 0.5f, Spread);
	P.Line(FVector2f(CenterX - Half - Length, LineY), FVector2f(CenterX - Half, LineY), 1.0f, WithAlpha(Light, 0.0f), WithAlpha(Light, 0.9f * A));
	P.Line(FVector2f(CenterX + Half, LineY), FVector2f(CenterX + Half + Length, LineY), 1.0f, WithAlpha(Light, 0.9f * A), WithAlpha(Light, 0.0f));
	P.Diamond(FVector2f(CenterX - Half, LineY), 2.5f, White(A), true);
	P.Diamond(FVector2f(CenterX + Half, LineY), 2.5f, White(A), true);
}

void SSparkHud::PaintTitle(FPainter& P, const FVector2f& Screen) const
{
	const float A = Smooth(TitleIn) * (1.0f - Smooth(TitleOut));
	if (A <= 0.002f)
	{
		return;
	}
	const float CenterX = 0.5f * Screen.X;
	const float Base = Screen.Y * TitleY;
	P.Glow(FVector2f(CenterX, Base - 30.0f), 520.0f, 190.0f, FLinearColor::Black, 0.55f * A);
	P.Glow(FVector2f(CenterX, Base - 36.0f), 400.0f, 110.0f, Light, 0.13f * A);
	// The letters settle inward as they appear and drift apart as they leave.
	const float Spread = 40.0f * FMath::Square(1.0f - EaseOut(TitleIn)) + 60.0f * FMath::Square(TitleOut);
	P.Text(TEXT("SPARK"), Font_Title, CenterX, Base, White(A), 0.5f, Spread);
	const FVector2f Mid(CenterX, Base + 34.0f);
	P.FadeLine(Mid, 230.0f * EaseOut(TitleIn) * (1.0f - TitleOut), 1.0f, White(0.75f * A));
	P.Glow(Mid, 16.0f, Light, 0.9f * A);
	P.Spark(Mid, 6.0f, White(A), HudTime * 0.35f);
	P.Text(Subtitle, Font_Sub, CenterX, Base + 68.0f, White(0.72f * A * Phase(TitleIn, 0.5f, 0.5f)), 0.5f);
}

void SSparkHud::PaintFinish(FPainter& P, const FVector2f& Screen) const
{
	if (!bFinished || SinceFinish <= FinishDelay)
	{
		return;
	}
	const float T = SinceFinish - FinishDelay;
	const auto In = [T](float Start, float Duration) { return EaseOut(Phase(T, Start, Duration)); };
	const FLinearColor Lt = Mix(Light, FLinearColor::White, 0.45f);
	const float CX = 0.5f * Screen.X;
	const float CY = 0.5f * Screen.Y - 16.0f;

	// The world dims; the card is light on dark, no panel.
	const float Dim = Phase(T, 0.0f, 0.6f);
	P.Box(FVector2f::ZeroVector, Screen, Srgb(0x030509, 0.66f * Dim), 0.0f);
	P.Vignette(Screen, FLinearColor::Black, 0.6f * Dim, 0.3f);
	P.Glow(FVector2f(CX, CY - 110.0f), 620.0f, 240.0f, Light, 0.10f * Phase(T, 0.2f, 0.8f));

	float A = In(0.3f, 0.5f);
	P.Text(FinishKicker, Font_Kicker, CX, CY - 232.0f + 10.0f * (1.0f - A), WithAlpha(Lt, A), 0.5f);

	// The time counts up to the result.
	A = In(0.5f, 0.6f);
	P.Text(FormatTime(FinalTime * In(0.5f, 1.0f)), Font_Hero, CX, CY - 96.0f, White(A), 0.5f);

	A = In(0.8f, 0.6f);
	const FVector2f Mid(CX, CY - 56.0f);
	P.FadeLine(Mid, 300.0f * A, 1.0f, White(0.7f * A));
	P.Glow(Mid, 16.0f, Light, 0.9f * A);
	P.Spark(Mid, 6.0f, White(A), HudTime * 0.35f);

	// Motes and deaths.
	A = In(1.1f, 0.5f);
	{
		const FString Number = FString::FromInt(FMath::RoundToInt(FinalMotes * In(1.1f, 0.7f)));
		const FString Total = FString::Printf(TEXT(" / %d"), FinalTotal);
		const float W1 = P.Measure(Number, Font_Stat);
		const float W2 = P.Measure(Total, Font_StatSmall);
		const float X = CX - 170.0f - 0.5f * (W1 + W2);
		P.Text(Number, Font_Stat, X, CY + 6.0f, White(A));
		P.Text(Total, Font_StatSmall, X + W1, CY + 6.0f, White(0.55f * A));
		P.Text(TEXT("MOTES"), Font_Label, CX - 170.0f, CY + 32.0f, White(0.5f * A), 0.5f);
	}
	A = In(1.25f, 0.5f);
	P.Text(FString::FromInt(FMath::RoundToInt(FinalDeaths * In(1.25f, 0.7f))), Font_Stat, CX + 170.0f, CY + 6.0f, White(A), 0.5f);
	P.Text(FinalDeaths == 1 ? TEXT("DEATH") : TEXT("DEATHS"), Font_Label, CX + 170.0f, CY + 32.0f, White(0.5f * A), 0.5f);
	P.Line(FVector2f(CX, CY - 26.0f), FVector2f(CX, CY + 34.0f), 1.0f, White(0.0f), White(0.22f * In(1.2f, 0.5f)));

	// One dot per mote in the level, lighting up one by one.
	if (FinalTotal > 0)
	{
		const float Pitch = FMath::Min(15.0f, 560.0f / FinalTotal);
		const float X0 = CX - 0.5f * Pitch * (FinalTotal - 1);
		for (int32 i = 0; i < FinalTotal; ++i)
		{
			const float Ai = In(1.4f + i * (0.7f / FinalTotal), 0.3f);
			const FVector2f At(X0 + i * Pitch, CY + 80.0f);
			if (i < FinalMotes)
			{
				P.Glow(At, 8.0f, Light, 0.6f * Ai);
				P.Disc(At, 2.0f, White(Ai));
			}
			else
			{
				P.Ring(At, 2.0f, 1.0f, White(0.3f * Ai));
			}
		}
	}

	// Three goals; the rating is how many were met.
	const int32 ParWhole = FMath::RoundToInt(ParSeconds);
	const FString GoalText[3] = {
		TEXT("EVERY MOTE"),
		FString::Printf(TEXT("UNDER %d:%02d"), ParWhole / 60, ParWhole % 60),
		GoalMaxDeaths == 0 ? FString(TEXT("NO DEATHS")) : FString::Printf(TEXT("%d DEATHS OR FEWER"), GoalMaxDeaths),
	};
	const bool bGoal[3] = { FinalTotal > 0 && FinalMotes >= FinalTotal, FinalTime < ParSeconds, FinalDeaths <= GoalMaxDeaths };
	const int32 Met = (bGoal[0] ? 1 : 0) + (bGoal[1] ? 1 : 0) + (bGoal[2] ? 1 : 0);

	A = In(2.0f, 0.6f);
	P.Glow(FVector2f(CX, CY + 150.0f), 260.0f, 60.0f, Light, 0.16f * A);
	P.Text(Ratings[Met], Font_Rating, CX, CY + 160.0f, WithAlpha(Lt, A), 0.5f, 14.0f * (1.0f - A));
	{
		const float Gap = 44.0f;
		float Widths[3];
		float Total = 2.0f * Gap;
		for (int32 i = 0; i < 3; ++i)
		{
			Widths[i] = 20.0f + P.Measure(GoalText[i], Font_Goal);
			Total += Widths[i];
		}
		float X = CX - 0.5f * Total;
		const float Y = CY + 204.0f;
		for (int32 i = 0; i < 3; ++i)
		{
			const float Ai = In(2.3f + i * 0.15f, 0.4f);
			const FVector2f Pip(X + 5.0f, Y - 0.5f * CapHeight(8.0f));
			if (bGoal[i])
			{
				P.Glow(Pip, 14.0f, Light, 0.8f * Ai);
				P.Diamond(Pip, 4.5f, White(Ai), true);
			}
			else
			{
				P.Diamond(Pip, 4.0f, White(0.4f * Ai), false);
			}
			P.Text(GoalText[i], Font_Goal, X + 20.0f, Y, White((bGoal[i] ? 0.92f : 0.4f) * Ai));
			X += Widths[i] + Gap;
		}
	}

	// What now.
	A = In(2.9f, 0.5f) * (0.78f + 0.22f * FMath::Sin(HudTime * 2.4f));
	{
		static const TCHAR* const Items[2][2] = { { TEXT("SPACE"), TEXT("NEXT LEVEL") }, { TEXT("R"), TEXT("RUN AGAIN") } };
		const float Gap = 56.0f;
		float Widths[2];
		for (int32 i = 0; i < 2; ++i)
		{
			Widths[i] = KeyWidth(P, Items[i][0], false) + 12.0f + P.Measure(Items[i][1], Font_Prompt);
		}
		float X = CX - 0.5f * (Widths[0] + Widths[1] + Gap);
		const float Y = CY + 290.0f;
		for (int32 i = 0; i < 2; ++i)
		{
			Key(P, Items[i][0], X, Y, false, A);
			P.Text(Items[i][1], Font_Prompt, X + KeyWidth(P, Items[i][0], false) + 12.0f, Y + 0.5f * CapHeight(9.0f), White(0.7f * A));
			X += Widths[i] + Gap;
		}
	}
}
