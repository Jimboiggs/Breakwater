#include "BWSetup.h"
#include "Engine/Texture2D.h"
#include "Engine/TextureCube.h"
#include "MaterialDomain.h"
#include "MaterialEditingLibrary.h"
#include "MaterialShared.h"
#include "Materials/Material.h"
#include "Materials/MaterialExpressionCameraVectorWS.h"
#include "Materials/MaterialExpressionComponentMask.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionDepthFade.h"
#include "Materials/MaterialExpressionMultiply.h"
#include "Materials/MaterialExpressionPerInstanceRandom.h"
#include "Materials/MaterialExpressionPixelDepth.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionTextureCoordinate.h"
#include "Materials/MaterialExpressionTextureSampleParameter2D.h"
#include "Materials/MaterialExpressionTextureSampleParameterCube.h"
#include "Materials/MaterialExpressionTime.h"
#include "Materials/MaterialExpressionTransform.h"
#include "Materials/MaterialExpressionTruncateLWC.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionVertexColor.h"
#include "Materials/MaterialExpressionVertexNormalWS.h"
#include "Materials/MaterialExpressionWorldPosition.h"
#include "Materials/MaterialInstanceConstant.h"
#include "RHIShaderPlatform.h"
#include "ShaderCompiler.h"

namespace
{
	/** An output of a material node. */
	struct FPin
	{
		UMaterialExpression* Node = nullptr;
		int32 Output = 0;
	};

	struct FInput
	{
		const TCHAR* Name;
		FPin Pin;
	};

	/** Just enough of a graph editor to write materials as code. */
	class FGraph
	{
	public:
		UMaterial* M;
		int32 Count = 0;

		explicit FGraph(UMaterial* InMaterial) : M(InMaterial) {}

		template <typename T> T* Node()
		{
			++Count;
			return CastChecked<T>(UMaterialEditingLibrary::CreateMaterialExpression(M, T::StaticClass(), -350 - 260 * (Count % 6), 130 * (Count / 2)));
		}

		FPin Uv(float Tile = 1.f) { auto* N = Node<UMaterialExpressionTextureCoordinate>(); N->UTiling = N->VTiling = Tile; return { N }; }
		FPin Colours(int32 Output = 0) { return { Node<UMaterialExpressionVertexColor>(), Output }; }
		FPin Up() { return { Node<UMaterialExpressionVertexNormalWS>() }; }
		FPin Seconds() { return { Node<UMaterialExpressionTime>() }; }
		FPin ToCamera() { return { Node<UMaterialExpressionCameraVectorWS>() }; }

		FPin Position()
		{
			auto* World = Node<UMaterialExpressionWorldPosition>();
			auto* Short = Node<UMaterialExpressionTruncateLWC>();		// the yard is 60 m wide, plain floats are plenty
			Short->Input.Connect(0, World);
			return { Short };
		}

		/** Where a vertex was before the material moved it, which is what a material that moves vertices has to go by. */
		FPin PositionBefore()
		{
			auto* World = Node<UMaterialExpressionWorldPosition>();
			World->WorldPositionShaderOffset = WPT_ExcludeAllShaderOffsets;
			auto* Short = Node<UMaterialExpressionTruncateLWC>();
			Short->Input.Connect(0, World);
			return { Short };
		}

		FPin Number(const TCHAR* Name, float Value) { auto* N = Node<UMaterialExpressionScalarParameter>(); N->ParameterName = Name; N->DefaultValue = Value; return { N }; }
		FPin Colour(const TCHAR* Name, const FLinearColor& Value) { auto* N = Node<UMaterialExpressionVectorParameter>(); N->ParameterName = Name; N->DefaultValue = Value; return { N }; }
		FPin Times(FPin A, FPin B) { auto* N = Node<UMaterialExpressionMultiply>(); N->A.Connect(A.Output, A.Node); N->B.Connect(B.Output, B.Node); return { N }; }

		FPin Image(const TCHAR* Name, UTexture* Texture, FPin At, bool bClamp = false)
		{
			auto* N = Node<UMaterialExpressionTextureSampleParameter2D>();
			N->ParameterName = Name;
			N->Texture = Texture;
			N->AutoSetSampleType();
			N->SamplerSource = bClamp ? SSM_Clamp_WorldGroupSettings : SSM_Wrap_WorldGroupSettings;
			N->Coordinates.Connect(At.Output, At.Node);
			return { N };
		}

		FPin Code(const TCHAR* Label, ECustomMaterialOutputType Type, const TCHAR* Text, std::initializer_list<FInput> Inputs)
		{
			auto* N = Node<UMaterialExpressionCustom>();
			N->Description = Label;
			N->OutputType = Type;
			N->Code = Text;
			N->Inputs.Reset();
			for (const FInput& In : Inputs)
			{
				FCustomInput& Slot = N->Inputs.AddDefaulted_GetRef();
				Slot.InputName = In.Name;
				Slot.Input.Connect(In.Pin.Output, In.Pin.Node);
			}
			return { N };
		}

		FPin Rgb(FPin From) { return Mask(From, true, true, true, false); }
		FPin A(FPin From) { return Mask(From, false, false, false, true); }

		FPin Mask(FPin From, bool R, bool G, bool B, bool Alpha)
		{
			auto* N = Node<UMaterialExpressionComponentMask>();
			N->R = R; N->G = G; N->B = B; N->A = Alpha;
			N->Input.Connect(From.Output, From.Node);
			return { N };
		}

		UMaterialEditorOnlyData* Out() { return M->GetEditorOnlyData(); }
		template <typename TInput> static void Set(TInput& Input, FPin From) { Input.Connect(From.Output, From.Node); }
	};

	// The same formulas the art preview uses, so the yard looks the way it was designed.

	const TCHAR* GrungeUv = TEXT("return float2(P.x + P.z * 0.15, P.y + P.z * 0.22) / 310.0;");

	const TCHAR* RustMask = TEXT(
		"float k = VC.g * 1.25 * Rust + Gr.g * 0.9 - 0.62 + (Gr.b - 0.5) * 0.35;\n"
		"return float2(smoothstep(0.42, 0.56, k), smoothstep(0.26, 0.46, k));");

	// Dust settles on whatever faces up, so dry places use it where the harbour uses standing water.
	const TCHAR* SurfaceColour = TEXT(
		"float dirt = saturate(VC.b * smoothstep(0.2, 0.8, Gr.r) * 0.75 * Grime);\n"
		"dirt = max(dirt, smoothstep(0.55, 0.95, Up.z) * Dust * smoothstep(0.15, 0.65, Gr.g));\n"
		"float wet = smoothstep(0.6, 0.95, Up.z) * Wet;\n"
		"float3 c = BC * Tint;\n"
		"c = lerp(c, float3(0.16, 0.075, 0.032), RM.y * 0.45);\n"
		"c = lerp(c, RB, RM.x);\n"
		"c = lerp(c, Dirt, dirt);\n"
		"c *= lerp(1.0, 0.55, wet);\n"
		"float r = lerp(saturate(ORM.g * Rough), RO.g, RM.x);\n"
		"r = max(saturate(r + dirt * 0.12) * (1.0 - wet * 0.75), dirt * 0.9 * saturate(Dust * 8.0));\n"
		"return float4(c, max(r, 0.04));");

	const TCHAR* SurfaceColourClean = TEXT(
		"float dirt = saturate(VC.b * smoothstep(0.2, 0.8, Gr.r) * 0.75 * Grime);\n"
		"dirt = max(dirt, smoothstep(0.55, 0.95, Up.z) * Dust * smoothstep(0.15, 0.65, Gr.g));\n"
		"float wet = smoothstep(0.6, 0.95, Up.z) * Wet;\n"
		"float3 c = lerp(BC * Tint, Dirt, dirt) * lerp(1.0, 0.55, wet);\n"
		"float r = saturate(saturate(ORM.g * Rough) + dirt * 0.12) * (1.0 - wet * 0.75);\n"
		"r = max(r, dirt * 0.9 * saturate(Dust * 8.0));\n"
		"return float4(c, max(r, 0.04));");

	const TCHAR* GroundMask = TEXT(
		"float h = A.r * 0.72 + B.g * 0.28;\n"
		"float2 q = abs(fmod(P.xy + 60000.0, 600.0) - 300.0);\n"
		"float2 e = smoothstep(297.6, 299.0, q);\n"
		"h -= (1.0 - Damp) * 0.045;\n"
		"return float3(smoothstep(0.565, 0.615, h), smoothstep(0.40, 0.60, h), max(e.x, e.y) * Joints);");

	const TCHAR* GroundColour = TEXT(
		"float3 c = BC * Tint * lerp(float3(0.52, 0.505, 0.475), float3(0.76, 0.73, 0.68), A.g * 0.35);\n"
		"c = lerp(c, float3(0.02, 0.019, 0.017), K.z * 0.85);\n"
		"c *= lerp(float3(1.0, 1.0, 1.0), float3(0.46, 0.45, 0.44), K.y * Damp);\n"
		"c = lerp(c, float3(0.018, 0.018, 0.017), K.x * 0.6);\n"
		"float r = lerp(ORM.g * (1.0 - K.y * 0.55 * Damp), 0.03, K.x);\n"
		"return float4(c, r);");

	// Desert floor. The mesh paints red where walls shade it, green where traffic has packed it and blue where sand drifts.
	const TCHAR* SandMask = TEXT(
		"float spots = smoothstep(0.3, 0.7, A.r * 0.7 + B.g * 0.3);\n"
		"float road = smoothstep(0.35, 0.75, VC.g + (B.r - 0.5) * 0.7);\n"
		"float drift = smoothstep(0.3, 0.8, VC.b + (B.g - 0.5) * 0.6);\n"
		"return float3(spots, road, drift);");

	const TCHAR* SandColour = TEXT(
		"float3 c = lerp(BC, Wide, 0.35) * Tint;\n"
		"c *= lerp(float3(0.86, 0.84, 0.82), float3(1.12, 1.10, 1.07), K.x);\n"
		"c *= lerp(float3(1.0, 1.0, 1.0), float3(0.76, 0.73, 0.70), K.y);\n"
		"c = lerp(c, float3(0.47, 0.345, 0.22), K.z * 0.45);\n"
		"return c * lerp(float3(0.35, 0.33, 0.31), float3(1.0, 1.0, 1.0), VC.r);");

	// Turf with a road and paths through it. Red is shade, green is road, blue is path, alpha is ripe or cut field.
	const TCHAR* LandMask = TEXT(
		"float road = smoothstep(0.42, 0.58, VC.g + (B.r - 0.5) * 0.22);\n"
		"float path = smoothstep(0.38, 0.62, VC.b + (B.g - 0.5) * 0.55);\n"
		"float patches = smoothstep(0.3, 0.7, A.r * 0.7 + B.g * 0.3);\n"
		"return float3(road, path * (1.0 - road), patches);");

	const TCHAR* LandColour = TEXT(
		"float3 c = BC * Tint * lerp(float3(0.74, 0.80, 0.66), float3(1.18, 1.10, 1.04), K.z);\n"
		"c = lerp(c, Straw * (0.55 + c.g * 4.0), Field * 0.85);\n"
		"float verge = saturate(K.x * (1.0 - K.x) * 4.0);\n"
		"c = lerp(c, PC * PathGain * lerp(0.80, 1.08, K.z), K.y);\n"
		"c = lerp(c, RC * RoadGain * lerp(0.86, 1.10, K.z), K.x);\n"
		"c = lerp(c, float3(0.075, 0.058, 0.036), verge * 0.55);\n"
		"return c * lerp(0.36, 1.0, VC.r);");

	const TCHAR* LensCode = TEXT(
		"// a collimated dot: it stays on the bore line however the eye moves behind the glass\n"
		"float3 look = -normalize(V);\n"
		"float c = dot(look, normalize(Bore));\n"
		"float angle = degrees(acos(clamp(c, -1.0, 1.0)));\n"
		"const float soft = 0.018;\n"
		"float dot0 = 1.0 - smoothstep(Dot - soft, Dot + soft, angle);\n"
		"float ring = 1.0 - smoothstep(0.035 - soft, 0.035 + soft, abs(angle - Ring));\n"
		"ring *= step(0.01, Ring);\n"
		"float glow = exp(-angle * angle * 14.0) * 0.05;\n"
		"return saturate(dot0 + ring * 0.8) + glow;");

	// Film strips are eight pictures across and eight down. One frame melts into the next.
	const TCHAR* FilmUv = TEXT("float f = floor(Frame + Later);\nf = fmod(f, 64.0);\nreturn (saturate(UV) * 0.992 + 0.004 + float2(fmod(f, 8.0), floor(f / 8.0))) / 8.0;");

	const TCHAR* FilmColour = TEXT(
		"// red is heat, green is how much daylight reaches the smoke, alpha is how thick it is. The answer is already multiplied by the alpha.\n"
		"float4 t = lerp(A, B, frac(Frame));\n"
		"float h = t.r * 3.2;\n"
		"float3 fire = float3(h * 2.6, pow(h, 2.1) * 0.85, pow(h, 3.4) * 0.14) * Glow;\n"
		"return (fire + Smoke * t.g * t.a) * (Opacity * Near);");

	// Paint under lacquer. Flakes glitter close up, dirt gathers low down and on top.
	const TCHAR* CarColour = TEXT(
		"float dirt = saturate(VC.b * smoothstep(0.2, 0.8, Gr.r) * Grime + Dust * smoothstep(0.55, 0.95, Up.z) * smoothstep(0.2, 0.7, Gr.g));\n"
		"float3 c = Tint * lerp(0.92, 1.06, Gr.b);\n"
		"return float4(lerp(c, Dirt, dirt), dirt);");

	// Old glass is never quite flat, and never quite clean.
	const TCHAR* WindowNormal = TEXT("return normalize(float3((A.xy + B.xy * 0.4) * Warp, 1.0));");

	// Things that grow. Red is how much light gets in, green is how far up the plant we are, blue picks a shade.
	const TCHAR* GrowColour = TEXT(
		"float3 c = lerp(Tint, Tint2, saturate(VC.b * 0.75 + (Gr.g - 0.45) * 0.9));\n"
		"c *= lerp(0.40, 1.12, VC.r) * lerp(0.82, 1.18, Gr.r);\n"
		"return c;");

