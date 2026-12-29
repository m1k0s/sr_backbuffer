// Checks the C# bindings in players, which check_player.sh makes a Unity project for, with this,
// BindingsCheck.cs, and PackCheck.cs's pack in Resources/:
//
//   Unity -batchmode -projectPath PROJECT -executeMethod PlayerCheck.Build -backend mono|il2cpp
//
// builds PROJECT/development.app and PROJECT/release.app. Mono's are for both of a Mac's processors,
// IL2CPP's for Apple's alone, as C++ takes long to compile.
//
//   development.app/Contents/MacOS/NAME -batchmode -nographics -check PACK VIEW SECONDS -report FILE
//
// runs BindingsCheck.cs in a player, and checks what needs Unity: that an imported SR.Pack loads and that
// SR.Texture shows what was drawn. It writes "passed" or what is wrong into FILE.

using System;
using System.IO;
using UnityEngine;

internal static class PlayerCheck
{
	private static string[] After(string option, int count)
	{
		var arguments = Environment.GetCommandLineArgs();
		return arguments.AsSpan(Array.IndexOf(arguments, option) + 1, count).ToArray();
	}

#if !UNITY_EDITOR
	[RuntimeInitializeOnLoadMethod]
	private static void Run()
	{
		var output = new StringWriter();
		Console.SetOut(output);
		Console.SetError(output);
		bool passed = false;
		try
		{
			var check = After("-check", 3);
			passed = BindingsCheck.Main(new[] { "", check[0], check[1], check[2] }) == 0;
			passed &= ChecksUnity(output);
		}
		catch (Exception e)
		{
			output.WriteLine(e);
			passed = false;
		}
		var processor = System.Runtime.InteropServices.RuntimeInformation.ProcessArchitecture;
		File.WriteAllText(After("-report", 1)[0], $"{(passed ? "passed" : "FAILED")} on {processor}: {output}");
		Application.Quit(passed ? 0 : 1);
	}

	private static bool ChecksUnity(TextWriter output)
	{
		int scenes = Resources.Load<SR.Pack>("check").assets.Count<SR.Scene>();
		Color32 red = new (255, 0, 0, 255), blue = new (0, 0, 255, 255);
		using var shown = new SR.Texture(8, 4, withZBuffer: false);
		shown.backbuffer.Clear(red);
		shown.backbuffer.DrawPixel(7, 0, blue);
		shown.Present();
		Color32 corner = shown.texture.GetPixel(7, 3), other = shown.texture.GetPixel(0, 0);
		if (scenes == 1 && corner.Equals(blue) && other.Equals(red)) { return true; }
		output.WriteLine($"PlayerCheck: {scenes} scenes, not 1; or a corner of {corner}, not {blue}; or {other}, not {red}");
		return false;
	}
#else
	private static void Build()
	{
		bool il2cpp = After("-backend", 1)[0] == "il2cpp";
		UnityEditor.PlayerSettings.SetScriptingBackend(UnityEditor.Build.NamedBuildTarget.Standalone,
			il2cpp ? UnityEditor.ScriptingImplementation.IL2CPP : UnityEditor.ScriptingImplementation.Mono2x);
		UnityEditor.EditorUserBuildSettings.SetPlatformSettings("Standalone", "OSXUniversal", "Architecture", il2cpp ? "ARM64" : "x64ARM64");
		var scenes = new[] { "Assets/Empty.unity" };
		var empty = UnityEditor.SceneManagement.EditorSceneManager.NewScene(UnityEditor.SceneManagement.NewSceneSetup.EmptyScene);
		UnityEditor.SceneManagement.EditorSceneManager.SaveScene(empty, scenes[0]);
		foreach (var (name, options) in new[] { ("development", UnityEditor.BuildOptions.Development), ("release", UnityEditor.BuildOptions.None) })
		{
			var report = UnityEditor.BuildPipeline.BuildPlayer(scenes, name + ".app", UnityEditor.BuildTarget.StandaloneOSX, options);
			if (report.summary.result == UnityEditor.Build.Reporting.BuildResult.Succeeded) { continue; }
			UnityEditor.EditorApplication.Exit(1);
			return;
		}
		UnityEditor.EditorApplication.Exit(0);
	}
#endif
}
