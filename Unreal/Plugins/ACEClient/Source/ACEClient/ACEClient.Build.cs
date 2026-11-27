using UnrealBuildTool;
using System.IO;

public class ACEClient : ModuleRules
{
	public ACEClient(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		PublicDependencyModuleNames.AddRange(new string[]
		{
            "Core",
            "ApplicationCore",
			"CoreUObject",
			"Engine",
			"Sockets",
			"Networking",
			"InputCore",
			"HeadMountedDisplay",
			"XRBase",
			"UMG",
			"Slate",
			"SlateCore",
			"ProceduralMeshComponent",
			"MeshDescription",
			"StaticMeshDescription",
			"Json",
			"JsonUtilities",
			"Projects",
			"ImageWrapper",
			"Landscape"
		});
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "RHI", "HTTP", "XmlParser", "AssetRegistry", "ACERetailRender", "PhysicsCore", "Chaos" });
		AddEngineThirdPartyPrivateStaticDependencies(Target, "OpenSSL", "ICU");
		if (Target.Platform == UnrealTargetPlatform.Linux)
		{
			AddEngineThirdPartyPrivateStaticDependencies(Target, "SDL3");
		}
		if (Target.Platform == UnrealTargetPlatform.Win64)
		{
			PublicSystemLibraries.Add("Crypt32.lib");
			PublicSystemLibraries.Add("Ole32.lib");
			PublicSystemLibraries.Add("Shell32.lib");
		}
		if (Target.Platform == UnrealTargetPlatform.Mac)
		{
			// Launcher passwords are stored in the macOS Keychain.
			PublicFrameworks.Add("Security");
			PublicFrameworks.Add("AppKit");
		}
		if (Target.Platform == UnrealTargetPlatform.IOS)
		{
			// The iOS SDK has no system(); Lua's own iOS switch stubs os.execute.
			PrivateDefinitions.Add("LUA_USE_IOS");
			// Saved logins keep passwords in the iOS Keychain (ACELoginKeychainMac.cpp).
			PublicFrameworks.Add("Security");
		}
		if (Target.Platform == UnrealTargetPlatform.Android)
		{
			PrivateDependencyModuleNames.Add("Launch");
			AdditionalPropertiesForReceipt.Add("AndroidPlugin", Path.Combine(ModuleDirectory, "ACEClient_Android.xml"));
		}
		if (Target.bBuildEditor)
		{
			PrivateDependencyModuleNames.Add("UnrealEd");
		}
		RuntimeDependencies.Add("$(PluginDir)/Docs/UI/Resolved/*.json", StagedFileType.NonUFS);
        RuntimeDependencies.Add("$(EngineDir)/Content/Slate/Fonts/DroidSansMono.ttf", StagedFileType.UFS);
        RuntimeDependencies.Add("$(PluginDir)/Resources/Fonts/...", StagedFileType.UFS);
        RuntimeDependencies.Add("$(PluginDir)/Resources/Icons/...", StagedFileType.UFS);
        // iPhone version 1 leaves out the community plugins (Docs/iOS/DESIGN.md, "Scope").
        // Without staged manifests, plugin discovery finds nothing bundled.
        if (Target.Platform != UnrealTargetPlatform.IOS)
        {
            RuntimeDependencies.Add("$(PluginDir)/ClientMods/...", StagedFileType.UFS);
            RuntimeDependencies.Add("$(PluginDir)/Docs/Plugins/...", StagedFileType.NonUFS);
        }
	}
}
