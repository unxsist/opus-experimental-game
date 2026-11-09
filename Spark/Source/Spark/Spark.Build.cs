using UnrealBuildTool;

public class Spark : ModuleRules
{
	public Spark(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;
		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "PhysicsCore", "Json", "ProceduralMeshComponent", "RHI", "RenderCore", "Slate", "SlateCore", "AudioMixer"
		});
	}
}
