using System.IO;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;

namespace SrBackbuffer.Editor
{
	/// <summary>
	/// Gives a player the one of its system's two SR libraries that it loads (Runtime/Library.cs): with asserts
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
				BuildTarget.StandaloneOSX => ("lib", ".dylib"),
				BuildTarget.StandaloneWindows64 => ("", ".dll"),
				BuildTarget.StandaloneLinux64 => ("lib", ".so"),
				_ => (null, null)
			};
			if (start == null) { return; }
			bool development = (report.summary.options & BuildOptions.Development) != 0;
			Include($"{start}sr_unity_development{end}", development);
			Include($"{start}sr_unity{end}", !development);
		}

		private static void Include(string library, bool included)
		{
			var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(PlayerLibraries).Assembly);
			var importer = AssetImporter.GetAtPath($"{package.assetPath}/Runtime/Plugins/{library}") as PluginImporter;
			if (importer != null) { importer.SetIncludeInBuildDelegate(_ => included); }
			// The game may not use SR at all, so this doesn't stop the build.
			else if (included) { Debug.LogWarning($"SR's library for this player, {library}, isn't built, so a script in it that uses SR will throw. Run unity_exporter/native/build.sh in sr_backbuffer's checkout (build.bat on Windows), on the player's system or with --remote."); }
		}
	}
}