	const TCHAR* Wind = TEXT(
		"float2 way = normalize(float2(0.8, 0.6));\n"
		"float gust = sin(dot(P.xy, way) * 0.0035 - T * 1.3) * 0.5 + 0.5;\n"
		"float sway = sin(dot(P.xy, way) * 0.011 - T * 2.1 + VC.b * 6.0) * (0.35 + gust);\n"
		"float flutter = sin(T * 7.0 + P.x * 0.09 + P.y * 0.07 + P.z * 0.05) * 0.18 * (0.3 + gust);\n"
		"return float3(way * (sway + flutter) * Sway * VC.g * VC.g, -abs(sway) * Sway * 0.15 * VC.g);");

	const TCHAR* AtlasUv = TEXT("return (saturate(UV) + float2(fmod(Frame + 0.1, 2.0) >= 1.0 ? 1.0 : 0.0, Frame + 0.1 >= 2.0 ? 1.0 : 0.0)) * 0.5;");
}

UTexture* FBWSetup::Texture(const FString& Name) const
{
	UTexture* T = Find<UTexture>(TEXT("Textures"), Name);
	if (!T)
	{
		++MissingTextures;
		UE_LOG(LogBWSetup, Error, TEXT("Texture %s is missing."), *Name);
		T = LoadObject<UTexture>(nullptr, TEXT("/Engine/EngineResources/WhiteSquareTexture.WhiteSquareTexture"));
	}
	return T;
}

UMaterialInterface* FBWSetup::Material(const FString& Name) const
{
	return Find<UMaterialInterface>(TEXT("Materials"), Name);
}

UMaterialInstanceConstant* FBWSetup::Instance(const FString& Name, const FString& Parent, const TMap<FString, float>& Scalars, const TMap<FString, FLinearColor>& Colours, const TMap<FString, FString>& Textures)
{
	UMaterialInstanceConstant* I = Create<UMaterialInstanceConstant>(TEXT("Materials"), Name);
	I->SetParentEditorOnly(Material(Parent));
	for (const auto& S : Scalars) { I->SetScalarParameterValueEditorOnly(FMaterialParameterInfo(*S.Key), S.Value); }
	for (const auto& C : Colours) { I->SetVectorParameterValueEditorOnly(FMaterialParameterInfo(*C.Key), C.Value); }
	for (const auto& T : Textures) { I->SetTextureParameterValueEditorOnly(FMaterialParameterInfo(*T.Key), Texture(T.Value)); }
	I->PostEditChange();
	Save(I);
	return I;
}

