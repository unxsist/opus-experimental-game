using UnrealBuildTool;

public class CodeRoodTarget : TargetRules
{
	public CodeRoodTarget(TargetInfo Target) : base(Target)
	{
		Type = TargetType.Game;
		DefaultBuildSettings = BuildSettingsVersion.Latest;
		IncludeOrderVersion = EngineIncludeOrderVersion.Latest;
		ExtraModuleNames.Add("CodeRood");
	}
}
