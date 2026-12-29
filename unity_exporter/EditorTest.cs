// What a test in Unity's editor needs, which run_in_unity.sh puts beside it in the project it runs in:
//
//	public static class PacksTest
//	{
//		public static IEnumerator Run()
//		{
//			var window = EditorTest.Open("SR.Editor.PacksWindow", 420, 360);
//			yield return null;                              // the editor goes on for a frame
//			EditorTest.Picture(window, "packs.png");        // in the project's folder
//			EditorTest.Click(window, "Export");
//			EditorTest.Check(File.Exists("out.srpack"), "Export writes the pack");
//		}
//	}
//
//	unity_exporter/run_in_unity.sh PacksTest.Run PacksTest.cs
//
// A test is a static method without parameters. One that returns an IEnumerator goes on by a step each
// time the editor updates; any other is done when it returns. An exception fails it. It can't go on
// through a script reload or into Play Mode, which start its class afresh.
using System;
using System.Collections;
using System.Collections.Generic;
using System.IO;
using System.Linq;
using System.Reflection;
using UnityEditor;
using UnityEngine;
using Object = UnityEngine.Object;

public static class EditorTest
{
	private const BindingFlags Any = BindingFlags.Static | BindingFlags.Instance | BindingFlags.Public | BindingFlags.NonPublic;

	private static readonly string Report = Argument("-report");
	private static int failed;
	private static IEnumerator steps;

	/// <summary>Writes a line that run_in_unity.sh prints.</summary>
	public static void Say(string text) => File.AppendAllText(Report, text + "\n");

	/// <summary>Says whether a check passed. One that didn't fails the test, which goes on.</summary>
	public static void Check(bool passed, string what)
	{
		Say((passed ? "ok      " : "FAILED  ") + what);
		if (!passed) { ++failed; }
	}

	/// <summary>Returns the value after a name in the command line, or null.</summary>
	public static string Argument(string name)
	{
		var all = Environment.GetCommandLineArgs();
		int at = Array.IndexOf(all, name);
		return at >= 0 && at + 1 < all.Length ? all[at + 1] : null;
	}

	/// <summary>Returns a type by its full name, internal ones too, from whichever assembly has it.</summary>
	public static Type Find(string type) =>
		AppDomain.CurrentDomain.GetAssemblies().Select(assembly => assembly.GetType(type)).FirstOrDefault(found => found != null)
		?? throw new ArgumentException($"no class {type}");

	/// <summary>Opens a window of the type, its contents of a size in points.</summary>
	public static EditorWindow Open(string type, float width, float height)
	{
		var window = (EditorWindow)ScriptableObject.CreateInstance(Find(type));
		window.Show();
		window.position = new Rect(100, 100, width, height);
		Repaint(window);
		return window;
	}

	/// <summary>Draws a window at once.</summary>
	public static void Repaint(EditorWindow window)
	{
		var view = View(window);
		view.GetType().GetMethod("RepaintImmediately", Any, null, Type.EmptyTypes, null).Invoke(view, null);
	}

	/// <summary>Clicks in a window, at a point as its OnGUI has them: from the top left of its contents.</summary>
	public static void Click(EditorWindow window, Vector2 at)
	{
		at += Contents(window);
		window.SendEvent(new Event { type = EventType.MouseDown, mousePosition = at, button = 0, clickCount = 1 });
		window.SendEvent(new Event { type = EventType.MouseUp, mousePosition = at, button = 0, clickCount = 1 });
		Repaint(window);
	}

	/// <summary>Clicks the middle of what shows a text in a window: a button, a tick with its label.</summary>
	public static void Click(EditorWindow window, string text) => Click(window, Where(window, text).center);

