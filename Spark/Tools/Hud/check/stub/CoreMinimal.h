#pragma once
// Minimal stand-ins for the engine types SSparkHud uses: enough for a syntax and type check, nothing more.
#include <cmath>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>
typedef int32_t int32; typedef uint32_t uint32; typedef uint8_t uint8; typedef uint16_t uint16;
typedef char16_t TCHAR; typedef char ANSICHAR;
#define TEXT(x) u##x
#define MoveTemp(x) std::move(x)
#define PI (3.1415926535897932f)
#define UE_ARRAY_COUNT(a) (int32)(sizeof(a) / sizeof(a[0]))
#define SPARK_API
struct FMath {
	template<class T> static T Clamp(const T X, const T Lo, const T Hi) { return X < Lo ? Lo : X > Hi ? Hi : X; }
	template<class T> static T Max(const T A, const T B) { return A > B ? A : B; }
	template<class T> static T Min(const T A, const T B) { return A < B ? A : B; }
	template<class T> static T Abs(const T A) { return A < 0 ? -A : A; }
	template<class T> static T Square(const T A) { return A * A; }
	static float Sin(float X) { return std::sin(X); } static float Cos(float X) { return std::cos(X); } static float Exp(float X) { return std::exp(X); }
	template<class T, class U> static T Lerp(const T& A, const T& B, const U& Alpha) { return (T)(A + Alpha * (B - A)); }
	static int32 FloorToInt(float X) { return (int32)std::floor(X); } static int32 RoundToInt(float X) { return (int32)std::round(X); }
	static float RoundToFloat(float X) { return std::round(X); }
	static float Frac(float X) { return X - std::floor(X); } static float Fmod(float X, float Y) { return std::fmod(X, Y); }
	template<class T> static T Min3(const T A, const T B, const T C) { return Min(Min(A, B), C); }
	static bool IsNearlyEqual(float A, float B) { return std::fabs(A - B) < 1e-6f; }
};
struct FCString { static int32 Strlen(const TCHAR* S) { int32 N = 0; while (S[N]) ++N; return N; } static int32 Stricmp(const TCHAR* A, const TCHAR* B) { return std::u16string(A) == std::u16string(B) ? 0 : 1; } };
struct FChar { static TCHAR ToLower(TCHAR C) { return (C >= u'A' && C <= u'Z') ? (TCHAR)(C + 32) : C; } };
typedef uint64_t uint64; inline uint64 GFrameCounter = 0;
template<class T> struct TArray;
struct FString {
	std::u16string S;
	FString() {}
	FString(const TCHAR* In) : S(In ? In : u"") {}
	// %d (with flags and width) and %s, which is all these widgets use.
	static void PrintfArg(std::u16string& Out, const std::string& Spec, int V) { char Buf[64]; std::snprintf(Buf, sizeof(Buf), Spec.c_str(), V); for (const char* C = Buf; *C; ++C) Out.push_back((TCHAR)*C); }
	static void PrintfArg(std::u16string& Out, const std::string&, const TCHAR* V) { Out += V ? V : u""; }
	static void PrintfStep(std::u16string& Out, const TCHAR*& Fmt) { while (*Fmt) Out.push_back(*Fmt++); }
	template<class T, class... A> static void PrintfStep(std::u16string& Out, const TCHAR*& Fmt, T First, A... Rest) {
		while (*Fmt && *Fmt != u'%') Out.push_back(*Fmt++);
		if (!*Fmt) return;
		std::string Spec; do { Spec.push_back((char)*Fmt); } while (*Fmt && !std::isalpha((unsigned char)*Fmt++));
		PrintfArg(Out, Spec, First); PrintfStep(Out, Fmt, Rest...); }
	template<int N, class... A> static FString Printf(const TCHAR (&Fmt)[N], A... Args) { FString R; const TCHAR* At = Fmt; PrintfStep(R.S, At, Args...); return R; }
	static FString FromInt(int32 V) { FString R; for (char Ch : std::to_string(V)) R.S.push_back((TCHAR)Ch); return R; }
	static FString Chr(TCHAR C) { FString R; R.S.push_back(C); return R; }
	int32 Len() const { return (int32)S.size(); }
	bool IsEmpty() const { return S.empty(); }
	TCHAR operator[](int32 I) const { return S[I]; }
	bool operator==(const FString& O) const { return S == O.S; } bool operator!=(const FString& O) const { return S != O.S; }
	bool operator==(const TCHAR* O) const { return S == O; } bool operator!=(const TCHAR* O) const { return S != O; }
	const TCHAR* operator*() const { return S.c_str(); }
	void AppendChar(TCHAR C) { S.push_back(C); }
	FString operator+(const FString& O) const { FString R; R.S = S + O.S; return R; }
	FString operator+(const TCHAR* O) const { FString R; R.S = S + O; return R; }
	int32 ParseIntoArray(TArray<FString>& Out, const TCHAR* Delim, bool bCull) const;
};
template<class T> struct TArray {
	std::vector<T> V;
	int32 Num() const { return (int32)V.size(); }
	template<class U> int32 Add(const U& X) { V.push_back(T(X)); return Num() - 1; }
	void Reset() { V.clear(); } void RemoveAt(int32 I) { V.erase(V.begin() + I); }
	template<class U> bool Contains(const U& X) const { for (const T& E : V) if (E == X) return true; return false; }
	T& operator[](int32 I) { return V.at(I); } const T& operator[](int32 I) const { return V.at(I); }
	bool IsValidIndex(int32 I) const { return I >= 0 && I < Num(); }
	auto begin() { return V.begin(); } auto end() { return V.end(); } auto begin() const { return V.begin(); } auto end() const { return V.end(); }
};
inline int32 FString::ParseIntoArray(TArray<FString>& Out, const TCHAR*, bool) const { FString W; for (TCHAR C : S) { if (C == u' ') { if (!W.IsEmpty()) Out.Add(W); W = FString(); } else W.AppendChar(C); } if (!W.IsEmpty()) Out.Add(W); return Out.Num(); }
template<class T> struct TConstArrayView { const T* P = nullptr; int32 N = 0; int32 Num() const { return N; } const T& operator[](int32 I) const { return P[I]; } const T* begin() const { return P; } const T* end() const { return P + N; } };
struct FName { std::string N; FName() {} FName(const char* In) : N(In) {} bool operator==(const FName& O) const { return N == O.N; } };
template<class K, class V> struct TMap {
	std::map<K, V> M;
	V* Find(const K& Key) { auto It = M.find(Key); return It == M.end() ? nullptr : &It->second; }
	V& Add(const K& Key, V&& Value) { return M[Key] = std::move(Value); }
	void Reset() { M.clear(); }
};
struct FColor { uint8 R, G, B, A; FColor() : R(0), G(0), B(0), A(255) {} FColor(uint8 r, uint8 g, uint8 b, uint8 a = 255) : R(r), G(g), B(b), A(a) {} };
struct FLinearColor {
	float R = 0, G = 0, B = 0, A = 1;
	FLinearColor() {}
	constexpr FLinearColor(float r, float g, float b, float a = 1.0f) : R(r), G(g), B(b), A(a) {}
	FLinearColor(const FColor& C) { const auto Lin = [](uint8 V) { const float F = V / 255.0f; return F <= 0.04045f ? F / 12.92f : std::pow((F + 0.055f) / 1.055f, 2.4f); }; R = Lin(C.R); G = Lin(C.G); B = Lin(C.B); A = C.A / 255.0f; }
	FLinearColor operator+(const FLinearColor& O) const { return FLinearColor(R + O.R, G + O.G, B + O.B, A + O.A); }
	FLinearColor operator-(const FLinearColor& O) const { return FLinearColor(R - O.R, G - O.G, B - O.B, A - O.A); }
	FLinearColor operator*(float S) const { return FLinearColor(R * S, G * S, B * S, A * S); }
	FLinearColor GetClamped() const { const auto Cl = [](float V) { return V < 0 ? 0.0f : V > 1 ? 1.0f : V; }; return FLinearColor(Cl(R), Cl(G), Cl(B), Cl(A)); }
	FColor ToFColorSRGB() const { const auto Enc = [](float V) { const float F = V <= 0.0031308f ? V * 12.92f : 1.055f * std::pow(V, 1.0f / 2.4f) - 0.055f; return (uint8)std::lround(F * 255.0f); }; return FColor(Enc(R), Enc(G), Enc(B), (uint8)std::lround(A * 255.0f)); }
	static const FLinearColor White, Black, Transparent;
};
inline const FLinearColor FLinearColor::White(1, 1, 1), FLinearColor::Black(0, 0, 0), FLinearColor::Transparent(0, 0, 0, 0);
struct FVector2f {
	float X = 0, Y = 0;
	FVector2f() {} FVector2f(float x, float y) : X(x), Y(y) {}
	template<class T> explicit FVector2f(const T& O) : X((float)O.X), Y((float)O.Y) {}
	FVector2f operator+(const FVector2f& O) const { return FVector2f(X + O.X, Y + O.Y); } FVector2f operator-(const FVector2f& O) const { return FVector2f(X - O.X, Y - O.Y); }
	FVector2f operator*(const FVector2f& O) const { return FVector2f(X * O.X, Y * O.Y); } FVector2f operator*(float S) const { return FVector2f(X * S, Y * S); }
	FVector2f operator/(float S) const { return FVector2f(X / S, Y / S); } FVector2f operator-() const { return FVector2f(-X, -Y); }
	FVector2f& operator+=(const FVector2f& O) { X += O.X; Y += O.Y; return *this; } FVector2f& operator/=(float S) { X /= S; Y /= S; return *this; }
	float Size() const { return std::sqrt(X * X + Y * Y); }
	static float DotProduct(const FVector2f& A, const FVector2f& B) { return A.X * B.X + A.Y * B.Y; }
	static const FVector2f ZeroVector;
};
inline const FVector2f FVector2f::ZeroVector;
struct FVector2D { double X = 0, Y = 0; FVector2D() {} FVector2D(double x, double y) : X(x), Y(y) {} };
struct FVector4 { float X = 0; FVector4(float InX, float, float, float) : X(InX) {} };
struct FVector { static const FVector ZeroVector; }; inline const FVector FVector::ZeroVector;
#define DECLARE_MULTICAST_DELEGATE_ThreeParams(Name, ...) struct Name { template<class... T> void Broadcast(T...) {} }
#define DECLARE_MULTICAST_DELEGATE_TwoParams(Name, ...) struct Name { template<class... T> void Broadcast(T...) {} }
#define DECLARE_MULTICAST_DELEGATE_OneParam(Name, ...) struct Name { template<class... T> void Broadcast(T...) {} }
template<class T> struct TSharedRef { T* P = nullptr; T* operator->() const { return P; } T& operator*() const { return *P; } };
template<class T> struct TSharedPtr { T* P = nullptr; TSharedPtr() {} TSharedPtr(const TSharedRef<T>& R) : P(R.P) {} bool IsValid() const { return P != nullptr; } TSharedRef<T> ToSharedRef() const { return TSharedRef<T>{ P }; } };
inline bool GStubTour = false;
struct FParse { static bool Param(const TCHAR*, const TCHAR*) { return GStubTour; } };
struct FCommandLine { static const TCHAR* Get() { return u""; } };
struct FApp { static double GetDeltaTime() { return 0.016; } };
// Slate
struct FSlateFontInfo { float Size = 0; int Face = 1; };
struct FShapedGlyphSequence { float W = 0; float H = 0; float B = 0; TCHAR Ch = 0; float Size = 0; int Face = 1; float Scale = 1; float GetMeasuredWidth() const { return W; } float GetMaxTextHeight() const { return H; } float GetTextBaseline() const { return B; } };
typedef TSharedPtr<const FShapedGlyphSequence> FShapedGlyphSequencePtr; typedef TSharedRef<const FShapedGlyphSequence> FShapedGlyphSequenceRef;
enum class ESlateBrushRoundingType { FixedRadius };
struct FSlateBrushOutlineSettings { FVector4 CornerRadii{ 0, 0, 0, 0 }; ESlateBrushRoundingType RoundingType; FLinearColor Color; float Width; bool bUseBrushTransparency; };
struct FSlateBrush { FSlateBrushOutlineSettings OutlineSettings; };
struct FSlateRoundedBoxBrush : FSlateBrush { FSlateRoundedBoxBrush(const FLinearColor&, float) {} };
struct FSlateRenderTransform {}; struct FSlateLayoutTransform { FVector2f Pos; FSlateLayoutTransform(const FVector2f& In) : Pos(In) {} }; struct FPaintGeometry { FVector2f Pos, Size; };
struct FGeometry { FVector2f AbsoluteToLocal(const FVector2f& V) const { return V; } float Scale = 1; FVector2f Size{ 1920, 1080 }; FVector2f GetLocalSize() const { return Size; } FSlateRenderTransform GetAccumulatedRenderTransform() const { return {}; } FPaintGeometry ToPaintGeometry(const FVector2f& InSize, const FSlateLayoutTransform& Layout) const { return FPaintGeometry{ Layout.Pos, InSize }; } };
struct FSlateClippingZone { FSlateClippingZone(const FGeometry&) {} };
struct FSlateWindowElementList { void PushClip(const FSlateClippingZone&) {} void PopClip() {} };
struct FSlateShaderResourceProxy { FVector2f StartUV, SizeUV; };
struct FSlateResourceHandle { const FSlateShaderResourceProxy* GetResourceProxy() const { return nullptr; } };
namespace TextBiDi { enum class ETextDirection { LeftToRight }; } enum class ETextShapingMethod { Auto };
#include "RobotoAdvance.h"
// One character, with Roboto's real advance, so the layout comes out as in the engine.
struct FSlateFontCache { FShapedGlyphSequenceRef ShapeUnidirectionalText(const FString& Text, const FSlateFontInfo& F, float Sc, TextBiDi::ETextDirection, ETextShapingMethod) {
	const TCHAR Ch = Text.Len() > 0 ? Text[0] : u' '; const float Px = F.Size * 96.0f / 72.0f * Sc; const float Em = (Ch >= 32 && Ch < 128) ? GRobotoAdvance[F.Face][Ch - 32] : 0.6f;
	return FShapedGlyphSequenceRef{ new FShapedGlyphSequence{ Em * Px, 1.2f * Px, -0.25f * Px, Ch, F.Size, F.Face, Sc } }; } };
