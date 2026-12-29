using System.IO;
using UnityEditor;
using UnityEditor.Build;
using UnityEditor.Build.Reporting;
using UnityEngine;

namespace SrBackbuffer.Editor
{
	/// <summary>
	/// Gives a Mac player the one of SR's two libraries that it loads (Runtime/Library.cs): with asserts for a
	/// Development Build, without for others. Define constraints can't, as Unity ignores a native plugin's.
	/// </summary>
	internal sealed class PlayerLibraries : IPreprocessBuildWithReport
	{
		public int callbackOrder => 0;

		public void OnPreprocessBuild(BuildReport report)
		{
			if (report.summary.platform != BuildTarget.StandaloneOSX) { return; }
			bool development = (report.summary.options & BuildOptions.Development) != 0;
			Include("libsr_unity_development.dylib", development);
			Include("libsr_unity.dylib", !development);
		}

		private static void Include(string library, bool included)
		{
			var package = UnityEditor.PackageManager.PackageInfo.FindForAssembly(typeof(PlayerLibraries).Assembly);
			var importer = AssetImporter.GetAtPath($"{package.assetPath}/Runtime/Plugins/{library}") as PluginImporter;
			if (importer != null) { importer.SetIncludeInBuildDelegate(_ => included); }
			// The game may not use SR at all, so this doesn't stop the build.
			else if (included) { Debug.LogWarning($"SR's library for this player, {library}, isn't built, so a script in it that uses SR will throw. Run unity_exporter/native/build.sh in sr_backbuffer's checkout."); }
		}
	}
}
