using UnrealBuildTool;

public class CodeRood : ModuleRules
{
	public CodeRood(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "PhysicsCore", "DeveloperSettings", "Json", "ProceduralMeshComponent", "RHI", "RenderCore"
		});

		// HUD (Slate, no UMG) and the procedural wind synth.
		PrivateDependencyModuleNames.AddRange(new string[]
		{
			"Slate", "SlateCore", "AudioMixer"
		});
	}
}
