
using UnrealBuildTool;

public class DS2 : ModuleRules
{
    public DS2(ReadOnlyTargetRules Target) : base(Target)
    {
        PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

        PublicDependencyModuleNames.AddRange(new string[]
        {
            "Core",
            "CoreUObject",
            "Engine",
            "EngineSettings",
            "InputCore",
            "AIModule",
            "OnlineSubsystem",
            "OnlineSubsystemUtils",
            "OnlineSubsystemEOS",
            "UMG",
            "Slate",
            "SlateCore",
            "DeveloperSettings",
            "RHI",
            "EOSSDK",
            "EOSShared"
        });

        PrivateDependencyModuleNames.AddRange(new string[]
        {
            "MoviePlayer"
        });

        if (Target.bBuildEditor)
        {
            PrivateDependencyModuleNames.AddRange(new string[]
            {
                "UnrealEd",
                "Kismet"
            });
        }
    }
}