struct FSlateRenderer { TSharedRef<FSlateFontCache> GetFontCache() { static FSlateFontCache C; return TSharedRef<FSlateFontCache>{ &C }; } FSlateResourceHandle GetResourceHandle(const FSlateBrush&) { return {}; } };
struct FSlateApplication { static bool IsInitialized() { return true; } static FSlateApplication& Get() { static FSlateApplication A; return A; } FSlateRenderer* GetRenderer() { static FSlateRenderer R; return &R; } };
struct FCoreStyleSet { const FSlateBrush* GetBrush(const char*) const { return nullptr; } };
struct FCoreStyle { static const FCoreStyleSet& Get() { static FCoreStyleSet S; return S; } static FSlateFontInfo GetDefaultFontStyle(const ANSICHAR* Face, float Size) { const std::string Name(Face); return FSlateFontInfo{ Size, Name == "Light" ? 0 : Name == "Medium" ? 2 : Name == "Bold" ? 3 : 1 }; } };
typedef uint16 SlateIndex; enum class ESlateVertexRounding { Disabled, Enabled }; enum class ESlateDrawEffect { None };
struct FSlateVertex { FVector2f Pos; FColor Col; template<ESlateVertexRounding R> static FSlateVertex Make(const FSlateRenderTransform&, const FVector2f& InPos, const FVector2f&, const FColor& InColor) { FSlateVertex V; V.Pos = InPos; V.Col = InColor; return V; } };
// The draw calls can be recorded (as JavaScript, for check/replay.html) by pointing GStubRecord at a string.
inline std::string* GStubRecord = nullptr;
inline void StubColor(std::string& Out, const FLinearColor& In) { const FColor C = In.GetClamped().ToFColorSRGB(); char Buf[64]; std::snprintf(Buf, sizeof(Buf), "[%d,%d,%d,%.4f]", C.R, C.G, C.B, In.A < 0 ? 0.0f : In.A > 1 ? 1.0f : In.A); Out += Buf; }
struct FSlateDrawElement {
	static void MakeBox(FSlateWindowElementList&, int32, const FPaintGeometry& G, const FSlateBrush* Brush, ESlateDrawEffect, const FLinearColor& Tint) {
		if (!GStubRecord) return; char Buf[160]; std::snprintf(Buf, sizeof(Buf), "{k:'b',x:%.3f,y:%.3f,w:%.3f,h:%.3f,r:%.3f,lw:%.3f,f:", G.Pos.X, G.Pos.Y, G.Size.X, G.Size.Y, Brush->OutlineSettings.CornerRadii.X, Brush->OutlineSettings.Width);
		*GStubRecord += Buf; StubColor(*GStubRecord, Tint); *GStubRecord += ",l:"; StubColor(*GStubRecord, Brush->OutlineSettings.Color); *GStubRecord += "},\n"; }
	static void MakeShapedText(FSlateWindowElementList&, int32, const FPaintGeometry& G, FShapedGlyphSequenceRef Seq, ESlateDrawEffect, const FLinearColor& Tint, const FLinearColor&) {
		if (!GStubRecord) return; char Buf[160]; std::snprintf(Buf, sizeof(Buf), "{k:'t',x:%.3f,b:%.3f,c:%d,s:%.2f,a:%d,f:", G.Pos.X, G.Pos.Y + (Seq->H + Seq->B) / Seq->Scale, (int)Seq->Ch, Seq->Size, Seq->Face);
		*GStubRecord += Buf; StubColor(*GStubRecord, Tint); *GStubRecord += "},\n"; }
	static void MakeCustomVerts(FSlateWindowElementList&, int32, const FSlateResourceHandle&, const TArray<FSlateVertex>& Verts, const TArray<SlateIndex>& Indices, void*, int32, int32) {
		if (!GStubRecord) return; std::string& Out = *GStubRecord; char Buf[96]; Out += "{k:'v',v:[";
		for (const FSlateVertex& V : Verts) { std::snprintf(Buf, sizeof(Buf), "%.2f,%.2f,%d,%d,%d,%d,", V.Pos.X, V.Pos.Y, V.Col.R, V.Col.G, V.Col.B, V.Col.A); Out += Buf; }
		Out += "],i:["; for (const SlateIndex I : Indices) { std::snprintf(Buf, sizeof(Buf), "%d,", (int)I); Out += Buf; } Out += "]},\n"; }
};
struct EVisibility { static const EVisibility HitTestInvisible; }; inline const EVisibility EVisibility::HitTestInvisible;
enum class EInvalidateWidgetReason { Paint };
struct FPaintArgs {}; struct FSlateRect {}; struct FWidgetStyle {};
struct FKey { int Id = 0; bool operator==(const FKey& O) const { return Id == O.Id; } bool operator!=(const FKey& O) const { return Id != O.Id; } bool IsGamepadKey() const { return Id >= 100; } bool IsModifierKey() const { return false; } };
struct EKeys { static const FKey Up, Down, Left, Right, W, A, S, D, Q, E, Enter, SpaceBar, Escape, BackSpace, Tab, PageUp, PageDown, Gamepad_DPad_Up, Gamepad_DPad_Down, Gamepad_DPad_Left, Gamepad_DPad_Right,
	Gamepad_LeftStick_Up, Gamepad_LeftStick_Down, Gamepad_LeftStick_Left, Gamepad_LeftStick_Right, Gamepad_FaceButton_Bottom, Gamepad_FaceButton_Right, Gamepad_LeftShoulder, Gamepad_RightShoulder, Gamepad_Special_Right, Gamepad_LeftX, Gamepad_LeftY, LeftMouseButton, RightMouseButton; };
