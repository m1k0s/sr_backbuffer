// Packs a folder that holds a Unity package into a signed .tgz, for package.sh --sign, which runs it with
// run_in_unity.sh -w. It is what Export does in Unity's Package Manager window.
//
//   -folder FOLDER             the package's folder
//   -target FOLDER             where the .tgz goes, by the name that Unity gives it
//   -organisation ID           the Unity organisation to sign it for, one of the signed-in account's
#if !UNITY_6000_3_OR_NEWER
#error Only Unity 6000.3 or later signs a package
#endif
using System.Collections;
using UnityEditor;
using UnityEditor.PackageManager;

public static class SignPackage
{
	public static IEnumerator Run()
	{
		// Unity Hub gives the editor the account a while after it starts.
		double limit = EditorApplication.timeSinceStartup + 60;
		while (string.IsNullOrEmpty(CloudProjectSettings.accessToken) && EditorApplication.timeSinceStartup < limit) { yield return null; }
		if (string.IsNullOrEmpty(CloudProjectSettings.accessToken))
		{
			EditorTest.Check(false, "Unity has an account to sign with: sign in to Unity Hub");
			yield break;
		}
		var request = Client.Pack(EditorTest.Argument("-folder"), EditorTest.Argument("-target"), EditorTest.Argument("-organisation"));
		while (!request.IsCompleted) { yield return null; }
		EditorTest.Check(request.Status == StatusCode.Success, request.Error == null ? "Unity signs the package" : $"Unity signs the package: {request.Error.message}");
	}
}
