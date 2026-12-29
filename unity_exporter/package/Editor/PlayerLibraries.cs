namespace SR.Editor
{
	using System.IO;
	using UnityEditor;
	using UnityEditor.Build;
	using UnityEditor.Build.Reporting;
	using UnityEngine;

	/// <summary>
	/// Gives a player the one of its system's two SR libraries that it loads (Runtime/Library.cs), or on iOS,
	/// Android and the Web the one of two sources that IL2CPP compiles into it (Runtime/Source): with asserts
	/// for a Development Build, without for others. Define constraints can't, as Unity ignores a native
	/// plugin's. Their .meta files keep the other systems' libraries out of it.
	/// </summary>
	internal sealed class PlayerLibraries : IPreprocessBuildWithReport
	{
		public int callbackOrder => 0;

		public void OnPreprocessBuild(BuildReport report)
		{
			var (start, end) = report.summary.platform switch
			{
				BuildTarget.StandaloneOSX => ("Plugins/lib", ".dylib"),
				BuildTarget.StandaloneWindows64 => ("Plugins/", ".dll"),
				BuildTarget.StandaloneLinux64 => ("Plugins/lib", ".so"),
				BuildTarget.iOS or BuildTarget.Android or BuildTarget.WebGL => (Source, ".c"),
				_ => (null, null)
			};
			if (start == null) { return; }
			bool development = (report.summary.options & BuildOptions.Development) != 0;
			// The game may not use SR at all, so what is missing doesn't stop the build.
			if (start == Source && Importer(Source + "sr_unity_source.h") == null) { Warn("sr_unity_source.h", ""); }
			Include($"{start}sr_unity_development{end}", development);
			Include($"{start}sr_unity{end}", !development);
		}

		private const string Source = "Source/";

		private static PluginImporter Importer(string library)
		{
			var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(PlayerLibraries).Assembly);
			return AssetImporter.GetAtPath($"{package.assetPath}/Runtime/{library}") as PluginImporter;
		}

		private static void Include(string library, bool included)
		{
			var importer = Importer(library);
			if (importer != null) { importer.SetIncludeInBuildDelegate(_ => included); }
			else if (included) { Warn(System.IO.Path.GetFileName(library), ", on the player's system or with --remote"); }
		}

		private static void Warn(string library, string where)
		{
			Debug.LogWarning($"SR's library for this player, {library}, isn't built, so a script in it that uses SR will throw. Run unity_exporter/native/build.sh in sr_backbuffer's checkout (build.bat on Windows){where}.");
		}
	}
}
