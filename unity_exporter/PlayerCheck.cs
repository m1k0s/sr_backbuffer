// Checks the C# bindings in Unity's editor and in players, which check_player.sh makes a Unity project
// for, with this, BindingsCheck.cs, and PackCheck.cs's pack in Resources/:
//
//   Unity -batchmode -projectPath PROJECT -buildTarget TARGET -executeMethod PlayerCheck.Build -backend mono|il2cpp
//       -check PACK VIEW SECONDS -report FILE
//
// checks them in the editor, as below, and builds PROJECT/development.app and PROJECT/release.app, or
// for Win64 and Linux64 the folders development and release, with check.exe or check in them. Mono's
// for the Mac are for both of its processors, IL2CPP's for Apple's alone, as C++ takes long to compile.
// For iOS they are the folders of Xcode's projects, for the simulator, for WebGL those of the pages, and
// for Android development.apk and release.apk, for both of its processors.
//
//   Unity -batchmode -projectPath PROJECT -buildTarget TARGET -executeMethod PlayerCheck.Define
//
// first makes it a project that draws in RGB565. VIEW is then that format's.
//
//   PLAYER -batchmode -nographics -check PACK VIEW SECONDS -report FILE
//
// runs BindingsCheck.cs in a player, and checks what needs Unity: that an imported SR.Pack loads and that
// SR.Display shows what was drawn, its scene too. It writes "passed" or what is wrong into FILE.
//
// A player on iOS, Android or the Web takes no arguments: PACK and VIEW are its resources check_pack and
// check_view, SECONDS is 0.5, and it logs the report, each line after "PlayerCheck: " and the last
// "PlayerCheck: end".

using System;
using System.IO;
using UnityEngine;

internal static class PlayerCheck
{
#if !UNITY_EDITOR && (UNITY_IOS || UNITY_ANDROID || UNITY_WEBGL)
	// What the arguments would be.
	private static string[] CheckArguments() => new[] { Copied("check_pack"), Copied("check_view"), "0.5" };

	// A resource's bytes in a file of their own.
	private static string Copied(string resource)
	{
		var path = Path.Combine(Application.persistentDataPath, resource);
		File.WriteAllBytes(path, Resources.Load<TextAsset>(resource).bytes);
		return path;
	}

	private static void Report(string text)
	{
		Application.SetStackTraceLogType(LogType.Log, StackTraceLogType.None);
		foreach (var line in text.TrimEnd().Split('\n')) { Debug.Log($"PlayerCheck: {line}"); }
		Debug.Log("PlayerCheck: end");
	}
#else
	private static string[] CheckArguments() => After("-check", 3);

	private static void Report(string text) => File.WriteAllText(After("-report", 1)[0], text);
#endif

	private static string[] After(string option, int count)
	{
		var arguments = Environment.GetCommandLineArgs();
		return arguments.AsSpan(Array.IndexOf(arguments, option) + 1, count).ToArray();
	}

#if !UNITY_EDITOR
	[RuntimeInitializeOnLoadMethod]
	private static void Run() => new GameObject("quits").AddComponent<Quits>().status = Check() ? 0 : 1;

	// Quits after the first frame: a Linux player that quits before it crashes, whatever is in it (2022.3.62).
	private sealed class Quits : MonoBehaviour
	{
		internal int status;

		private System.Collections.IEnumerator Start()
		{
			yield return null;
			Application.Quit(status);
		}
	}
#endif

	// Checks, and writes the report.
	private static bool Check()
	{
		var output = new StringWriter();
		Console.SetOut(output);
		Console.SetError(output);
		bool passed = false;
		try
		{
			var check = CheckArguments();
			passed = BindingsCheck.Main(new[] { "", check[0], check[1], check[2] }) == 0;
			passed &= ChecksUnity(output);
		}
		catch (Exception e)
		{
			output.WriteLine(e);
			passed = false;
		}
		var processor = System.Runtime.InteropServices.RuntimeInformation.ProcessArchitecture;
		Report($"{(passed ? "passed" : "FAILED")} on {processor}: {output}");
		return passed;
	}

	private static bool ChecksUnity(TextWriter output)
	{
		var assets = Resources.Load<SR.Pack>("check").assets;
		int scenes = assets.Count<SR.Scene>();
		Color32 red = new (255, 0, 0, 255), blue = new (0, 0, 255, 255);
		using var shown = new SR.Display(8, 4, withZBuffer: false);
		shown.backbuffer.Clear(red);
		shown.backbuffer.DrawPixel(7, 0, blue);
		shown.Present();
		Color32 corner = shown.texture.GetPixel(7, 3), other = shown.texture.GetPixel(0, 0);
		int unlike = ChecksScene(assets.At<SR.Scene>(0, out _));
		if (unlike != 0) { output.WriteLine($"PlayerCheck: {unlike} pixels of SR.Display's aren't those that one thread draws"); }
		if (scenes == 1 && corner.Equals(blue) && other.Equals(red)) { return unlike == 0; }
		output.WriteLine($"PlayerCheck: {scenes} scenes, not 1; or a corner of {corner}, not {blue}; or {other}, not {red}");
		return false;
	}

