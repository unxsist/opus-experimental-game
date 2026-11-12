#pragma once

// The painter every SPARK screen draws with: thin lines, soft glows and tracked text, straight into Slate.
// Used by the HUD (SSparkHud) and by the menu, workbench and story screens.

#include "CoreMinimal.h"
#include "Fonts/FontCache.h"
#include "Framework/Application/SlateApplication.h"
#include "Rendering/DrawElements.h"
#include "Rendering/RenderingCommon.h"
#include "Rendering/SlateRenderer.h"
#include "Styling/CoreStyle.h"
#include "Textures/SlateShaderResource.h"
#include "SSparkHud.h"

namespace SparkHud
{
	// ---------------------------------------------------------------------------------------------

	inline FLinearColor Srgb(uint32 Rgb, float Alpha = 1.0f)
	{
		FLinearColor Color(FColor((Rgb >> 16) & 0xFF, (Rgb >> 8) & 0xFF, Rgb & 0xFF));
		Color.A = Alpha;
		return Color;
	}

	inline FLinearColor White(float Alpha) { return FLinearColor(1.0f, 1.0f, 1.0f, Alpha); }
	inline FLinearColor Black(float Alpha) { return FLinearColor(0.0f, 0.0f, 0.0f, Alpha); }

	inline FLinearColor WithAlpha(FLinearColor Color, float Alpha)
	{
		Color.A = Alpha;
		return Color;
	}

	inline FLinearColor Mix(const FLinearColor& A, const FLinearColor& B, float T) { return A + (B - A) * T; }

	inline FLinearColor LightColor(ESparkPolarity Polarity) { return Polarity == ESparkPolarity::Cyan ? Srgb(0x2CC6FF) : Srgb(0xFF8A2A); }

	inline float Phase(float Time, float Start, float Duration) { return FMath::Clamp((Time - Start) / Duration, 0.0f, 1.0f); }
	inline float EaseOut(float T) { T = 1.0f - T; return 1.0f - T * T * T; }
	inline float Smooth(float T) { return T * T * (3.0f - 2.0f * T); }

	/** Roboto cap height for a Slate font size (points at 96 dpi). */
	inline float CapHeight(float Size) { return Size * (96.0f / 72.0f) * 0.711f; }

	/** "1:23.4" */
	inline FString FormatTime(float Seconds)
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

		/** A slanted cell (leaning by Slant at the top), or the part of it from From to To of its width. */
		void Cell(const FVector2f& C, float HalfWidth, float HalfHeight, float Slant, const FLinearColor& Color, float From = 0.0f, float To = 1.0f)
		{
			if (Color.A <= 0.002f || To - From <= 0.001f)
			{
				return;
			}
			const float X0 = FMath::Lerp(-HalfWidth, HalfWidth, From);
			const float X1 = FMath::Lerp(-HalfWidth, HalfWidth, To);
			if (bSafe)
			{
				Box(C + FVector2f(X0, -HalfHeight), FVector2f(X1 - X0, 2.0f * HalfHeight), Color, 0.0f);
				return;
			}
			const FVector2f Points[4] = { C + FVector2f(X0 + Slant, -HalfHeight), C + FVector2f(X1 + Slant, -HalfHeight), C + FVector2f(X1 - Slant, HalfHeight), C + FVector2f(X0 - Slant, HalfHeight) };
			const FLinearColor Colors[4] = { Color, Color, Color, Color };
			Poly(Points, Colors, 4);
		}

