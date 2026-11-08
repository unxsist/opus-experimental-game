using UnrealBuildTool;

public class CodeRood : ModuleRules
{
	public CodeRood(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
			"Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "PhysicsCore", "DeveloperSettings", "Json", "ProceduralMeshComponent"
		});
	}
}