	/// <summary>Returns where a window's OnGUI draws a text, as Click takes it: the first place if it is drawn twice.</summary>
	public static Rect Where(EditorWindow window, string text)
	{
		// What the editor's own IMGUI Debugger reads.
		var debugger = Find("UnityEditor.GUIViewDebuggerHelper");
		var instruction = Find("UnityEditor.IMGUIDrawInstruction");
		var drawn = (IList)Activator.CreateInstance(typeof(List<>).MakeGenericType(instruction));
		debugger.GetMethod("DebugWindow", Any).Invoke(null, new object[] { View(window) });
		Repaint(window);
		var get = debugger.GetMethod("GetDrawInstructions", Any);
		get.Invoke(null, get.GetParameters().Length == 1 ? new object[] { drawn } : new object[] { drawn, false });		// Unity 6: no stack traces
		debugger.GetMethod("StopDebugging", Any).Invoke(null, null);
		var texts = new List<string>();
		foreach (var one in drawn)
		{
			var content = (GUIContent)instruction.GetField("usedGUIContent", Any).GetValue(one);
			if (content.text == text)
			{
				var rect = (Rect)instruction.GetField("rect", Any).GetValue(one);
				rect.position -= Contents(window);
				return rect;
			}
			if (!string.IsNullOrEmpty(content.text)) { texts.Add(content.text); }
		}
		throw new ArgumentException($"{window.GetType().Name} shows no \"{text}\", only \"{string.Join("\", \"", texts)}\"");
	}

	/// <summary>Writes what a window shows as a PNG.</summary>
	public static void Picture(EditorWindow window, string file)
	{
		Repaint(window);
		var view = View(window);
		float scale = EditorGUIUtility.pixelsPerPoint;
		int width = (int)(window.position.width * scale), height = (int)(window.position.height * scale);
		var target = new RenderTexture(width, height, 24, RenderTextureFormat.ARGB32);
		target.Create();
		view.GetType().GetMethods(Any).First(method => method.Name == "GrabPixels" && method.GetParameters().Length == 2)
			.Invoke(view, new object[] { target, new Rect(0, 0, width, height) });
		var before = RenderTexture.active;
		RenderTexture.active = target;
		var picture = new Texture2D(width, height, TextureFormat.RGB24, false);
		picture.ReadPixels(new Rect(0, 0, width, height), 0, 0);
		RenderTexture.active = before;
		// Grabbed bottom row first.
		var rows = picture.GetPixels32();
		for (int row = 0; row < height / 2; ++row)
		{
			var kept = new Color32[width];
			Array.Copy(rows, row * width, kept, 0, width);
			Array.Copy(rows, (height - 1 - row) * width, rows, row * width, width);
			Array.Copy(kept, 0, rows, (height - 1 - row) * width, width);
		}
		picture.SetPixels32(rows);
		File.WriteAllBytes(file, picture.EncodeToPNG());
		Object.DestroyImmediate(picture);
		Object.DestroyImmediate(target);
		Say($"picture {Path.GetFullPath(file)}, {width} x {height}");
	}

	/// <summary>Where a window's contents are in its view, under the tab: SendEvent and the debugger count from the view's top.</summary>
	private static Vector2 Contents(EditorWindow window) => window.rootVisualElement.worldBound.position;

	/// <summary>The view that a window is drawn in, which Unity keeps to itself.</summary>
	private static object View(EditorWindow window) =>
		typeof(EditorWindow).GetField("m_Parent", Any).GetValue(window) ?? throw new InvalidOperationException("the window isn't shown");

	/// <summary>Runs the test that -test names, for run_in_unity.sh.</summary>
	public static void Start()
	{
		try
		{
			var test = Argument("-test");
			int dot = test.LastIndexOf('.');
			var method = Find(test.Substring(0, dot)).GetMethod(test.Substring(dot + 1), Any, null, Type.EmptyTypes, null)
				?? throw new ArgumentException($"no method {test}()");
			steps = method.Invoke(null, null) as IEnumerator;
		}
		catch (Exception e) { Fail(e); return; }
		if (steps == null) { EditorApplication.Exit(failed == 0 ? 0 : 1); return; }
		double limit = EditorApplication.timeSinceStartup + double.Parse(Argument("-seconds"));
		EditorApplication.update += () =>
		{
			try
			{
				if (EditorApplication.timeSinceStartup > limit) { throw new TimeoutException("the test took too long"); }
				if (!steps.MoveNext()) { EditorApplication.Exit(failed == 0 ? 0 : 1); }
			}
			catch (Exception e) { Fail(e); }
		};
	}

	private static void Fail(Exception e)
	{
		Say($"FAILED  {(e as TargetInvocationException)?.InnerException ?? e}");
		EditorApplication.Exit(1);
	}
}
