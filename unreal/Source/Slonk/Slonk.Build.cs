// Copyright Epic Games, Inc. All Rights Reserved.

using UnrealBuildTool;

public class Slonk : ModuleRules
{
	public Slonk(ReadOnlyTargetRules Target) : base(Target)
	{
		PCHUsage = PCHUsageMode.UseExplicitOrSharedPCHs;

		// The worlds are rolled from where they lie, light-years off and to the last bits of the sums. The editor is built with
		// exact arithmetic and a game with the fast kind, which rolled other worlds round every star: exact in both, so the
		// packaged game has the worlds the editor shows.
		FPSemantics = FPSemanticsMode.Precise;

		PublicDependencyModuleNames.AddRange(new string[] { "Core", "CoreUObject", "Engine", "InputCore", "EnhancedInput", "Niagara", "GeometryCore", "GeometryFramework", "GeometryScriptingCore", "RHI", "MeshDescription", "StaticMeshDescription", "MeshConversion", "PhysicsCore", "Chaos", "ChaosCore", "UMG", "Slate", "SlateCore", "CommonUI", "CommonInput" });

		// The planets' GPU-only instances (PlanetInstancesComponent): the GPU scene writer and its shader.
		PrivateDependencyModuleNames.AddRange(new string[] { "RenderCore", "Renderer", "SlonkShaders" });
	}
}