	// How many pixels of a scene in an SR.Display aren't a pixmap's, over a few frames.
	private static int ChecksScene(SR.Ref<SR.Scene> scene)
	{
		const int Width = 320, Height = 200;
		using var world = new SR.World(scene);
		using var shown = new SR.Display(Width, Height);
		using var pixmap = new SR.Backbuffer(Width, Height);
		using var depths = new SR.ZBuffer(Width, Height);
		int unlike = 0;
		foreach (int count in new[] { SR.Threads.count, 3, 1 })
		{
			SR.Threads.count = count;
			for (int frame = 0; frame < 3; ++frame)
			{
				world.Advance(0.1f);
				world.Draw(shown.backbuffer, shown.zBuffer);
				shown.Present();
				world.Draw(pixmap, depths);
				var pixels = shown.texture.GetRawTextureData<Color32>();
				for (int y = 0; y < Height; ++y)
				{
					var row = pixmap.Row(y);
					for (int x = 0; x < Width; ++x)
					{
						// A BGRA32 texture's bytes, as an RGBA32's.
						var pixel = pixels[(Height - 1 - y) * Width + x];
						if (new SR.Pixel(pixel.b, pixel.g, pixel.r) != row[x] || pixel.a != 255) { ++unlike; }
					}
				}
			}
		}
		return unlike;
	}

#if UNITY_EDITOR
	private static UnityEditor.Build.NamedBuildTarget Named(UnityEditor.BuildTarget target)
	{
		return UnityEditor.Build.NamedBuildTarget.FromBuildTargetGroup(UnityEditor.BuildPipeline.GetBuildTargetGroup(target));
	}

	// As Project Settings > Player does. Unity compiles the scripts again as it next starts.
	private static void Define()
	{
		UnityEditor.PlayerSettings.SetScriptingDefineSymbols(Named(UnityEditor.EditorUserBuildSettings.activeBuildTarget), "SR_PIXEL_RGB565");
		UnityEditor.AssetDatabase.SaveAssets();
		UnityEditor.EditorApplication.Exit(0);
	}

	private static void Build()
	{
		// The report says what is wrong.
		Check();
		bool il2cpp = After("-backend", 1)[0] == "il2cpp";
		var target = UnityEditor.EditorUserBuildSettings.activeBuildTarget;
		var named = Named(target);
		UnityEditor.PlayerSettings.SetScriptingBackend(named, il2cpp ? UnityEditor.ScriptingImplementation.IL2CPP : UnityEditor.ScriptingImplementation.Mono2x);
		UnityEditor.PlayerSettings.SetApplicationIdentifier(named, "com.steliaros.srcheck");
		UnityEditor.EditorUserBuildSettings.SetPlatformSettings("Standalone", "OSXUniversal", "Architecture", il2cpp ? "ARM64" : "x64ARM64");
		UnityEditor.PlayerSettings.iOS.sdkVersion = UnityEditor.iOSSdkVersion.SimulatorSDK;
		UnityEditor.PlayerSettings.iOS.simulatorSdkArchitecture = UnityEditor.AppleMobileArchitectureSimulator.ARM64;
		UnityEditor.PlayerSettings.Android.targetArchitectures = UnityEditor.AndroidArchitecture.ARMv7 | UnityEditor.AndroidArchitecture.ARM64;
		// As a plain file server's, which doesn't say that a file is compressed.
		UnityEditor.PlayerSettings.WebGL.compressionFormat = UnityEditor.WebGLCompressionFormat.Disabled;
		var end = target switch
		{
			UnityEditor.BuildTarget.StandaloneOSX => ".app",
			UnityEditor.BuildTarget.StandaloneWindows64 => "/check.exe",
			UnityEditor.BuildTarget.StandaloneLinux64 => "/check",
			UnityEditor.BuildTarget.Android => ".apk",
			_ => ""
		};
		var scenes = new[] { "Assets/Empty.unity" };
		var empty = UnityEditor.SceneManagement.EditorSceneManager.NewScene(UnityEditor.SceneManagement.NewSceneSetup.EmptyScene);
		UnityEditor.SceneManagement.EditorSceneManager.SaveScene(empty, scenes[0]);
		foreach (var (name, options) in new[] { ("development", UnityEditor.BuildOptions.Development), ("release", UnityEditor.BuildOptions.None) })
		{
			var report = UnityEditor.BuildPipeline.BuildPlayer(scenes, name + end, target, options);
			if (report.summary.result == UnityEditor.Build.Reporting.BuildResult.Succeeded) { continue; }
			UnityEditor.EditorApplication.Exit(1);
			return;
		}
		UnityEditor.EditorApplication.Exit(0);
	}
#endif
}
