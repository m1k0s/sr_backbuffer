namespace SR.Editor
{
	using System.IO;
	using UnityEditor;
	using UnityEditor.Build;
	using UnityEditor.Build.Reporting;
	using UnityEngine;

	/// <summary>
	/// Gives a player the one of its system's SR libraries that it loads (Runtime/Library.cs), or on iOS,
	/// Android and the Web the one of the sources that IL2CPP compiles into it (Runtime/Source): in the
	/// project's pixel format, with asserts for a Development Build and without for others. Define constraints
	/// can't, as Unity ignores a native plugin's. Their .meta files keep the other systems' libraries out of it.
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
			var wanted = development ? SR.Library.Development : SR.Library.Release;
			foreach (var name in Names) { Include($"{start}{name}{end}", name == wanted); }
		}

		private const string Source = "Source/";

		// In every pixel format, as what an earlier build included stays included.
		private static readonly string[] Names = { "sr_unity", "sr_unity_development", "sr_unity_rgb565", "sr_unity_rgb565_development" };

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