struct FKeyEvent { FKey K; bool bRep = false; FKey GetKey() const { return K; } bool IsRepeat() const { return bRep; } bool IsAltDown() const { return false; } };
struct FAnalogInputEvent : FKeyEvent { float V = 0; float GetAnalogValue() const { return V; } };
struct FPointerEvent { FVector2f Pos; FKey B; float Wheel = 0; FVector2f GetScreenSpacePosition() const { return Pos; } FKey GetEffectingButton() const { return B; } float GetWheelDelta() const { return Wheel; } };
struct SWidget;
struct FReply { static FReply Handled() { return {}; } static FReply Unhandled() { return {}; } template<class T> FReply& CaptureMouse(TSharedRef<T>) { return *this; } FReply& ReleaseMouseCapture() { return *this; } };
namespace EMouseCursor { enum Type { None, Default }; }
struct FCursorReply { static FCursorReply Cursor(EMouseCursor::Type) { return {}; } };
template<class T> TSharedRef<T> SharedThis(T* P) { return TSharedRef<T>{ P }; }
struct SLeafWidget {
	virtual ~SLeafWidget() {}
	virtual bool SupportsKeyboardFocus() const { return false; }
	virtual FReply OnKeyDown(const FGeometry&, const FKeyEvent&) { return {}; }
	virtual FReply OnAnalogValueChanged(const FGeometry&, const FAnalogInputEvent&) { return {}; }
	virtual FReply OnMouseMove(const FGeometry&, const FPointerEvent&) { return {}; }
	virtual FReply OnMouseButtonDown(const FGeometry&, const FPointerEvent&) { return {}; }
	virtual FReply OnMouseButtonDoubleClick(const FGeometry&, const FPointerEvent&) { return {}; }
	virtual FReply OnMouseButtonUp(const FGeometry&, const FPointerEvent&) { return {}; }
	virtual FReply OnMouseWheel(const FGeometry&, const FPointerEvent&) { return {}; }
	virtual FCursorReply OnCursorQuery(const FGeometry&, const FPointerEvent&) const { return {}; }
	virtual void Tick(const FGeometry&, const double, const float) {}
	virtual int32 OnPaint(const FPaintArgs&, const FGeometry&, const FSlateRect&, FSlateWindowElementList&, int32, const FWidgetStyle&, bool) const = 0;
	virtual FVector2D ComputeDesiredSize(float) const = 0;
	void SetVisibility(const EVisibility&) {} void Invalidate(EInvalidateWidgetReason) {}
};
#define SLATE_BEGIN_ARGS(T) struct FArguments { FArguments()
#define SLATE_END_ARGS() };