void FBWSetup::BuildMaterials()
{
	Head(TEXT("Materials"));

	auto Begin = [this](const TCHAR* Name)
	{
		UMaterial* M = Create<UMaterial>(TEXT("Materials"), Name);
		Masters.Add(M);
		return M;
	};
	auto Finish = [this](UMaterial* M)
	{
		M->PreEditChange(nullptr);
		M->PostEditChange();
		Save(M);
	};

	// Weathered surfaces: with rust, without it (three texture reads fewer), one for things that move, and one that is lit from behind, like a shop window.
	for (const TCHAR* Name : { TEXT("M_Surface"), TEXT("M_SurfaceClean"), TEXT("M_SurfaceMoving"), TEXT("M_SurfaceLit") })
	{
		const bool bRust = !FCString::Strcmp(Name, TEXT("M_Surface"));
		const bool bMoving = !FCString::Strcmp(Name, TEXT("M_SurfaceMoving"));
		const bool bLit = !FCString::Strcmp(Name, TEXT("M_SurfaceLit"));
		UMaterial* M = Begin(Name);
		UMaterialEditingLibrary::SetBaseMaterialUsage(M, MATUSAGE_InstancedStaticMeshes);
		FGraph G(M);
		const FPin Uv = G.Times(G.Uv(), G.Number(TEXT("Tile"), 0.5f));
		// The dirt is placed by position in the world, unless the thing drives about: then it has to stick to the paint.
		const FPin GrUv = bMoving ? G.Uv(0.65f) : G.Code(TEXT("Grunge position"), CMOT_Float2, GrungeUv, { { TEXT("P"), G.Position() } });
		const FPin Gr = G.Image(TEXT("Grunge"), Texture(TEXT("T_Grunge")), GrUv);
		const FPin BC = G.Image(TEXT("Colour"), Texture(TEXT("T_Paint_BC")), Uv);
		const FPin ORM = G.Image(TEXT("ORM"), Texture(TEXT("T_Paint_ORM")), Uv);
		const FPin N = G.Image(TEXT("Normal"), Texture(TEXT("T_Paint_N")), Uv);
		const FPin VC = G.Colours();
		const FPin Up = G.Up();
		const FPin Tint = G.Colour(TEXT("Tint"), FLinearColor::White);
		const FPin Rough = G.Number(TEXT("Roughness"), 1.f);
		const FPin Grime = G.Number(TEXT("Grime"), 1.f);
		const FPin Wet = G.Number(TEXT("Wet"), 0.35f);
		const FPin Dust = G.Number(TEXT("Dust"), 0.f);
		const FPin Dirt = G.Colour(TEXT("Dirt"), FLinearColor(0.052f, 0.044f, 0.035f));
		if (bRust)
		{
			const FPin RM = G.Code(TEXT("Rust"), CMOT_Float2, RustMask, { { TEXT("VC"), VC }, { TEXT("Gr"), Gr }, { TEXT("Rust"), G.Number(TEXT("Rust"), 1.f) } });
			const FPin RB = G.Image(TEXT("RustColour"), Texture(TEXT("T_Rust_BC")), Uv);
			const FPin RO = G.Image(TEXT("RustORM"), Texture(TEXT("T_Rust_ORM")), Uv);
			const FPin RN = G.Image(TEXT("RustNormal"), Texture(TEXT("T_Rust_N")), Uv);
			const FPin C = G.Code(TEXT("Colour and roughness"), CMOT_Float4, SurfaceColour, { { TEXT("BC"), BC }, { TEXT("ORM"), ORM }, { TEXT("RB"), RB }, { TEXT("RO"), RO }, { TEXT("RM"), RM }, { TEXT("Gr"), Gr }, { TEXT("VC"), VC }, { TEXT("Up"), Up }, { TEXT("Tint"), Tint }, { TEXT("Rough"), Rough }, { TEXT("Grime"), Grime }, { TEXT("Wet"), Wet }, { TEXT("Dust"), Dust }, { TEXT("Dirt"), Dirt } });
			FGraph::Set(G.Out()->BaseColor, G.Rgb(C));
			FGraph::Set(G.Out()->Roughness, G.A(C));
			FGraph::Set(G.Out()->Metallic, G.Code(TEXT("Metal"), CMOT_Float1, TEXT("return ORM.b * (1.0 - RM.x);"), { { TEXT("ORM"), ORM }, { TEXT("RM"), RM } }));
			FGraph::Set(G.Out()->Normal, G.Code(TEXT("Normal"), CMOT_Float3, TEXT("return normalize(lerp(N, RN, RM.x));"), { { TEXT("N"), N }, { TEXT("RN"), RN }, { TEXT("RM"), RM } }));
		}
		else
		{
			const FPin C = G.Code(TEXT("Colour and roughness"), CMOT_Float4, SurfaceColourClean, { { TEXT("BC"), BC }, { TEXT("ORM"), ORM }, { TEXT("Gr"), Gr }, { TEXT("VC"), VC }, { TEXT("Up"), Up }, { TEXT("Tint"), Tint }, { TEXT("Rough"), Rough }, { TEXT("Grime"), Grime }, { TEXT("Wet"), Wet }, { TEXT("Dust"), Dust }, { TEXT("Dirt"), Dirt } });
			FGraph::Set(G.Out()->BaseColor, G.Rgb(C));
			FGraph::Set(G.Out()->Roughness, G.A(C));
			FGraph::Set(G.Out()->Metallic, { ORM.Node, 3 });
			FGraph::Set(G.Out()->Normal, N);
			if (bLit) { FGraph::Set(G.Out()->EmissiveColor, G.Times(G.Rgb(C), G.Number(TEXT("Glow"), 0.5f))); }
		}
		FGraph::Set(G.Out()->AmbientOcclusion, G.Code(TEXT("Occlusion"), CMOT_Float1, TEXT("return ORM.r * VC.r;"), { { TEXT("ORM"), ORM }, { TEXT("VC"), VC } }));
		Finish(M);
	}

	// Concrete yard with slab joints, damp patches and standing water that mirrors the containers.
	{
		UMaterial* M = Begin(TEXT("M_Ground"));
		FGraph G(M);
		const FPin P = G.Position();
		const FPin Uv = G.Code(TEXT("Slab position"), CMOT_Float2, TEXT("return P.xy / Size;"), { { TEXT("P"), P }, { TEXT("Size"), G.Number(TEXT("Size"), 420.f) } });
		const FPin BC = G.Image(TEXT("Colour"), Texture(TEXT("T_Concrete_BC")), Uv);
		const FPin ORM = G.Image(TEXT("ORM"), Texture(TEXT("T_Concrete_ORM")), Uv);
		const FPin N = G.Image(TEXT("Normal"), Texture(TEXT("T_Concrete_N")), Uv);
		const FPin A = G.Image(TEXT("GrungeLarge"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Large"), CMOT_Float2, TEXT("return P.xy / 2300.0;"), { { TEXT("P"), P } }));
		const FPin B = G.Image(TEXT("GrungeSmall"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Small"), CMOT_Float2, TEXT("return P.xy / 560.0;"), { { TEXT("P"), P } }));
		const FPin Damp = G.Number(TEXT("Damp"), 1.f);
		const FPin K = G.Code(TEXT("Puddles, damp, joints"), CMOT_Float3, GroundMask, { { TEXT("P"), P }, { TEXT("A"), A }, { TEXT("B"), B }, { TEXT("Damp"), Damp }, { TEXT("Joints"), G.Number(TEXT("Joints"), 1.f) } });
		const FPin C = G.Code(TEXT("Colour and roughness"), CMOT_Float4, GroundColour, { { TEXT("Damp"), Damp }, { TEXT("BC"), BC }, { TEXT("ORM"), ORM }, { TEXT("A"), A }, { TEXT("K"), K }, { TEXT("Tint"), G.Colour(TEXT("Tint"), FLinearColor::White) } });
		FGraph::Set(G.Out()->BaseColor, G.Rgb(C));
		FGraph::Set(G.Out()->Roughness, G.A(C));
		FGraph::Set(G.Out()->Normal, G.Code(TEXT("Normal"), CMOT_Float3, TEXT("return normalize(lerp(N, float3(0.0, 0.0, 1.0), K.x));"), { { TEXT("N"), N }, { TEXT("K"), K } }));
		FGraph::Set(G.Out()->AmbientOcclusion, { ORM.Node, 1 });
		Finish(M);
	}

	// Desert floor.
	{
		UMaterial* M = Begin(TEXT("M_Sand"));
		FGraph G(M);
		const FPin P = G.Position();
		const FPin VC = G.Colours();
		const FPin Uv = G.Code(TEXT("Sand position"), CMOT_Float2, TEXT("return P.xy / Size;"), { { TEXT("P"), P }, { TEXT("Size"), G.Number(TEXT("Size"), 400.f) } });
		const FPin BC = G.Image(TEXT("Colour"), Texture(TEXT("T_Sand_BC")), Uv);
		const FPin ORM = G.Image(TEXT("ORM"), Texture(TEXT("T_Sand_ORM")), Uv);
		const FPin N = G.Image(TEXT("Normal"), Texture(TEXT("T_Sand_N")), Uv);
		const FPin Wide = G.Image(TEXT("ColourWide"), Texture(TEXT("T_Sand_BC")), G.Code(TEXT("Wide"), CMOT_Float2, TEXT("return P.yx / 1730.0;"), { { TEXT("P"), P } }));
		const FPin A = G.Image(TEXT("GrungeLarge"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Large"), CMOT_Float2, TEXT("return P.xy / 2300.0;"), { { TEXT("P"), P } }));
		const FPin B = G.Image(TEXT("GrungeSmall"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Small"), CMOT_Float2, TEXT("return P.xy / 560.0;"), { { TEXT("P"), P } }));
		const FPin K = G.Code(TEXT("Patches, road, drifts"), CMOT_Float3, SandMask, { { TEXT("A"), A }, { TEXT("B"), B }, { TEXT("VC"), VC } });
		FGraph::Set(G.Out()->BaseColor, G.Code(TEXT("Colour"), CMOT_Float3, SandColour, { { TEXT("BC"), BC }, { TEXT("Wide"), Wide }, { TEXT("K"), K }, { TEXT("VC"), VC }, { TEXT("Tint"), G.Colour(TEXT("Tint"), FLinearColor::White) } }));
		FGraph::Set(G.Out()->Roughness, G.Code(TEXT("Roughness"), CMOT_Float1, TEXT("return saturate(ORM.g + K.z * 0.05 - K.y * 0.08);"), { { TEXT("ORM"), ORM }, { TEXT("K"), K } }));
		FGraph::Set(G.Out()->Specular, G.Number(TEXT("Specular"), 0.28f));
		FGraph::Set(G.Out()->Normal, G.Code(TEXT("Normal"), CMOT_Float3, TEXT("return normalize(float3(N.xy * lerp(1.0, 0.6, K.y), N.z));"), { { TEXT("N"), N }, { TEXT("K"), K } }));
		FGraph::Set(G.Out()->AmbientOcclusion, { ORM.Node, 1 });
		Finish(M);
	}

	// Turf, lanes and gravel paths for greener places.
	{
		UMaterial* M = Begin(TEXT("M_Land"));
		FGraph G(M);
		const FPin P = G.Position();
		const FPin VC = G.Colours();
		const FPin Field = G.Colours(4);
		const TCHAR* Over = TEXT("return P.xy / Size;");
		const FPin Uv = G.Code(TEXT("Turf position"), CMOT_Float2, Over, { { TEXT("P"), P }, { TEXT("Size"), G.Number(TEXT("Size"), 200.f) } });
		const FPin RoadUv = G.Code(TEXT("Road position"), CMOT_Float2, Over, { { TEXT("P"), P }, { TEXT("Size"), G.Number(TEXT("RoadSize"), 300.f) } });
		const FPin PathUv = G.Code(TEXT("Path position"), CMOT_Float2, Over, { { TEXT("P"), P }, { TEXT("Size"), G.Number(TEXT("PathSize"), 120.f) } });
		const FPin BC = G.Image(TEXT("Colour"), Texture(TEXT("T_Turf_BC")), Uv);
		const FPin ORM = G.Image(TEXT("ORM"), Texture(TEXT("T_Turf_ORM")), Uv);
		const FPin N = G.Image(TEXT("Normal"), Texture(TEXT("T_Turf_N")), Uv);
		const FPin RC = G.Image(TEXT("RoadColour"), Texture(TEXT("T_Asphalt_BC")), RoadUv);
		const FPin RO = G.Image(TEXT("RoadORM"), Texture(TEXT("T_Asphalt_ORM")), RoadUv);
		const FPin RN = G.Image(TEXT("RoadNormal"), Texture(TEXT("T_Asphalt_N")), RoadUv);
		const FPin PC = G.Image(TEXT("PathColour"), Texture(TEXT("T_Gravel_BC")), PathUv);
		const FPin PO = G.Image(TEXT("PathORM"), Texture(TEXT("T_Gravel_ORM")), PathUv);
		const FPin PN = G.Image(TEXT("PathNormal"), Texture(TEXT("T_Gravel_N")), PathUv);
		const FPin A = G.Image(TEXT("GrungeLarge"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Large"), CMOT_Float2, TEXT("return P.xy / 2300.0;"), { { TEXT("P"), P } }));
		const FPin B = G.Image(TEXT("GrungeSmall"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Small"), CMOT_Float2, TEXT("return P.xy / 560.0;"), { { TEXT("P"), P } }));
		const FPin K = G.Code(TEXT("Road, path, patches"), CMOT_Float3, LandMask, { { TEXT("A"), A }, { TEXT("B"), B }, { TEXT("VC"), VC } });
		FGraph::Set(G.Out()->BaseColor, G.Code(TEXT("Colour"), CMOT_Float3, LandColour, { { TEXT("RoadGain"), G.Number(TEXT("RoadGain"), 1.f) }, { TEXT("PathGain"), G.Number(TEXT("PathGain"), 1.f) }, { TEXT("BC"), BC }, { TEXT("RC"), RC }, { TEXT("PC"), PC }, { TEXT("K"), K }, { TEXT("VC"), VC }, { TEXT("Field"), Field }, { TEXT("Tint"), G.Colour(TEXT("Tint"), FLinearColor::White) }, { TEXT("Straw"), G.Colour(TEXT("Straw"), FLinearColor(0.34f, 0.275f, 0.125f)) } }));
		FGraph::Set(G.Out()->Roughness, G.Code(TEXT("Roughness"), CMOT_Float1, TEXT("return saturate(lerp(lerp(ORM.g, PO.g, K.y), RO.g, K.x));"), { { TEXT("ORM"), ORM }, { TEXT("PO"), PO }, { TEXT("RO"), RO }, { TEXT("K"), K } }));
		FGraph::Set(G.Out()->Specular, G.Number(TEXT("Specular"), 0.30f));
		FGraph::Set(G.Out()->Normal, G.Code(TEXT("Normal"), CMOT_Float3, TEXT("return normalize(lerp(lerp(N, PN, K.y), RN, K.x));"), { { TEXT("N"), N }, { TEXT("PN"), PN }, { TEXT("RN"), RN }, { TEXT("K"), K } }));
		FGraph::Set(G.Out()->AmbientOcclusion, G.Code(TEXT("Occlusion"), CMOT_Float1, TEXT("return lerp(lerp(ORM.r, PO.r, K.y), RO.r, K.x);"), { { TEXT("ORM"), ORM }, { TEXT("PO"), PO }, { TEXT("RO"), RO }, { TEXT("K"), K } }));
		Finish(M);
	}

	// Palm fronds, scrub and awnings: thin things that glow when the sun is behind them.
	{
		UMaterial* M = Begin(TEXT("M_Thin"));
		M->TwoSided = true;
		M->SetShadingModel(MSM_TwoSidedFoliage);
		UMaterialEditingLibrary::SetBaseMaterialUsage(M, MATUSAGE_InstancedStaticMeshes);
		FGraph G(M);
		const FPin Gr = G.Image(TEXT("Grunge"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Patch position"), CMOT_Float2, TEXT("return float2(P.x + P.z * 0.3, P.y - P.z * 0.4) / 170.0;"), { { TEXT("P"), G.Position() } }));
		const FPin C = G.Code(TEXT("Colour"), CMOT_Float3, TEXT("return Tint * lerp(0.6, 1.35, Gr.g) * lerp(0.55, 1.0, VC.r);"), { { TEXT("Tint"), G.Colour(TEXT("Tint"), FLinearColor(0.2f, 0.2f, 0.1f)) }, { TEXT("Gr"), Gr }, { TEXT("VC"), G.Colours() } });
		FGraph::Set(G.Out()->BaseColor, C);
		FGraph::Set(G.Out()->SubsurfaceColor, G.Times(C, G.Number(TEXT("Through"), 0.55f)));
		FGraph::Set(G.Out()->Roughness, G.Number(TEXT("Roughness"), 0.75f));
		FGraph::Set(G.Out()->Specular, G.Number(TEXT("Specular"), 0.25f));
		Finish(M);
	}

	// Soldiers and guns: everything is baked into the textures.
	{
		UMaterial* M = Begin(TEXT("M_Object"));
		UMaterialEditingLibrary::SetBaseMaterialUsage(M, MATUSAGE_SkeletalMesh);
		FGraph G(M);
		const FPin Uv = G.Uv();
		const FPin BC = G.Image(TEXT("Colour"), Texture(TEXT("T_Carbine_BC")), Uv);
		const FPin ORM = G.Image(TEXT("ORM"), Texture(TEXT("T_Carbine_ORM")), Uv);
		const FPin N = G.Image(TEXT("Normal"), Texture(TEXT("T_Carbine_N")), Uv);
		FGraph::Set(G.Out()->BaseColor, G.Times(BC, G.Colour(TEXT("Tint"), FLinearColor::White)));
		FGraph::Set(G.Out()->AmbientOcclusion, { ORM.Node, 1 });
		FGraph::Set(G.Out()->Roughness, { ORM.Node, 2 });
		FGraph::Set(G.Out()->Metallic, { ORM.Node, 3 });
		FGraph::Set(G.Out()->Normal, N);
		Finish(M);
	}

	// Car and aircraft paint: colour, flakes and a clear lacquer that mirrors whatever is around it.
	{
		UMaterial* M = Begin(TEXT("M_CarPaint"));
		M->SetShadingModel(MSM_ClearCoat);
		UMaterialEditingLibrary::SetBaseMaterialUsage(M, MATUSAGE_InstancedStaticMeshes);
		FGraph G(M);
		const FPin Gr = G.Image(TEXT("Grunge"), Texture(TEXT("T_Grunge")), G.Uv(0.8f));
		const FPin VC = G.Colours();
		const FPin C = G.Code(TEXT("Paint"), CMOT_Float4, CarColour, { { TEXT("VC"), VC }, { TEXT("Gr"), Gr }, { TEXT("Up"), G.Up() }, { TEXT("Tint"), G.Colour(TEXT("Tint"), FLinearColor(0.2f, 0.2f, 0.2f)) }, { TEXT("Dirt"), G.Colour(TEXT("Dirt"), FLinearColor(0.10f, 0.085f, 0.065f)) }, { TEXT("Grime"), G.Number(TEXT("Grime"), 0.8f) }, { TEXT("Dust"), G.Number(TEXT("Dust"), 0.10f) } });
		FGraph::Set(G.Out()->BaseColor, G.Rgb(C));
		FGraph::Set(G.Out()->Roughness, G.Code(TEXT("Roughness"), CMOT_Float1, TEXT("return lerp(Rough, 0.85, C.w);"), { { TEXT("C"), C }, { TEXT("Rough"), G.Number(TEXT("Roughness"), 0.38f) } }));
		FGraph::Set(G.Out()->Metallic, G.Code(TEXT("Metal"), CMOT_Float1, TEXT("return Metal * (1.0 - C.w);"), { { TEXT("C"), C }, { TEXT("Metal"), G.Number(TEXT("Metal"), 0.35f) } }));
		FGraph::Set(G.Out()->ClearCoat, G.Code(TEXT("Lacquer"), CMOT_Float1, TEXT("return Coat * (1.0 - C.w * 0.9);"), { { TEXT("C"), C }, { TEXT("Coat"), G.Number(TEXT("Coat"), 1.f) } }));
		FGraph::Set(G.Out()->ClearCoatRoughness, G.Code(TEXT("Lacquer roughness"), CMOT_Float1, TEXT("return saturate(Shine + (1.0 - Gr.r) * 0.06 + C.w * 0.5);"), { { TEXT("C"), C }, { TEXT("Gr"), Gr }, { TEXT("Shine"), G.Number(TEXT("Shine"), 0.03f) } }));
		FGraph::Set(G.Out()->AmbientOcclusion, { VC.Node, 1 });
		Finish(M);
	}

	// Window glass seen from outside: dark, slightly wavy, and mostly made of what it reflects.
	{
		UMaterial* M = Begin(TEXT("M_Window"));
		UMaterialEditingLibrary::SetBaseMaterialUsage(M, MATUSAGE_InstancedStaticMeshes);
		FGraph G(M);
		const FPin P = G.Position();
		const FPin Uv = G.Uv();
		const FPin A = G.Image(TEXT("Wave"), Texture(TEXT("T_WaterN")), G.Times(Uv, G.Number(TEXT("WaveSize"), 0.35f)));
		const FPin B = G.Image(TEXT("Ripple"), Texture(TEXT("T_WaterN")), G.Times(Uv, G.Number(TEXT("RippleSize"), 1.3f)));
		const FPin Gr = G.Image(TEXT("Grunge"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Smear position"), CMOT_Float2, GrungeUv, { { TEXT("P"), P } }));
		FGraph::Set(G.Out()->BaseColor, G.Code(TEXT("Behind the glass"), CMOT_Float3, TEXT("return Tint * lerp(0.6, 1.4, Gr.g);"), { { TEXT("Tint"), G.Colour(TEXT("Tint"), FLinearColor(0.014f, 0.016f, 0.018f)) }, { TEXT("Gr"), Gr } }));
		FGraph::Set(G.Out()->Roughness, G.Code(TEXT("Smears"), CMOT_Float1, TEXT("return Rough + smoothstep(0.55, 0.9, Gr.r) * 0.10;"), { { TEXT("Gr"), Gr }, { TEXT("Rough"), G.Number(TEXT("Roughness"), 0.03f) } }));
		FGraph::Set(G.Out()->Specular, G.Number(TEXT("Specular"), 1.f));
		FGraph::Set(G.Out()->EmissiveColor, G.Colour(TEXT("Glow"), FLinearColor::Black));
		FGraph::Set(G.Out()->Normal, G.Code(TEXT("Waves"), CMOT_Float3, WindowNormal, { { TEXT("A"), A }, { TEXT("B"), B }, { TEXT("Warp"), G.Number(TEXT("Warp"), 0.02f) } }));
		Finish(M);
	}

	// Leaves, grass and flowers: solid little shapes rather than cut-out pictures, which ray tracing much prefers.
	{
		UMaterial* M = Begin(TEXT("M_Grow"));
		M->TwoSided = true;
		M->SetShadingModel(MSM_TwoSidedFoliage);
		UMaterialEditingLibrary::SetBaseMaterialUsage(M, MATUSAGE_InstancedStaticMeshes);
		FGraph G(M);
		// Trees beside a moving train travel towards -X. Taking that back out keeps each one's colour and sway its own.
		const FPin P = G.Code(TEXT("Where it grows"), CMOT_Float3, TEXT("return P + float3(Travel * T, 0.0, 0.0);"), { { TEXT("P"), G.Position() }, { TEXT("Travel"), G.Number(TEXT("Travel"), 0.f) }, { TEXT("T"), G.Seconds() } });
		const FPin VC = G.Colours();
		const FPin Gr = G.Image(TEXT("Grunge"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Patch position"), CMOT_Float2, TEXT("return P.xy / 1400.0;"), { { TEXT("P"), P } }));
		const FPin C = G.Code(TEXT("Colour"), CMOT_Float3, GrowColour, { { TEXT("Tint"), G.Colour(TEXT("Tint"), FLinearColor(0.07f, 0.12f, 0.025f)) }, { TEXT("Tint2"), G.Colour(TEXT("Tint2"), FLinearColor(0.13f, 0.16f, 0.04f)) }, { TEXT("VC"), VC }, { TEXT("Gr"), Gr } });
		FGraph::Set(G.Out()->BaseColor, C);
		FGraph::Set(G.Out()->SubsurfaceColor, G.Times(C, G.Number(TEXT("Through"), 0.7f)));
		FGraph::Set(G.Out()->Roughness, G.Number(TEXT("Roughness"), 0.62f));
		FGraph::Set(G.Out()->Specular, G.Number(TEXT("Specular"), 0.3f));
		FGraph::Set(G.Out()->AmbientOcclusion, { VC.Node, 1 });
		FGraph::Set(G.Out()->WorldPositionOffset, G.Code(TEXT("Wind"), CMOT_Float3, Wind, { { TEXT("P"), P }, { TEXT("T"), G.Seconds() }, { TEXT("VC"), VC }, { TEXT("Sway"), G.Number(TEXT("Sway"), 3.f) } }));
		Finish(M);
	}

	// One flat colour: ship glass, lamps, brass.
	{
		UMaterial* M = Begin(TEXT("M_Flat"));
		UMaterialEditingLibrary::SetBaseMaterialUsage(M, MATUSAGE_InstancedStaticMeshes);
		FGraph G(M);
		FGraph::Set(G.Out()->BaseColor, G.Colour(TEXT("Tint"), FLinearColor(0.2f, 0.2f, 0.2f)));
		FGraph::Set(G.Out()->Roughness, G.Number(TEXT("Roughness"), 0.4f));
		FGraph::Set(G.Out()->Metallic, G.Number(TEXT("Metal"), 0.f));
		FGraph::Set(G.Out()->EmissiveColor, G.Colour(TEXT("Glow"), FLinearColor::Black));
		Finish(M);
	}

	// Chain link.
	{
		UMaterial* M = Begin(TEXT("M_Fence"));
		M->BlendMode = BLEND_Masked;
		M->TwoSided = true;
		M->OpacityMaskClipValue = 0.4f;
		FGraph G(M);
		const FPin Uv = G.Uv(1.7f);
		FGraph::Set(G.Out()->BaseColor, G.Colour(TEXT("Tint"), FLinearColor(0.38f, 0.38f, 0.37f)));
		FGraph::Set(G.Out()->Roughness, G.Number(TEXT("Roughness"), 0.45f));
		FGraph::Set(G.Out()->Metallic, G.Number(TEXT("Metal"), 0.9f));
		FGraph::Set(G.Out()->OpacityMask, { G.Image(TEXT("Mask"), Texture(TEXT("T_FenceMask")), Uv).Node, 1 });
		FGraph::Set(G.Out()->Normal, G.Image(TEXT("Normal"), Texture(TEXT("T_Fence_N")), Uv));
		Finish(M);
	}

	// Harbour water.
	{
		UMaterial* M = Begin(TEXT("M_Water"));
		FGraph G(M);
		const FPin P = G.Position();
		const FPin T = G.Seconds();
		const FPin Size = G.Number(TEXT("Size"), 1.f);
		const FPin A = G.Image(TEXT("Swell"), Texture(TEXT("T_WaterN")), G.Code(TEXT("Swell"), CMOT_Float2, TEXT("return P.xy / (900.0 * Size) + T * float2(0.012, 0.007) / Size;"), { { TEXT("P"), P }, { TEXT("T"), T }, { TEXT("Size"), Size } }));
		const FPin B = G.Image(TEXT("Chop"), Texture(TEXT("T_WaterN")), G.Code(TEXT("Chop"), CMOT_Float2, TEXT("return P.yx / (370.0 * Size) + T * float2(-0.010, 0.013) / Size;"), { { TEXT("P"), P }, { TEXT("T"), T }, { TEXT("Size"), Size } }));
		FGraph::Set(G.Out()->BaseColor, G.Colour(TEXT("Tint"), FLinearColor(0.008f, 0.016f, 0.018f)));
		FGraph::Set(G.Out()->Roughness, G.Number(TEXT("Roughness"), 0.06f));
		FGraph::Set(G.Out()->Specular, G.Number(TEXT("Specular"), 0.26f));
		FGraph::Set(G.Out()->Normal, G.Code(TEXT("Normal"), CMOT_Float3, TEXT("return normalize(float3((A.xy + B.xy) * 0.45, 1.0));"), { { TEXT("A"), A }, { TEXT("B"), B } }));
		Finish(M);
	}

	// Sky photograph.
	{
		UMaterial* M = Begin(TEXT("M_Sky"));
		M->SetShadingModel(MSM_Unlit);
		M->bIsSky = true;
		M->TwoSided = true;
		FGraph G(M);
		auto* Cube = G.Node<UMaterialExpressionTextureSampleParameterCube>();
		Cube->ParameterName = TEXT("Sky");
		Cube->Texture = Texture(TEXT("T_Sky"));
		Cube->AutoSetSampleType();
		const FPin Way = G.Code(TEXT("View direction"), CMOT_Float3, TEXT("return -V;"), { { TEXT("V"), G.ToCamera() } });
		Cube->Coordinates.Connect(Way.Output, Way.Node);
		FGraph::Set(G.Out()->EmissiveColor, G.Times({ Cube }, G.Number(TEXT("Brightness"), 0.9f)));
		Finish(M);
	}

	// Optic glass with the reticle.
	{
		UMaterial* M = Begin(TEXT("M_Lens"));
		M->BlendMode = BLEND_AlphaComposite;
		M->SetShadingModel(MSM_Unlit);
		M->TwoSided = true;
		FGraph G(M);
		auto* Bore = G.Node<UMaterialExpressionTransform>();
		Bore->TransformSourceType = TRANSFORMSOURCE_Local;
		Bore->TransformType = TRANSFORM_World;
		const FPin Forward = G.Code(TEXT("Bore"), CMOT_Float3, TEXT("return float3(1.0, 0.0, 0.0);"), {});
		Bore->Input.Connect(Forward.Output, Forward.Node);
		const FPin Shape = G.Code(TEXT("Reticle"), CMOT_Float1, LensCode, { { TEXT("V"), G.ToCamera() }, { TEXT("Bore"), { Bore } }, { TEXT("Dot"), G.Number(TEXT("Dot"), 0.10f) }, { TEXT("Ring"), G.Number(TEXT("Ring"), 0.f) } });
		FGraph::Set(G.Out()->EmissiveColor, G.Code(TEXT("Glow"), CMOT_Float3, TEXT("return S * Tint * 14.0 + float3(0.004, 0.006, 0.008);"), { { TEXT("S"), Shape }, { TEXT("Tint"), G.Colour(TEXT("Tint"), FLinearColor(1.f, 0.05f, 0.03f)) } }));
		FGraph::Set(G.Out()->Opacity, G.Code(TEXT("Glass"), CMOT_Float1, TEXT("return saturate(0.05 + S * 0.8);"), { { TEXT("S"), Shape } }));
		Finish(M);
	}

	// Muzzle flash and smoke sprites.
	for (const bool bFlash : { true, false })
	{
		UMaterial* M = Begin(bFlash ? TEXT("M_FxFlash") : TEXT("M_FxSmoke"));
		M->BlendMode = bFlash ? BLEND_Additive : BLEND_Translucent;
		M->SetShadingModel(MSM_Unlit);
		M->TwoSided = true;
		FGraph G(M);
		const FPin At = G.Code(TEXT("Atlas"), CMOT_Float2, AtlasUv, { { TEXT("UV"), G.Uv() }, { TEXT("Frame"), G.Number(TEXT("Frame"), 0.f) } });
		const FPin T = { G.Image(TEXT("Sprite"), Texture(bFlash ? TEXT("T_FxFlash") : TEXT("T_FxSmoke")), At, true).Node, 1 };
		const FPin Colour = G.Colour(TEXT("Colour"), FLinearColor::White);
		const FPin Opacity = G.Number(TEXT("Opacity"), 1.f);
		if (bFlash) { FGraph::Set(G.Out()->EmissiveColor, G.Code(TEXT("Flash"), CMOT_Float3, TEXT("return Colour * (T * T * Opacity);"), { { TEXT("Colour"), Colour }, { TEXT("T"), T }, { TEXT("Opacity"), Opacity } })); }
		else
		{
			FGraph::Set(G.Out()->EmissiveColor, G.Code(TEXT("Smoke"), CMOT_Float3, TEXT("return Colour * lerp(0.7, 1.15, T);"), { { TEXT("Colour"), Colour }, { TEXT("T"), T } }));
			auto* Soft = G.Node<UMaterialExpressionDepthFade>();
			Soft->FadeDistanceDefault = 24.f;
			FGraph::Set(Soft->InOpacity, G.Times(T, Opacity));
			FGraph::Set(G.Out()->Opacity, { Soft });
		}
		Finish(M);
	}
	// Explosions and flames, filmed from a fluid simulation.
	for (const bool bBoom : { true, false })
	{
		UMaterial* M = Begin(bBoom ? TEXT("M_FxBoom") : TEXT("M_FxFire"));
		M->BlendMode = BLEND_AlphaComposite;
		M->SetShadingModel(MSM_Unlit);
		M->TwoSided = true;
		FGraph G(M);
		const FPin Uv = G.Uv();
		const FPin Frame = G.Number(TEXT("Frame"), 0.f);
		UTexture* Strip = Texture(bBoom ? TEXT("T_FxBoom") : TEXT("T_FxFire"));
		const FPin A = { G.Image(TEXT("Film"), Strip, G.Code(TEXT("This frame"), CMOT_Float2, FilmUv, { { TEXT("UV"), Uv }, { TEXT("Frame"), Frame }, { TEXT("Later"), G.Number(TEXT("Now"), 0.f) } }), true).Node, 5 };
		const FPin B = { G.Image(TEXT("Film"), Strip, G.Code(TEXT("Next frame"), CMOT_Float2, FilmUv, { { TEXT("UV"), Uv }, { TEXT("Frame"), Frame }, { TEXT("Later"), G.Number(TEXT("Next"), 1.f) } }), true).Node, 5 };
		const FPin Opacity = G.Number(TEXT("Opacity"), 1.f);
		auto* Soft = G.Node<UMaterialExpressionDepthFade>();
		Soft->FadeDistanceDefault = 45.f;
		Soft->OpacityDefault = 1.f;
		const FPin Near = { Soft };
		FGraph::Set(G.Out()->EmissiveColor, G.Code(TEXT("Fire and smoke"), CMOT_Float3, FilmColour, { { TEXT("A"), A }, { TEXT("B"), B }, { TEXT("Frame"), Frame }, { TEXT("Smoke"), G.Colour(TEXT("Colour"), bBoom ? FLinearColor(0.30f, 0.27f, 0.24f) : FLinearColor(0.16f, 0.15f, 0.14f)) }, { TEXT("Glow"), G.Number(TEXT("Glow"), bBoom ? 11.f : 8.f) }, { TEXT("Opacity"), Opacity }, { TEXT("Near"), Near } }));
		FGraph::Set(G.Out()->Opacity, G.Code(TEXT("Thickness"), CMOT_Float1, TEXT("return saturate(lerp(A.a, B.a, frac(Frame)) * Opacity * Near);"), { { TEXT("A"), A }, { TEXT("B"), B }, { TEXT("Frame"), Frame }, { TEXT("Opacity"), Opacity }, { TEXT("Near"), Near } }));
		Finish(M);
	}
	{
		UMaterial* M = Begin(TEXT("M_FxTracer"));
		M->BlendMode = BLEND_Additive;
		M->SetShadingModel(MSM_Unlit);
		FGraph G(M);
		FGraph::Set(G.Out()->EmissiveColor, G.Times(G.Colour(TEXT("Colour"), FLinearColor(1.f, 0.62f, 0.25f)), G.Number(TEXT("Glow"), 16.f)));
		Finish(M);
	}

	// Rain, on sheets that hang wherever there is open sky.
	{
		UMaterial* M = Begin(TEXT("M_Rain"));
		M->BlendMode = BLEND_Additive;
		M->TwoSided = true;
		M->SetShadingModel(MSM_Unlit);
		FGraph G(M);
		const FPin Fall = G.Code(TEXT("Streaks"), CMOT_Float1, TEXT("float x = Uv.x * 30.0;\n"
			"float h = frac(sin(floor(x) * 12.9898) * 43758.5453);\n"
			"float f = frac(Uv.y * (0.34 + 0.2 * h) - T * (1.6 + 0.8 * h) + h * 17.0);\n"
			"float w = (frac(x) - 0.3 - 0.4 * frac(h * 91.7)) * 7.0;\n"
			"return smoothstep(0.90, 0.99, f) * exp(-w * w) * (0.35 + 0.65 * h);"), { { TEXT("Uv"), G.Uv(1.f) }, { TEXT("T"), G.Seconds() } });
		FGraph::Set(G.Out()->EmissiveColor, G.Times(G.Colour(TEXT("Colour"), FLinearColor(0.62f, 0.68f, 0.78f)), G.Times(Fall, G.Number(TEXT("Glow"), 0.035f))));
		Finish(M);
	}

	// ---- Rain that can fall on any map while it is being played. All of it asks one small texture how high the nearest roof is: see ABWWeather.
	const TCHAR* RoofPlace = TEXT("return saturate((P.xy - Area.xy) * float2(Area.z, AreaY));");
	{
		// Streaks in a box. Each starts at its own height, falls at its own speed and comes back in at the top.
		UMaterial* M = Begin(TEXT("M_RainFall"));
		UMaterialEditingLibrary::SetBaseMaterialUsage(M, MATUSAGE_InstancedStaticMeshes);
		M->BlendMode = BLEND_Additive;
		M->TwoSided = true;
		M->SetShadingModel(MSM_Unlit);
		FGraph G(M);
		auto* Second = G.Node<UMaterialExpressionTextureCoordinate>();
		Second->CoordinateIndex = 1;
		FGraph::Set(G.Out()->WorldPositionOffset, G.Code(TEXT("Falling"), CMOT_Float3, TEXT("const float H = 1000.0;\n"
			"float Start = Base + Own.x * H;\n"
			"float Now = Base + frac((Own.x * H - T * (830.0 + 240.0 * Own.y) - Base) / H) * H;\n"
			"float Up = Now - Start;\n"
			"float2 Blown = float2(0.045, 0.028) * (P.z + Up - Base);\n"
			"return float3(Blown, Up);"), { { TEXT("P"), G.PositionBefore() }, { TEXT("Own"), { Second } }, { TEXT("T"), G.Seconds() }, { TEXT("Base"), G.Number(TEXT("Base"), 0.f) } }));
		const FPin P = G.Position();
		const FPin Roof = G.Image(TEXT("Roof"), Texture(TEXT("T_FxScorch")), G.Code(TEXT("Roof place"), CMOT_Float2, RoofPlace, { { TEXT("P"), P }, { TEXT("Area"), G.Colour(TEXT("Area"), FLinearColor(0.f, 0.f, 0.001f)) }, { TEXT("AreaY"), G.Number(TEXT("AreaY"), 0.001f) } }), true);
		FGraph::Set(G.Out()->EmissiveColor, G.Times(G.Colour(TEXT("Colour"), FLinearColor(0.80f, 0.88f, 1.f)), G.Times(G.Number(TEXT("Glow"), 0.1f), G.Code(TEXT("Streak"), CMOT_Float1, TEXT("float Side = 1.0 - abs(Uv.x * 2.0 - 1.0);\n"
			"float Length = smoothstep(0.0, 0.12, Uv.y) * (1.0 - Uv.y);\n"
			"float Range = smoothstep(50.0, 260.0, Far) * (1.0 - smoothstep(900.0, 1500.0, Far));\n"
			"return P.z > Roof.g ? Side * Length * Range * 1.6 : 0.0;"), { { TEXT("Uv"), G.Uv() }, { TEXT("P"), P }, { TEXT("Roof"), Roof }, { TEXT("Far"), { G.Node<UMaterialExpressionPixelDepth>() } } }))));
		Finish(M);
	}
	{
		// Where drops land.
		UMaterial* M = Begin(TEXT("M_RainRing"));
		UMaterialEditingLibrary::SetBaseMaterialUsage(M, MATUSAGE_InstancedStaticMeshes);
		M->BlendMode = BLEND_Additive;
		M->TwoSided = true;
		M->SetShadingModel(MSM_Unlit);
		FGraph G(M);
		FGraph::Set(G.Out()->EmissiveColor, G.Times(G.Colour(TEXT("Colour"), FLinearColor(0.80f, 0.88f, 1.f)), G.Times(G.Number(TEXT("Glow"), 0.1f), G.Code(TEXT("Ring"), CMOT_Float1, TEXT("float r = length(Uv * 2.0 - 1.0);\n"
			"float t = frac(T * 2.4 + Own);\n"
			"float ring = saturate(1.0 - abs(r - t * 0.88) / 0.11);\n"
			"return ring * ring * (1.0 - t) * (1.0 - t) * smoothstep(2200.0, 700.0, Far);"), { { TEXT("Uv"), G.Uv() }, { TEXT("T"), G.Seconds() }, { TEXT("Own"), { G.Node<UMaterialExpressionPerInstanceRandom>() } }, { TEXT("Far"), { G.Node<UMaterialExpressionPixelDepth>() } } }))));
		Finish(M);
	}
	for (const bool bShine : { false, true })
	{
		// Looking down on the whole map: whatever has sky above it goes dark, and then shiny, most of all where water would stand.
		UMaterial* M = Begin(bShine ? TEXT("M_RainShine") : TEXT("M_RainDamp"));
		M->MaterialDomain = MD_DeferredDecal;
		M->BlendMode = BLEND_Translucent;
		FGraph G(M);
		const FPin P = G.Position();
		const FPin Facing = G.Code(TEXT("Which way it faces"), CMOT_Float3, TEXT("float3 n = normalize(cross(ddx(P), ddy(P)));\nreturn dot(n, V) < 0.0 ? -n : n;"), { { TEXT("P"), P }, { TEXT("V"), G.ToCamera() } });
		// A little way out from a wall, and with a ragged edge under anything overhanging.
		const FPin Gr = G.Image(TEXT("Grunge"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Grunge place"), CMOT_Float2, TEXT("return P.xy / 830.0;"), { { TEXT("P"), P } }));
		const FPin Out = G.Code(TEXT("Beside it"), CMOT_Float3, TEXT("return P + float3(N.xy * 55.0 + (Gr.rg - 0.5) * 70.0, 0.0);"), { { TEXT("P"), P }, { TEXT("N"), Facing }, { TEXT("Gr"), Gr } });
		const FPin Roof = G.Image(TEXT("Roof"), Texture(TEXT("T_FxScorch")), G.Code(TEXT("Roof place"), CMOT_Float2, RoofPlace, { { TEXT("P"), Out }, { TEXT("Area"), G.Colour(TEXT("Area"), FLinearColor(0.f, 0.f, 0.001f)) }, { TEXT("AreaY"), G.Number(TEXT("AreaY"), 0.001f) } }), true);
		const FPin Wetness = G.Code(TEXT("Wet, flat and standing water"), CMOT_Float3, TEXT("float sky = P.z > Roof.r - 35.0 ? 1.0 : 0.0;\n"
			"float level = smoothstep(0.72, 0.94, N.z);\n"
			"float pool = level * smoothstep(0.575, 0.635, Gr.r * 0.65 + Gr.g * 0.35);\n"
			"return float3(sky, level, pool);"), { { TEXT("P"), P }, { TEXT("Roof"), Roof }, { TEXT("N"), Facing }, { TEXT("Gr"), Gr } });
		if (bShine)
		{
			// Damp ground stays just rough enough that it needs no traced reflections of its own. Only the pools do.
			FGraph::Set(G.Out()->Roughness, G.Code(TEXT("Shine"), CMOT_Float1, TEXT("return lerp(0.43, 0.06, W.z);"), { { TEXT("W"), Wetness } }));
			FGraph::Set(G.Out()->Opacity, G.Code(TEXT("Where"), CMOT_Float1, TEXT("return W.x * lerp(0.45, lerp(0.8, 0.97, W.z), W.y);"), { { TEXT("W"), Wetness } }));
		}
		else
		{
			FGraph::Set(G.Out()->BaseColor, G.Colour(TEXT("Tint"), FLinearColor(0.012f, 0.013f, 0.014f)));
			FGraph::Set(G.Out()->Opacity, G.Code(TEXT("Where"), CMOT_Float1, TEXT("return W.x * lerp(0.20, lerp(0.38, 0.56, W.z), W.y);"), { { TEXT("W"), Wetness } }));
		}
		Finish(M);
	}

	// Clear glass: faint in the middle, brighter at a slant, and lit well enough to catch reflections.
	{
		UMaterial* M = Begin(TEXT("M_Pane"));
		M->BlendMode = BLEND_Translucent;
		M->TranslucencyLightingMode = TLM_SurfacePerPixelLighting;
		FGraph G(M);
		FGraph::Set(G.Out()->BaseColor, G.Colour(TEXT("Tint"), FLinearColor(0.6f, 0.7f, 0.7f)));
		FGraph::Set(G.Out()->Roughness, G.Number(TEXT("Roughness"), 0.03f));
		FGraph::Set(G.Out()->Specular, G.Number(TEXT("Specular"), 0.6f));
		FGraph::Set(G.Out()->Opacity, G.Code(TEXT("Clear in front, brighter at a slant"), CMOT_Float1,
			TEXT("float f = 1.0 - saturate(abs(dot(normalize(V), normalize(N))));\nreturn saturate(O + 0.42 * f * f * f * f);"),
			{ { TEXT("V"), G.ToCamera() }, { TEXT("N"), G.Up() }, { TEXT("O"), G.Number(TEXT("Opacity"), 0.07f) } }));
		Finish(M);
	}

	// The edge of the safe ground in a battle royale: plain to see from across the map, and something to see through from close to.
	{
		UMaterial* M = Begin(TEXT("M_RingWall"));
		M->BlendMode = BLEND_Translucent;
		M->TwoSided = true;
		M->SetShadingModel(MSM_Unlit);
		FGraph G(M);
		const FPin P = G.Position();
		const FPin Gr = G.Image(TEXT("Grunge"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Rising"), CMOT_Float2, TEXT("return float2((P.x + P.y) / 2300.0, P.z / 3100.0 - T * 0.03);"), { { TEXT("P"), P }, { TEXT("T"), G.Seconds() } }));
		const FPin Shape = G.Code(TEXT("Thick at the foot, gone by the top"), CMOT_Float2, TEXT("float high = saturate(1.0 - P.z / 12000.0);\n"
			"float streak = smoothstep(0.38, 0.72, Gr.r * 0.55 + Gr.g * 0.45);\n"
			"float band = smoothstep(0.90, 1.0, frac(P.z / 620.0 - T * 0.12));\n"
			"float beside = smoothstep(60.0, 700.0, Far);\n"
			"return float2(0.55 + 0.75 * streak + 0.6 * band, high * high * (0.13 + 0.30 * streak + 0.16 * band) * beside);"),
			{ { TEXT("P"), P }, { TEXT("Gr"), Gr }, { TEXT("T"), G.Seconds() }, { TEXT("Far"), { G.Node<UMaterialExpressionPixelDepth>() } } });
		FGraph::Set(G.Out()->EmissiveColor, G.Times(G.Colour(TEXT("Colour"), FLinearColor(1.f, 0.30f, 0.045f)), G.Times(G.Number(TEXT("Glow"), 2.2f), G.Code(TEXT("Bright"), CMOT_Float1, TEXT("return S.x;"), { { TEXT("S"), Shape } }))));
		FGraph::Set(G.Out()->Opacity, G.Code(TEXT("Solid"), CMOT_Float1, TEXT("return S.y;"), { { TEXT("S"), Shape } }));
		Finish(M);
	}

	// Decals.
	{
		UMaterial* M = Begin(TEXT("M_BulletHole"));
		M->MaterialDomain = MD_DeferredDecal;
		M->BlendMode = BLEND_Translucent;
		FGraph G(M);
		const FPin Uv = G.Uv();
		const FPin C = G.Image(TEXT("Colour"), Texture(TEXT("T_BulletHole_BC")), Uv, true);
		FGraph::Set(G.Out()->BaseColor, C);
		FGraph::Set(G.Out()->Opacity, { C.Node, 4 });
		FGraph::Set(G.Out()->Normal, G.Image(TEXT("Normal"), Texture(TEXT("T_BulletHole_N")), Uv, true));
		FGraph::Set(G.Out()->Roughness, G.Number(TEXT("Roughness"), 0.8f));
		Finish(M);
	}
	{
		UMaterial* M = Begin(TEXT("M_Scorch"));
		M->MaterialDomain = MD_DeferredDecal;
		M->BlendMode = BLEND_Translucent;
		FGraph G(M);
		const FPin T = { G.Image(TEXT("Shape"), Texture(TEXT("T_FxScorch")), G.Uv(), true).Node, 1 };
		FGraph::Set(G.Out()->BaseColor, G.Colour(TEXT("Tint"), FLinearColor(0.010f, 0.009f, 0.008f)));
		FGraph::Set(G.Out()->Roughness, G.Number(TEXT("Roughness"), 0.95f));
		FGraph::Set(G.Out()->Opacity, G.Times(T, G.Number(TEXT("Strength"), 0.94f)));
		Finish(M);
	}
	{
		UMaterial* M = Begin(TEXT("M_Stencil"));
		M->MaterialDomain = MD_DeferredDecal;
		M->BlendMode = BLEND_Translucent;
		FGraph G(M);
		const FPin T = G.Image(TEXT("Shape"), Texture(TEXT("D_Keep")), G.Uv(), true);
		const FPin Gr = G.Image(TEXT("Grunge"), Texture(TEXT("T_Grunge")), G.Code(TEXT("Wear position"), CMOT_Float2, TEXT("return float2(P.x + P.z, P.y - P.z * 0.6) / 210.0;"), { { TEXT("P"), G.Position() } }));
		FGraph::Set(G.Out()->BaseColor, G.Colour(TEXT("Tint"), FLinearColor(0.7f, 0.7f, 0.68f)));
		FGraph::Set(G.Out()->Roughness, G.Number(TEXT("Roughness"), 0.6f));
		FGraph::Set(G.Out()->Opacity, G.Code(TEXT("Worn paint"), CMOT_Float1, TEXT("float w = smoothstep(0.5, 0.8, Gr.b * 0.6 + Gr.g * 0.5);\nreturn T * (1.0 - w * 0.7) * 0.9;"), { { TEXT("T"), { T.Node, 1 } }, { TEXT("Gr"), Gr } }));
		Finish(M);
	}

	// Variations --------------------------------------------------------------------------------------------

	auto Grey = [](float V) { return FLinearColor(V, V, V); };
	auto Set = [](const TCHAR* Base) { const FString T = FString(TEXT("T_")) + Base; return TMap<FString, FString>{ { TEXT("Colour"), T + TEXT("_BC") }, { TEXT("ORM"), T + TEXT("_ORM") }, { TEXT("Normal"), T + TEXT("_N") } }; };
	auto Scan = [this](const TCHAR* Base, const FLinearColor& C) { const float* Gain = ScanGain.Find(Base); const float K = Gain ? *Gain : 1.f; return FLinearColor(C.R * K, C.G * K, C.B * K); };

	// The same things look different in a wet harbour and a dry town, so shared ones come in two weathers.
	const FLinearColor DesertDirt(0.33f, 0.235f, 0.145f);
	struct FLook { const TCHAR* Name; const TCHAR* Texture; float Tile; FLinearColor Tint; float Rough; float Rust; float Grime; float Wet; };
	const FLook Shared[] = {
		{ TEXT("Wood"),     TEXT("Wood"),     0.7f, FLinearColor::White,                 1.f,  0.f,   1.f,  0.5f },
		{ TEXT("Concrete"), TEXT("Concrete"), 0.5f, Grey(1.05f),                         1.f,  0.f,   1.1f, 0.35f },
		{ TEXT("Steel"),    TEXT("Steel"),    0.8f, FLinearColor::White,                 1.f,  0.55f, 1.f,  0.35f },
		{ TEXT("Rubber"),   TEXT("Paint"),    1.f,  FLinearColor(0.022f, 0.022f, 0.023f), 1.5f, 0.f,   0.8f, 0.35f },
		{ TEXT("Cladding"), TEXT("Paint"),    0.4f, FLinearColor(0.30f, 0.34f, 0.36f),    1.f,  0.7f,  1.f,  0.35f },
		{ TEXT("Fabric"),   TEXT("Paint"),    2.f,  FLinearColor(0.36f, 0.34f, 0.29f),    1.7f, 0.f,   1.f,  0.35f },
		{ TEXT("Plastic"),  TEXT("Paint"),    1.f,  FLinearColor(0.62f, 0.13f, 0.02f),    1.f,  0.f,   0.6f, 0.35f },
		{ TEXT("Dark"),     TEXT("Paint"),    0.6f, FLinearColor(0.035f, 0.037f, 0.04f),  1.f,  0.35f, 1.f,  0.35f },
		{ TEXT("Hull"),     TEXT("Paint"),    0.3f, FLinearColor(0.035f, 0.05f, 0.09f),   1.f,  0.6f,  1.f,  0.35f },
	};
	for (const FLook& L : Shared)
	{
		const TCHAR* Master = L.Rust > 0.f ? TEXT("M_Surface") : TEXT("M_SurfaceClean");
		TMap<FString, float> Wet = { { TEXT("Tile"), L.Tile }, { TEXT("Roughness"), L.Rough }, { TEXT("Grime"), L.Grime }, { TEXT("Wet"), L.Wet } };
		if (L.Rust > 0.f) { Wet.Add(TEXT("Rust"), L.Rust); }
		TMap<FString, float> Dry = Wet;
		Dry[TEXT("Wet")] = 0.f;
		Dry.Add(TEXT("Dust"), 0.5f);
		const FString Name = FString(TEXT("MI_")) + L.Name;
		const bool bCloth = !FCString::Strcmp(L.Name, TEXT("Fabric"));
		Instance(Name, Master, Wet, { { TEXT("Tint"), Scan(L.Texture, L.Tint) } }, Set(L.Texture));
		Instance(Name + TEXT("_Dry"), Master, Dry, { { TEXT("Tint"), Scan(L.Texture, bCloth ? FLinearColor(0.40f, 0.33f, 0.23f) : L.Tint) }, { TEXT("Dirt"), DesertDirt } }, Set(L.Texture));
	}

	// Only found in the desert. The last number is how much dust lies on it.
	const FLook Desert[] = {
		{ TEXT("Rock"),       TEXT("Rock"),     0.9f, FLinearColor::White,                 1.f,  0.f,   0.7f, 0.35f },
		{ TEXT("RockFar"),    TEXT("Rock"),     1.f,  FLinearColor(1.05f, 0.98f, 0.92f),   1.f,  0.f,   0.4f, 0.f },
		{ TEXT("Bark"),       TEXT("Wood"),     0.8f, FLinearColor(0.80f, 0.66f, 0.52f),   1.f,  0.f,   1.f,  0.2f },
		{ TEXT("Brick"),      TEXT("Plaster"),  1.f,  FLinearColor(0.62f, 0.44f, 0.32f),   1.f,  0.f,   1.f,  0.55f },
		{ TEXT("Clay"),       TEXT("Concrete"), 1.2f, FLinearColor(1.35f, 0.55f, 0.28f),   0.8f, 0.f,   0.8f, 0.55f },
		{ TEXT("FruitA"),     TEXT("Paint"),    2.f,  FLinearColor(0.55f, 0.20f, 0.02f),   0.8f, 0.f,   0.2f, 0.1f },
		{ TEXT("FruitB"),     TEXT("Paint"),    2.f,  FLinearColor(0.40f, 0.33f, 0.06f),   0.8f, 0.f,   0.2f, 0.1f },
		{ TEXT("Plastic2"),   TEXT("Paint"),    1.f,  FLinearColor(0.05f, 0.10f, 0.15f),   1.f,  0.f,   0.7f, 0.55f },
		{ TEXT("PaintRust"),  TEXT("Paint"),    0.5f, FLinearColor(0.33f, 0.27f, 0.20f),   1.f,  0.9f,  1.f,  0.55f },
		{ TEXT("White"),      TEXT("Paint"),    0.6f, FLinearColor(0.66f, 0.63f, 0.57f),   1.f,  0.25f, 1.f,  0.55f },
		{ TEXT("SignShop"),   TEXT("Paint"),    0.6f, FLinearColor(0.07f, 0.15f, 0.085f),  1.f,  0.35f, 1.f,  0.55f },
		{ TEXT("SignGarage"), TEXT("Paint"),    0.6f, FLinearColor(0.17f, 0.045f, 0.03f),  1.f,  0.4f,  1.f,  0.55f },
		{ TEXT("SignFuel"),   TEXT("Paint"),    0.6f, FLinearColor(0.62f, 0.58f, 0.50f),   1.f,  0.3f,  1.f,  0.55f },
		{ TEXT("TrimRed"),    TEXT("Paint"),    0.8f, FLinearColor(0.30f, 0.05f, 0.032f),  1.f,  0.5f,  1.f,  0.55f },
		{ TEXT("TrimBlue"),   TEXT("Wood"),     0.9f, FLinearColor(0.22f, 0.75f, 1.15f),   1.f,  0.f,   0.7f, 0.45f },
		{ TEXT("TrimGreen"),  TEXT("Wood"),     0.9f, FLinearColor(0.35f, 0.85f, 0.55f),   1.f,  0.f,   0.7f, 0.45f },
		{ TEXT("TrimBrown"),  TEXT("Wood"),     0.9f, FLinearColor(0.62f, 0.42f, 0.30f),   1.f,  0.f,   0.7f, 0.45f },
	};
	for (const FLook& L : Desert)
	{
		TMap<FString, float> Dry = { { TEXT("Tile"), L.Tile }, { TEXT("Roughness"), L.Rough }, { TEXT("Grime"), L.Grime }, { TEXT("Wet"), 0.f }, { TEXT("Dust"), L.Wet } };
		if (L.Rust > 0.f) { Dry.Add(TEXT("Rust"), L.Rust); }
		Instance(FString(TEXT("MI_")) + L.Name, L.Rust > 0.f ? TEXT("M_Surface") : TEXT("M_SurfaceClean"), Dry, { { TEXT("Tint"), Scan(L.Texture, L.Tint) }, { TEXT("Dirt"), DesertDirt } }, Set(L.Texture));
	}
	for (const TPair<const TCHAR*, FLinearColor>& L : {
		TPair<const TCHAR*, FLinearColor>(TEXT("Palm"), FLinearColor(0.085f, 0.125f, 0.03f)), TPair<const TCHAR*, FLinearColor>(TEXT("PalmDead"), FLinearColor(0.27f, 0.185f, 0.085f)),
		TPair<const TCHAR*, FLinearColor>(TEXT("Scrub"), FLinearColor(0.21f, 0.18f, 0.085f)), TPair<const TCHAR*, FLinearColor>(TEXT("ClothRed"), FLinearColor(0.36f, 0.065f, 0.035f)),
		TPair<const TCHAR*, FLinearColor>(TEXT("ClothGreen"), FLinearColor(0.10f, 0.20f, 0.115f)), TPair<const TCHAR*, FLinearColor>(TEXT("ClothBlue"), FLinearColor(0.05f, 0.13f, 0.24f)) })
	{
		Instance(FString(TEXT("MI_")) + L.Key, TEXT("M_Thin"), {}, { { TEXT("Tint"), L.Value } }, {});
	}
	Instance(TEXT("MI_Sand"), TEXT("M_Sand"), {}, { { TEXT("Tint"), Scan(TEXT("Sand"), FLinearColor::White) } }, Set(TEXT("Sand")));
	Instance(TEXT("MI_SkyDesert"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.05f } }, {}, { { TEXT("Sky"), TEXT("T_SkyDesert") } });
	Instance(TEXT("MI_SkyVillage"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.05f } }, {}, { { TEXT("Sky"), TEXT("T_SkyVillage") } });
	Instance(TEXT("MI_SkyAir"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.f } }, {}, { { TEXT("Sky"), TEXT("T_SkyAir") } });
	Instance(TEXT("MI_SkyNight"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.f } }, {}, { { TEXT("Sky"), TEXT("T_SkyNight") } });
	Instance(TEXT("MI_SkySuburb"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.05f } }, {}, { { TEXT("Sky"), TEXT("T_SkySuburb") } });
	Instance(TEXT("MI_SkyDusk"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.f } }, {}, { { TEXT("Sky"), TEXT("T_SkyDusk") } });
	Instance(TEXT("MI_SkySunset"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.f } }, {}, { { TEXT("Sky"), TEXT("T_SkySunset") } });
	Instance(TEXT("MI_SkyStorm"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.f } }, {}, { { TEXT("Sky"), TEXT("T_SkyStorm") } });
	Instance(TEXT("MI_SkyTower"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.f } }, {}, { { TEXT("Sky"), TEXT("T_SkyTower") } });
	Instance(TEXT("MI_SkyRail"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.f } }, {}, { { TEXT("Sky"), TEXT("T_SkyRail") } });
	Instance(TEXT("MI_SkyZone"), TEXT("M_Sky"), { { TEXT("Brightness"), 1.f } }, {}, { { TEXT("Sky"), TEXT("T_SkyZone") } });
	Instance(TEXT("MI_Rain"), TEXT("M_Rain"), {}, {}, {});
	Instance(TEXT("MI_RoadWet"), TEXT("M_Ground"), { { TEXT("Size"), 300.f }, { TEXT("Damp"), 1.f }, { TEXT("Joints"), 0.f } }, { { TEXT("Tint"), Scan(TEXT("Asphalt"), FLinearColor(0.70f, 0.70f, 0.72f)) } }, Set(TEXT("Asphalt")));

	// Limestone country and the airfield. The last number is how damp the tops of things are.
	const FLook Shire[] = {
		{ TEXT("Stone"),       TEXT("Stone"),     0.8333f, FLinearColor(1.08f, 1.f, 0.90f),     1.f,  0.f, 1.f,  0.1f },
		{ TEXT("DryStone"),    TEXT("DryStone"),  1.25f,   FLinearColor(1.05f, 1.f, 0.94f),     1.f,  0.f, 1.f,  0.1f },
		{ TEXT("Slates"),      TEXT("StoneRoof"), 0.8333f, FLinearColor::White,                 1.f,  0.f, 0.5f, 0.1f },
		{ TEXT("Ashlar"),      TEXT("Dressed"),  0.9f, FLinearColor(1.0f, 0.80f, 0.52f),   1.f,  0.f, 0.9f, 0.1f },
		{ TEXT("Flags"),       TEXT("Dressed"),  0.6f, FLinearColor(0.80f, 0.68f, 0.49f),   0.75f, 0.f, 1.f, 0.f },
		{ TEXT("Lime"),        TEXT("Dressed"),  0.7f, FLinearColor(1.28f, 1.22f, 1.08f),    1.1f, 0.f, 0.5f, 0.f },
		{ TEXT("Beam"),        TEXT("Wood"),      0.7f,    FLinearColor(0.34f, 0.25f, 0.18f),   1.f,  0.f, 0.8f, 0.f },
		{ TEXT("BrassOld"),    TEXT("Steel"),     0.8f,    FLinearColor(1.6f, 1.1f, 0.5f),      1.f,  0.f, 0.5f, 0.f },
		{ TEXT("FrameCream"),  TEXT("Paint"),     0.8f,    FLinearColor(0.70f, 0.65f, 0.52f),   0.85f, 0.f, 0.6f, 0.1f },
		{ TEXT("FrameWhite"),  TEXT("Paint"),     0.8f,    FLinearColor(0.80f, 0.79f, 0.75f),   0.85f, 0.f, 0.6f, 0.1f },
		{ TEXT("DoorSage"),    TEXT("Paint"),     0.8f,    FLinearColor(0.20f, 0.25f, 0.17f),   0.8f, 0.f, 0.6f, 0.1f },
		{ TEXT("DoorBlue"),    TEXT("Paint"),     0.8f,    FLinearColor(0.045f, 0.10f, 0.17f),  0.8f, 0.f, 0.6f, 0.1f },
		{ TEXT("DoorRed"),     TEXT("Paint"),     0.8f,    FLinearColor(0.26f, 0.035f, 0.028f), 0.8f, 0.f, 0.6f, 0.1f },
		{ TEXT("DoorBrown"),   TEXT("Wood"),      0.8f,    FLinearColor(0.60f, 0.42f, 0.28f),   0.9f, 0.f, 0.6f, 0.1f },
		{ TEXT("DoorBlack"),   TEXT("Paint"),     0.8f,    FLinearColor(0.03f, 0.03f, 0.032f),  0.6f, 0.f, 0.4f, 0.1f },
		{ TEXT("SignPub"),     TEXT("Paint"),     0.6f,    FLinearColor(0.03f, 0.055f, 0.045f), 0.8f, 0.f, 0.5f, 0.1f },
		{ TEXT("SignTea"),     TEXT("Paint"),     0.6f,    FLinearColor(0.16f, 0.22f, 0.20f),   0.8f, 0.f, 0.5f, 0.1f },
		{ TEXT("Hay"),         TEXT("Gravel"),    2.5f,    FLinearColor(1.25f, 1.05f, 0.62f),   1.f,  0.f, 0.6f, 0.f },
		{ TEXT("GraveStone"),  TEXT("Dressed"),  1.f, FLinearColor(0.62f, 0.60f, 0.50f),    1.1f, 0.f, 1.4f, 0.1f },
		{ TEXT("BinGreen"),    TEXT("Paint"),     1.f,     FLinearColor(0.03f, 0.055f, 0.035f), 1.f,  0.f, 0.7f, 0.1f },
		{ TEXT("Soil"),        TEXT("Gravel"),    2.f,     FLinearColor(0.20f, 0.18f, 0.15f),   1.f,  0.f, 1.f,  0.2f },
		{ TEXT("HedgeIn"),     TEXT("Paint"),     1.f,     FLinearColor(0.012f, 0.017f, 0.007f), 1.6f, 0.f, 0.3f, 0.f },
		{ TEXT("TreeBark"),    TEXT("Bark"),      2.f,     FLinearColor::White,                 1.f,  0.f, 1.f,  0.f },
		{ TEXT("Asphalt"),     TEXT("Asphalt"),   0.6667f, FLinearColor(1.1f, 1.1f, 1.1f),      1.f,  0.f, 0.f,  0.25f },
		{ TEXT("Gravel"),      TEXT("Gravel"),    1.6667f, FLinearColor::White,                 1.f,  0.f, 0.4f, 0.1f },
		{ TEXT("Render"),      TEXT("Dressed"),  0.7f, FLinearColor(1.12f, 1.12f, 1.10f),     1.f,  0.f, 0.7f, 0.1f },
		{ TEXT("Panel"),       TEXT("Paint"),     0.35f,   FLinearColor(0.50f, 0.53f, 0.55f),   0.8f, 0.f, 0.8f, 0.1f },
		{ TEXT("PanelDark"),   TEXT("Paint"),     0.35f,   FLinearColor(0.060f, 0.068f, 0.075f), 0.8f, 0.f, 0.7f, 0.1f },
		{ TEXT("PanelBlue"),   TEXT("Paint"),     0.35f,   FLinearColor(0.035f, 0.11f, 0.19f),  0.8f, 0.f, 0.7f, 0.1f },
		{ TEXT("HangarFloor"), TEXT("Concrete"),  0.4f,    FLinearColor(1.35f, 1.35f, 1.38f),   0.38f, 0.f, 0.8f, 0.f },
		{ TEXT("Carton"),      TEXT("Paint"),     1.f,     FLinearColor(0.42f, 0.29f, 0.17f),   1.5f, 0.f, 0.7f, 0.f },
		{ TEXT("Carpet"),      TEXT("Paint"),     1.f,    FLinearColor(0.05f, 0.075f, 0.11f),  1.6f, 0.f, 0.3f, 0.f },
	};
	for (const FLook& L : Shire)
	{
		Instance(FString(TEXT("MI_")) + L.Name, TEXT("M_SurfaceClean"), { { TEXT("Tile"), L.Tile }, { TEXT("Roughness"), L.Rough }, { TEXT("Grime"), L.Grime }, { TEXT("Wet"), L.Wet } }, { { TEXT("Tint"), Scan(L.Texture, L.Tint) } }, Set(L.Texture));
	}
	// Downloaded gravel is photographed three metres wide; the bundled picture covers just over one.
	const TMap<FString, float> Ways = { { TEXT("PathSize"), ScanGain.Contains(TEXT("Gravel")) ? 300.f : 120.f }, { TEXT("PathGain"), ScanGain.FindRef(TEXT("Gravel"), 1.f) }, { TEXT("RoadGain"), ScanGain.FindRef(TEXT("Asphalt"), 1.f) } };
	Instance(TEXT("MI_Land"), TEXT("M_Land"), Ways, { { TEXT("Tint"), Scan(TEXT("Turf"), FLinearColor::White) } }, {});
	Instance(TEXT("MI_LandDry"), TEXT("M_Land"), Ways, { { TEXT("Tint"), Scan(TEXT("Turf"), FLinearColor(1.15f, 1.02f, 0.92f)) } }, {});
	Instance(TEXT("MI_Apron"), TEXT("M_Ground"), { { TEXT("Size"), 600.f }, { TEXT("Damp"), 0.45f } }, { { TEXT("Tint"), FLinearColor(0.72f, 0.74f, 0.77f) } }, Set(TEXT("Dressed")));
	Instance(TEXT("MI_Stream"), TEXT("M_Water"), { { TEXT("Size"), 0.22f }, { TEXT("Roughness"), 0.045f }, { TEXT("Specular"), 0.30f } }, { { TEXT("Tint"), FLinearColor(0.022f, 0.030f, 0.018f) } }, {});
	Instance(TEXT("MI_Window"), TEXT("M_Window"), {}, {}, {});
	Instance(TEXT("MI_Glazing"), TEXT("M_Window"), { { TEXT("Warp"), 0.007f }, { TEXT("WaveSize"), 0.12f } }, { { TEXT("Tint"), FLinearColor(0.010f, 0.018f, 0.022f) } }, {});
	Instance(TEXT("MI_CarGlass"), TEXT("M_Window"), { { TEXT("Warp"), 0.003f } }, { { TEXT("Tint"), FLinearColor(0.008f, 0.010f, 0.011f) } }, {});
	Instance(TEXT("MI_ClothOrange"), TEXT("M_Thin"), {}, { { TEXT("Tint"), FLinearColor(0.70f, 0.16f, 0.02f) } }, {});
	Instance(TEXT("MI_ClothCream"), TEXT("M_Thin"), {}, { { TEXT("Tint"), FLinearColor(0.62f, 0.55f, 0.42f) } }, {});

	// Plants. The two colours are blended by chance; the number is how far the wind moves them.
	struct FPlant { const TCHAR* Name; FLinearColor A; FLinearColor B; float Sway; };
	for (const FPlant& P : {
		FPlant{ TEXT("Ivy"), FLinearColor(0.028f, 0.058f, 0.013f), FLinearColor(0.060f, 0.098f, 0.022f), 0.8f }, FPlant{ TEXT("Leaf"), FLinearColor(0.048f, 0.092f, 0.017f), FLinearColor(0.105f, 0.150f, 0.032f), 3.f },
		FPlant{ TEXT("LeafDark"), FLinearColor(0.026f, 0.056f, 0.013f), FLinearColor(0.055f, 0.090f, 0.022f), 3.f }, FPlant{ TEXT("LeafLight"), FLinearColor(0.085f, 0.135f, 0.027f), FLinearColor(0.150f, 0.190f, 0.045f), 3.5f },
		FPlant{ TEXT("Hedge"), FLinearColor(0.030f, 0.062f, 0.013f), FLinearColor(0.068f, 0.108f, 0.024f), 1.f }, FPlant{ TEXT("Needle"), FLinearColor(0.014f, 0.031f, 0.012f), FLinearColor(0.030f, 0.052f, 0.019f), 1.5f },
		FPlant{ TEXT("Wisteria"), FLinearColor(0.27f, 0.19f, 0.46f), FLinearColor(0.44f, 0.35f, 0.62f), 1.2f }, FPlant{ TEXT("Lavender"), FLinearColor(0.17f, 0.12f, 0.36f), FLinearColor(0.30f, 0.22f, 0.50f), 3.f },
		FPlant{ TEXT("Rose"), FLinearColor(0.50f, 0.07f, 0.09f), FLinearColor(0.72f, 0.30f, 0.30f), 1.f }, FPlant{ TEXT("Daisy"), FLinearColor(0.80f, 0.79f, 0.72f), FLinearColor(0.78f, 0.62f, 0.20f), 5.f },
		FPlant{ TEXT("Blade"), FLinearColor(0.058f, 0.105f, 0.022f), FLinearColor(0.140f, 0.170f, 0.052f), 7.f }, FPlant{ TEXT("BladeDry"), FLinearColor(0.13f, 0.14f, 0.045f), FLinearColor(0.30f, 0.25f, 0.115f), 7.f } })
	{
		Instance(FString(TEXT("MI_")) + P.Name, TEXT("M_Grow"), { { TEXT("Sway"), P.Sway } }, { { TEXT("Tint"), P.A }, { TEXT("Tint2"), P.B } }, {});
	}

	// Paintwork. A car takes its colour from the map.
	struct FCoat { const TCHAR* Name; FLinearColor Tint; float Metal; float Grime; float Shine; };
	for (const FCoat& C : {
		FCoat{ TEXT("AirWhite"), FLinearColor(0.78f, 0.79f, 0.80f), 0.f, 0.15f, 0.05f }, FCoat{ TEXT("AirTail"), FLinearColor(0.02f, 0.09f, 0.16f), 0.f, 0.1f, 0.04f }, FCoat{ TEXT("AirTrim"), FLinearColor(0.62f, 0.20f, 0.03f), 0.f, 0.1f, 0.04f },
		FCoat{ TEXT("ApronWhite"), FLinearColor(0.70f, 0.70f, 0.68f), 0.f, 0.7f, 0.10f }, FCoat{ TEXT("ApronYellow"), FLinearColor(0.70f, 0.38f, 0.02f), 0.f, 0.8f, 0.14f }, FCoat{ TEXT("ApronBlue"), FLinearColor(0.03f, 0.10f, 0.22f), 0.f, 0.9f, 0.16f },
		FCoat{ TEXT("FireRed"), FLinearColor(0.42f, 0.018f, 0.013f), 0.f, 0.35f, 0.05f }, FCoat{ TEXT("TractorPaint"), FLinearColor(0.15f, 0.040f, 0.026f), 0.f, 1.3f, 0.16f },
		FCoat{ TEXT("TugPaint"), FLinearColor(0.64f, 0.31f, 0.02f), 0.f, 0.8f, 0.14f }, FCoat{ TEXT("TugPaint_0"), FLinearColor(0.64f, 0.31f, 0.02f), 0.f, 0.8f, 0.14f }, FCoat{ TEXT("TugPaint_1"), FLinearColor(0.62f, 0.62f, 0.60f), 0.f, 0.8f, 0.14f }, FCoat{ TEXT("TugPaint_2"), FLinearColor(0.035f, 0.12f, 0.25f), 0.f, 0.8f, 0.14f } })
	{
		Instance(FString(TEXT("MI_")) + C.Name, TEXT("M_CarPaint"), { { TEXT("Metal"), C.Metal }, { TEXT("Grime"), C.Grime }, { TEXT("Dust"), C.Grime * 0.12f }, { TEXT("Shine"), C.Shine } }, { { TEXT("Tint"), C.Tint } }, {});
	}
	const TArray<TSharedPtr<FJsonValue>>& CarPaints = List(TEXT("carpaints"));
	for (int32 i = 0; i <= CarPaints.Num(); ++i)
	{
		FLinearColor C(0.20f, 0.20f, 0.21f);
		if (i < CarPaints.Num()) { const TArray<TSharedPtr<FJsonValue>>& V = CarPaints[i]->AsArray(); C = FLinearColor(V[0]->AsNumber(), V[1]->AsNumber(), V[2]->AsNumber()); }
		Instance(TEXT("MI_CarPaint") + (i < CarPaints.Num() ? FString::Printf(TEXT("_%d"), i) : FString()), TEXT("M_CarPaint"), { { TEXT("Metal"), 0.4f }, { TEXT("Grime"), 0.55f } }, { { TEXT("Tint"), C } }, {});
	}
	struct FPart { const TCHAR* Name; FLinearColor Tint; float Rough; float Metal; FLinearColor Glow; };
	const FLinearColor Dark = FLinearColor::Black;
	for (const FPart& P : {
		FPart{ TEXT("Alloy"), FLinearColor(0.45f, 0.45f, 0.46f), 0.28f, 1.f, Dark }, FPart{ TEXT("Trim"), FLinearColor(0.030f, 0.031f, 0.033f), 0.55f, 0.f, Dark }, FPart{ TEXT("Chrome"), FLinearColor(0.62f, 0.62f, 0.62f), 0.12f, 1.f, Dark },
		FPart{ TEXT("HeadLamp"), FLinearColor(0.66f, 0.68f, 0.70f), 0.06f, 0.6f, Dark }, FPart{ TEXT("TailLamp"), FLinearColor(0.33f, 0.012f, 0.010f), 0.10f, 0.f, FLinearColor(0.06f, 0.001f, 0.001f) }, FPart{ TEXT("Amber"), FLinearColor(0.75f, 0.27f, 0.01f), 0.15f, 0.f, FLinearColor(0.5f, 0.16f, 0.005f) },
		FPart{ TEXT("BlueLamp"), FLinearColor(0.02f, 0.08f, 0.55f), 0.12f, 0.f, FLinearColor(0.01f, 0.05f, 0.4f) }, FPart{ TEXT("PlateWhite"), FLinearColor(0.72f, 0.72f, 0.69f), 0.35f, 0.f, Dark }, FPart{ TEXT("PlateYellow"), FLinearColor(0.72f, 0.48f, 0.02f), 0.35f, 0.f, Dark },
		FPart{ TEXT("TankSteel"), FLinearColor(0.52f, 0.53f, 0.54f), 0.30f, 0.95f, Dark }, FPart{ TEXT("TractorRim"), FLinearColor(0.40f, 0.40f, 0.38f), 0.5f, 0.f, Dark }, FPart{ TEXT("CaseA"), FLinearColor(0.05f, 0.07f, 0.12f), 0.5f, 0.f, Dark },
		FPart{ TEXT("CaseB"), FLinearColor(0.22f, 0.03f, 0.03f), 0.45f, 0.f, Dark }, FPart{ TEXT("CaseC"), FLinearColor(0.10f, 0.10f, 0.11f), 0.6f, 0.f, Dark }, FPart{ TEXT("CaseD"), FLinearColor(0.06f, 0.14f, 0.12f), 0.5f, 0.f, Dark },
		FPart{ TEXT("SignGlow"), FLinearColor(0.75f, 0.5f, 0.05f), 0.4f, 0.f, FLinearColor(1.6f, 1.0f, 0.08f) }, FPart{ TEXT("SignDark"), FLinearColor(0.012f, 0.012f, 0.013f), 0.4f, 0.f, Dark }, FPart{ TEXT("Orange"), FLinearColor(0.68f, 0.14f, 0.012f), 0.55f, 0.f, Dark } })
	{
		Instance(FString(TEXT("MI_")) + P.Name, TEXT("M_Flat"), { { TEXT("Roughness"), P.Rough }, { TEXT("Metal"), P.Metal } }, { { TEXT("Tint"), P.Tint }, { TEXT("Glow"), P.Glow } }, {});
	}

	// Quad bikes.
	const FLook Bike[] = {
		{ TEXT("QuadDark"),   TEXT("Paint"), 1.f,  FLinearColor(0.026f, 0.026f, 0.027f), 1.1f, 0.f, 0.8f, 0.25f },
		{ TEXT("QuadMetal"),  TEXT("Steel"), 1.4f, FLinearColor(1.1f, 1.1f, 1.08f),      0.9f, 0.f, 0.6f, 0.15f },
		{ TEXT("QuadRubber"), TEXT("Paint"), 1.2f, FLinearColor(0.024f, 0.023f, 0.022f), 1.8f, 0.f, 1.2f, 0.35f },
		{ TEXT("QuadSeat"),   TEXT("Paint"), 2.f,  FLinearColor(0.034f, 0.032f, 0.030f), 1.3f, 0.f, 0.6f, 0.2f },
		{ TEXT("QuadCan"),    TEXT("Paint"), 1.f,  FLinearColor(0.11f, 0.12f, 0.055f),   1.1f, 0.f, 0.9f, 0.3f },
	};
	auto MakeBike = [&](const FString& Name, const FLook& L)
	{
		Instance(Name, TEXT("M_SurfaceMoving"), { { TEXT("Tile"), L.Tile }, { TEXT("Roughness"), L.Rough }, { TEXT("Grime"), L.Grime }, { TEXT("Wet"), 0.f }, { TEXT("Dust"), L.Wet } }, { { TEXT("Tint"), Scan(L.Texture, L.Tint) }, { TEXT("Dirt"), DesertDirt } }, Set(L.Texture));
	};
	for (const FLook& L : Bike) { MakeBike(FString(TEXT("MI_")) + L.Name, L); }
	const FLinearColor BikePaint[] = { FLinearColor(0.38f, 0.035f, 0.022f), FLinearColor(0.035f, 0.09f, 0.24f), FLinearColor(0.44f, 0.24f, 0.035f), FLinearColor(0.085f, 0.105f, 0.055f) };
	for (int32 i = 0; i < 4; ++i)
	{
		const FLook L = { TEXT("QuadPaint"), TEXT("Paint"), 0.7f, BikePaint[i], 0.72f, 0.f, 0.7f, 0.2f };
		MakeBike(FString::Printf(TEXT("MI_QuadPaint_%d"), i), L);
		if (i == 0) { MakeBike(TEXT("MI_QuadPaint"), L); }		// what the model wears until the game picks a colour
	}
	Instance(TEXT("MI_QuadTail"), TEXT("M_Flat"), { { TEXT("Roughness"), 0.25f } }, { { TEXT("Tint"), FLinearColor(0.35f, 0.01f, 0.008f) }, { TEXT("Glow"), FLinearColor(0.5f, 0.01f, 0.008f) } }, {});
	Instance(TEXT("MI_QuadDial"), TEXT("M_Flat"), { { TEXT("Roughness"), 0.2f } }, { { TEXT("Tint"), FLinearColor(0.01f, 0.012f, 0.01f) } }, {});

	// Everything newer is described in the manifest, next to the models that wear it.
	for (const TSharedPtr<FJsonValue>& V : List(TEXT("looks")))
	{
		const TSharedPtr<FJsonObject> L = V->AsObject();
		const FString Name = FString(TEXT("MI_")) + L->GetStringField(TEXT("name"));
		const FString Kind = L->GetStringField(TEXT("kind"));
		auto Shade = [&L](const TCHAR* Field)
		{
			const TArray<TSharedPtr<FJsonValue>>* C = nullptr;
			return L->TryGetArrayField(Field, C) && C->Num() > 2 ? FLinearColor((*C)[0]->AsNumber(), (*C)[1]->AsNumber(), (*C)[2]->AsNumber()) : FLinearColor::Black;
		};
		auto Number = [&L](const TCHAR* Field) { double N = 0.0; L->TryGetNumberField(Field, N); return (float)N; };
		if (Kind == TEXT("surface") || Kind == TEXT("moving"))
		{
			const FString Tex = L->GetStringField(TEXT("tex"));
			Instance(Name, Kind == TEXT("surface") ? TEXT("M_SurfaceClean") : TEXT("M_SurfaceMoving"), { { TEXT("Tile"), Number(TEXT("tile")) }, { TEXT("Roughness"), Number(TEXT("rough")) }, { TEXT("Grime"), Number(TEXT("grime")) }, { TEXT("Wet"), Number(TEXT("wet")) } }, { { TEXT("Tint"), Scan(*Tex, Shade(TEXT("tint"))) } }, Set(*Tex));
		}
		else if (Kind == TEXT("lit"))		// the inside of a shop seen through its window, or a poster with a lamp behind it
		{
			const FString Tex = L->GetStringField(TEXT("tex"));
			Instance(Name, TEXT("M_SurfaceLit"), { { TEXT("Tile"), Number(TEXT("tile")) }, { TEXT("Roughness"), Number(TEXT("rough")) }, { TEXT("Grime"), Number(TEXT("grime")) }, { TEXT("Wet"), 0.f }, { TEXT("Glow"), Number(TEXT("glow")) } }, { { TEXT("Tint"), Scan(*Tex, Shade(TEXT("tint"))) } }, Set(*Tex));
		}
		else if (Kind == TEXT("flat")) { Instance(Name, TEXT("M_Flat"), { { TEXT("Roughness"), Number(TEXT("rough")) }, { TEXT("Metal"), Number(TEXT("metal")) } }, { { TEXT("Tint"), Shade(TEXT("tint")) }, { TEXT("Glow"), Shade(TEXT("glow")) } }, {}); }
		else if (Kind == TEXT("window")) { Instance(Name, TEXT("M_Window"), { { TEXT("Warp"), Number(TEXT("warp")) }, { TEXT("WaveSize"), Number(TEXT("wave")) }, { TEXT("Roughness"), Number(TEXT("rough")) } }, { { TEXT("Tint"), Shade(TEXT("tint")) }, { TEXT("Glow"), Shade(TEXT("glow")) } }, {}); }
		else if (Kind == TEXT("thin")) { Instance(Name, TEXT("M_Thin"), {}, { { TEXT("Tint"), Shade(TEXT("tint")) } }, {}); }
		else if (Kind == TEXT("grow")) { Instance(Name, TEXT("M_Grow"), { { TEXT("Sway"), Number(TEXT("sway")) }, { TEXT("Travel"), Number(TEXT("travel")) } }, { { TEXT("Tint"), Shade(TEXT("tint")) }, { TEXT("Tint2"), Shade(TEXT("tint2")) } }, {}); }
		else if (Kind == TEXT("coat")) { Instance(Name, TEXT("M_CarPaint"), { { TEXT("Metal"), Number(TEXT("metal")) }, { TEXT("Grime"), Number(TEXT("grime")) }, { TEXT("Shine"), Number(TEXT("shine")) } }, { { TEXT("Tint"), Shade(TEXT("tint")) } }, {}); }
		else if (Kind == TEXT("pane")) { Instance(Name, TEXT("M_Pane"), { { TEXT("Opacity"), Number(TEXT("opacity")) }, { TEXT("Roughness"), Number(TEXT("rough")) } }, { { TEXT("Tint"), Shade(TEXT("tint")) } }, {}); }
		else { Check(false, Name + TEXT(": unknown kind of surface")); }
	}

	Instance(TEXT("MI_Ground"), TEXT("M_Ground"), {}, { { TEXT("Tint"), Scan(TEXT("Concrete"), FLinearColor::White) } }, Set(TEXT("Concrete")));
	Instance(TEXT("MI_Fence"), TEXT("M_Fence"), {}, {}, {});
	Instance(TEXT("MI_Glass"), TEXT("M_Flat"), { { TEXT("Roughness"), 0.08f } }, { { TEXT("Tint"), FLinearColor(0.01f, 0.012f, 0.014f) } }, {});
	Instance(TEXT("MI_Lamp"), TEXT("M_Flat"), { { TEXT("Roughness"), 0.3f } }, { { TEXT("Tint"), FLinearColor(0.9f, 0.9f, 0.85f) }, { TEXT("Glow"), FLinearColor(6.f, 5.2f, 4.f) } }, {});
	Instance(TEXT("MI_Brass"), TEXT("M_Flat"), { { TEXT("Roughness"), 0.28f }, { TEXT("Metal"), 1.f } }, { { TEXT("Tint"), FLinearColor(0.72f, 0.46f, 0.18f) } }, {});

	const TArray<TSharedPtr<FJsonValue>>& Tints = List(TEXT("tints"));
	for (int32 i = 0; i <= Tints.Num(); ++i)
	{
		FLinearColor C(0.30f, 0.32f, 0.33f);
		if (i < Tints.Num()) { const TArray<TSharedPtr<FJsonValue>>& V = Tints[i]->AsArray(); C = FLinearColor(V[0]->AsNumber(), V[1]->AsNumber(), V[2]->AsNumber()); }
		const FString Tail = i < Tints.Num() ? FString::Printf(TEXT("_%d"), i) : FString();
		Instance(TEXT("MI_Paint") + Tail, TEXT("M_Surface"), { { TEXT("Tile"), 0.5f } }, { { TEXT("Tint"), C } }, Set(TEXT("Paint")));
		Instance(TEXT("MI_Paint") + Tail + TEXT("_Dry"), TEXT("M_Surface"), { { TEXT("Tile"), 0.5f }, { TEXT("Rust"), 0.9f }, { TEXT("Wet"), 0.f }, { TEXT("Dust"), 0.55f } }, { { TEXT("Tint"), C }, { TEXT("Dirt"), DesertDirt } }, Set(TEXT("Paint")));
		TMap<FString, FString> Far = Set(TEXT("Paint"));
		Far[TEXT("Normal")] = TEXT("T_Corrugated_N");
		Instance(TEXT("MI_PaintFar") + Tail, TEXT("M_SurfaceClean"), { { TEXT("Tile"), 0.9f }, { TEXT("Grime"), 1.3f } }, { { TEXT("Tint"), C } }, Far);
	}
	const TArray<TSharedPtr<FJsonValue>>& Plasters = List(TEXT("plasters"));
	for (int32 i = 0; i <= Plasters.Num(); ++i)
	{
		FLinearColor C = FLinearColor::White;
		if (i < Plasters.Num()) { const TArray<TSharedPtr<FJsonValue>>& V = Plasters[i]->AsArray(); C = FLinearColor(V[0]->AsNumber(), V[1]->AsNumber(), V[2]->AsNumber()); }
		const FString Tail = i < Plasters.Num() ? FString::Printf(TEXT("_%d"), i) : FString();
		Instance(TEXT("MI_Plaster") + Tail, TEXT("M_SurfaceClean"), { { TEXT("Tile"), 0.6667f }, { TEXT("Grime"), 0.9f }, { TEXT("Wet"), 0.f }, { TEXT("Dust"), 0.6f } }, { { TEXT("Tint"), Scan(TEXT("Plaster"), C) }, { TEXT("Dirt"), DesertDirt } }, Set(TEXT("Plaster")));
	}
	for (const TCHAR* W : { TEXT("Carbine"), TEXT("SMG"), TEXT("DMR"), TEXT("Rifle"), TEXT("LMG"), TEXT("Shotgun"), TEXT("Sniper"), TEXT("Pistol"), TEXT("Revolver"), TEXT("Launcher"), TEXT("Blade") })
	{
		Instance(FString(TEXT("MI_")) + W, TEXT("M_Object"), {}, {}, Set(W));
	}
	Instance(TEXT("MI_LensCarbine"), TEXT("M_Lens"), { { TEXT("Dot"), 0.10f } }, {}, {});
	Instance(TEXT("MI_LensSMG"), TEXT("M_Lens"), { { TEXT("Dot"), 0.08f }, { TEXT("Ring"), 0.95f } }, {}, {});
	Instance(TEXT("MI_LensDMR"), TEXT("M_Lens"), { { TEXT("Dot"), 0.055f }, { TEXT("Ring"), 0.5f } }, {}, {});
	struct FSight { const TCHAR* Name; float Dot; float Ring; FLinearColor Tint; };
	const FLinearColor Red(1.f, 0.05f, 0.03f);
	const FLinearColor Green(0.10f, 1.f, 0.16f);
	for (const FSight& S : { FSight{ TEXT("Rifle"), 0.07f, 0.6f, Red }, FSight{ TEXT("LMG"), 0.10f, 0.f, Red }, FSight{ TEXT("Shotgun"), 0.10f, 1.6f, Red }, FSight{ TEXT("Sniper"), 0.03f, 0.f, Red }, FSight{ TEXT("Pistol"), 0.15f, 0.f, Green }, FSight{ TEXT("Revolver"), 0.11f, 0.f, Red }, FSight{ TEXT("Launcher"), 0.09f, 2.4f, Red } })
	{
		Instance(FString(TEXT("MI_Lens")) + S.Name, TEXT("M_Lens"), { { TEXT("Dot"), S.Dot }, { TEXT("Ring"), S.Ring } }, { { TEXT("Tint"), S.Tint } }, {});
	}
	Instance(TEXT("MI_Gb"), TEXT("M_SurfaceMoving"), { { TEXT("Tile"), 9.f }, { TEXT("Roughness"), 0.9f }, { TEXT("Grime"), 0.3f }, { TEXT("Wet"), 0.f } }, { { TEXT("Tint"), FLinearColor(0.055f, 0.066f, 0.036f) } }, Set(TEXT("Paint")));
	Instance(TEXT("MI_Gs"), TEXT("M_SurfaceMoving"), { { TEXT("Tile"), 9.f }, { TEXT("Roughness"), 0.9f }, { TEXT("Grime"), 0.3f }, { TEXT("Wet"), 0.f } }, {}, Set(TEXT("Steel")));
	Instance(TEXT("MI_Gy"), TEXT("M_Flat"), { { TEXT("Roughness"), 0.5f } }, { { TEXT("Tint"), FLinearColor(0.55f, 0.36f, 0.03f) } }, {});
	Instance(TEXT("MI_Gd"), TEXT("M_Flat"), { { TEXT("Roughness"), 0.6f } }, { { TEXT("Tint"), FLinearColor(0.02f, 0.02f, 0.02f) } }, {});
	Instance(TEXT("MI_FxBoom"), TEXT("M_FxBoom"), {}, {}, {});
	Instance(TEXT("MI_FxFire"), TEXT("M_FxFire"), {}, {}, {});
	Instance(TEXT("MI_RingWall"), TEXT("M_RingWall"), {}, {}, {});
	// What a vehicle wears once it has burnt out: bare rusting steel under ash.
	Instance(TEXT("MI_Burnt"), TEXT("M_SurfaceMoving"), { { TEXT("Tile"), 0.8f }, { TEXT("Roughness"), 1.2f }, { TEXT("Grime"), 1.6f }, { TEXT("Wet"), 0.f }, { TEXT("Dust"), 0.35f } }, { { TEXT("Tint"), FLinearColor(0.19f, 0.17f, 0.16f) }, { TEXT("Dirt"), FLinearColor(0.045f, 0.042f, 0.04f) } }, Set(TEXT("Rust")));
	for (const TCHAR* Who : { TEXT("SoldierA"), TEXT("SoldierB"), TEXT("SoldierC") })
	{
		for (const TCHAR* Part : { TEXT("Body"), TEXT("Head"), TEXT("Helmet"), TEXT("Equipment") })
		{
			const FString Name = FString::Printf(TEXT("%s_%s"), Who, Part);
			Instance(TEXT("MI_") + Name, TEXT("M_Object"), {}, {}, Set(*Name));
		}
	}
	Instance(TEXT("MI_Arms_Body"), TEXT("M_Object"), {}, {}, Set(TEXT("SoldierB_Body")));

	Check(MissingTextures == 0, FString::Printf(TEXT("Materials found all their textures (%d missing)"), MissingTextures));
	Flush();
}

void FBWSetup::CheckShaders()
{
	Head(TEXT("Shaders"));
	if (!GShaderCompilingManager || !FApp::CanEverRender())
	{
		Note(TEXT("Rendering is off in this run, so shaders will compile the first time the game starts."));
		return;
	}
	GShaderCompilingManager->FinishAllCompilation();
	for (const TWeakObjectPtr<UMaterial>& Weak : Masters)
	{
		UMaterial* M = Weak.Get();
		if (!M) { continue; }
		const FMaterialResource* Resource = M->GetMaterialResource(GMaxRHIShaderPlatform);
		TArray<FString> Errors;
		if (Resource) { Errors = Resource->GetCompileErrors(); }
		Check(Resource && Errors.Num() == 0, FString::Printf(TEXT("%s compiles"), *M->GetName()));
		for (int32 i = 0; i < FMath::Min(Errors.Num(), 4); ++i) { Note(TEXT("      ") + Errors[i]); }
	}
	Flush();
}