		void CellOutline(const FVector2f& C, float HalfWidth, float HalfHeight, float Slant, const FLinearColor& Color, float Thickness = 1.0f)
		{
			const FVector2f Points[4] = { C + FVector2f(-HalfWidth + Slant, -HalfHeight), C + FVector2f(HalfWidth + Slant, -HalfHeight), C + FVector2f(HalfWidth - Slant, HalfHeight), C + FVector2f(-HalfWidth - Slant, HalfHeight) };
			for (int32 i = 0; i < 4; ++i)
			{
				Line(Points[i], Points[(i + 1) % 4], Thickness, Color, Color);
			}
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
	inline float KeyWidth(FPainter& P, const FString& Label, bool bRound)
	{
		return bRound ? 24.0f : FMath::Max(26.0f, P.Measure(Label, Font_Key) + 18.0f);
	}

	inline void Key(FPainter& P, const FString& Label, float X, float CenterY, bool bRound, float Alpha)
	{
		const float Width = KeyWidth(P, Label, bRound);
		P.Box(FVector2f(X, CenterY - 12.0f), FVector2f(Width, 24.0f), Srgb(0x080C12, 0.4f * Alpha), bRound ? 12.0f : 5.0f, White(0.5f * Alpha), 1.0f);
		P.Text(Label, Font_Key, X + 0.5f * Width, CenterY + 0.5f * CapHeight(10.0f), White(0.92f * Alpha), 0.5f);
	}

	/** A small key badge on a weapon or skill slot, centered on CenterX. */
	inline void Badge(FPainter& P, const FString& Label, float CenterX, float CenterY, bool bRound, float Alpha)
	{
		const float Width = FMath::Max(16.0f, P.Measure(Label, Font_Tiny) + 9.0f);
		P.Box(FVector2f(CenterX - 0.5f * Width, CenterY - 8.0f), FVector2f(Width, 16.0f), Srgb(0x080C12, 0.55f * Alpha), bRound ? 8.0f : 4.0f, White(0.42f * Alpha), 1.0f);
		P.Text(Label, Font_Tiny, CenterX, CenterY + 0.5f * CapHeight(7.5f), White(0.9f * Alpha), 0.5f);
	}

	/** The weapons, drawn from lines: a bolt (pulse), a fan of three (scatter), a needle with a guard (lance). */
	inline void WeaponGlyph(FPainter& P, int32 Weapon, const FVector2f& C, float Size, const FLinearColor& Color)
	{
		const float Thickness = Size > 1.5f ? 2.0f : 1.5f;
		const FLinearColor Tail = WithAlpha(Color, 0.25f * Color.A);
		const FVector2f Back = C + FVector2f(-9.0f, 0.0f) * Size;
		if (Weapon == 0)
		{
			P.Line(Back, C + FVector2f(2.0f, 0.0f) * Size, Thickness, Tail, Color);
			P.Disc(C + FVector2f(6.0f, 0.0f) * Size, 2.5f * Size, Color);
		}
		else if (Weapon == 1)
		{
			for (int32 d = -1; d <= 1; ++d)
			{
				const FVector2f End = C + FVector2f(d == 0 ? 8.0f : 7.0f, 6.5f * d) * Size;
				P.Line(Back, End, Thickness, Tail, Color);
				P.Disc(End, 1.5f * Size, Color);
			}
		}
		else
		{
			P.Line(C + FVector2f(-11.0f, 0.0f) * Size, C + FVector2f(6.0f, 0.0f) * Size, Thickness, Tail, Color);
			P.Diamond(C + FVector2f(8.0f, 0.0f) * Size, 3.2f * Size, Color, true);
			P.Line(C + FVector2f(-4.0f, -4.0f) * Size, C + FVector2f(-4.0f, 4.0f) * Size, Thickness, Color, Color);
		}
	}

	/** The skills: a shockwave (nova), a clock (overdrive), three darts (swarm). */
	inline void SkillGlyph(FPainter& P, int32 Skill, const FVector2f& C, const FLinearColor& Color)
	{
		if (Skill == 0)
		{
			P.Disc(C, 2.4f, Color);
			P.Ring(C, 6.5f, 1.5f, Color);
			P.Ring(C, 11.0f, 1.0f, WithAlpha(Color, 0.55f * Color.A));
		}
		else if (Skill == 1)
		{
			P.Ring(C, 10.0f, 1.5f, Color);
			P.Line(C, C + FVector2f(0.0f, -6.0f), 1.5f, Color, Color);
			P.Line(C, C + FVector2f(4.5f, 2.5f), 1.5f, Color, Color);
			P.Disc(C, 1.4f, Color);
		}
		else
		{
			P.Spark(C + FVector2f(0.0f, -6.0f), 5.5f, Color);
			P.Spark(C + FVector2f(-7.0f, 5.0f), 5.5f, Color);
			P.Spark(C + FVector2f(7.0f, 5.0f), 5.5f, Color);
		}
	}
}
