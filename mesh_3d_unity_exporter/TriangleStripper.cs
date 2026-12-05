using System;
using System.Collections.Generic;

namespace Editor
{
	/// <summary>
	/// Turns a triangle list into triangle strips in sr_3d's format, keeping every triangle's
	/// winding. A strip is an ordinary triangle strip: triangle k is s[k] s[k+1] s[k+2], with
	/// the first two swapped for odd k (s0 s1 s2, s2 s1 s3, s2 s3 s4, ...).
	///
	/// A strip normally leaves each triangle across the edge made of its two newest vertices.
	/// To leave across the other free edge instead, the stripper inserts a "swap": the
	/// triangle's oldest vertex again, before its newest one. That adds a degenerate triangle
	/// (a repeated vertex, so zero area, which sr_3d's back-face test always culls) and costs
	/// one vertex, where ending the strip and starting another would cost two plus a length.
	///
	/// It is greedy, but tries hard: several strategies (where to start each strip, and which
	/// way to go when there is a choice), each strip grown from every possible start and
	/// orientation, keeping the cheapest result overall.
	///
	/// Free of Unity types, so that it can be tested outside the editor.
	/// </summary>
	public static class TriangleStripper
	{
		// Bytes in the exported C: a vertex index is a uint16_t, and each strip has a uint16_t
		// length. A submesh with a colour per triangle has a uint8_t for each triangle a strip
		// makes, degenerate ones included.
		private const int VertexBytes = 2;
		private const int StripBytes = 2;

		/// <summary>
		/// Strips the triangles; each one's vertices are in front-face order. triangleBytes is
		/// what each triangle a strip makes costs besides its vertex: 1 for a submesh with a
		/// colour per triangle, else 0.
		/// </summary>
		public static List<List<T>> Strip<T>(IReadOnlyList<(T a, T b, T c)> triangles, IEqualityComparer<T> comparer = null, int triangleBytes = 0)
		{
			// Work on vertex ids
			var ids = new Dictionary<T, int>(comparer ?? EqualityComparer<T>.Default);
			var vertices = new List<T>();
			int Id(T v)
			{
				if (!ids.TryGetValue(v, out var id))
				{
					id = vertices.Count;
					ids.Add(v, id);
					vertices.Add(v);
				}
				return id;
			}

			var tris = new int[triangles.Count][];
			for (int i = 0; i < triangles.Count; ++i)
			{
				tris[i] = new[] { Id(triangles[i].a), Id(triangles[i].b), Id(triangles[i].c) };
			}

			var stripper = new Stripper(tris);
			List<List<int>> best = null;
			int bestBytes = int.MaxValue;
			foreach (bool allStarts in new[] { true, false })
			{
				foreach (bool preferLowValence in new[] { false, true })
				{
					var strips = stripper.Run(allStarts, preferLowValence);
					int bytes = Bytes(strips, triangleBytes);
					if (bytes < bestBytes)
					{
						best = strips;
						bestBytes = bytes;
					}
				}
			}

			var result = new List<List<T>>(best.Count);
			foreach (var strip in best)
			{
				result.Add(strip.ConvertAll(id => vertices[id]));
			}
			return result;
		}

		private static int Bytes(List<List<int>> strips, int triangleBytes)
		{
			int bytes = 0;
			foreach (var strip in strips) bytes += strip.Count * VertexBytes + (strip.Count - 2) * triangleBytes + StripBytes;
			return bytes;
		}

		// The triangle a strip draws at index i (its winding included)
		private static (int, int, int) StripTriangle(List<int> strip, int i)
		{
			return (i & 1) == 0 ? (strip[i], strip[i + 1], strip[i + 2]) : (strip[i + 1], strip[i], strip[i + 2]);
		}

		private static bool SameWinding((int, int, int) t, int[] tri)
		{
			for (int r = 0; r < 3; ++r)
			{
				if (t.Item1 == tri[r] && t.Item2 == tri[(r + 1) % 3] && t.Item3 == tri[(r + 2) % 3]) return true;
			}
			return false;
		}

		private sealed class Stripper
		{
			private readonly int[][] _tris;
			// Directed edge (a << 32 | b) to the triangles that have it
			private readonly Dictionary<long, List<int>> _edges = new ();
			private bool[] _used;
			// Triangles taken by the strip being grown, marked with the current trial's number
			private readonly int[] _taken;
			private int _trial;

			public Stripper(int[][] tris)
			{
				_tris = tris;
				_taken = new int[tris.Length];
				for (int t = 0; t < tris.Length; ++t)
				{
					for (int e = 0; e < 3; ++e)
					{
						long key = Key(tris[t][e], tris[t][(e + 1) % 3]);
						if (!_edges.TryGetValue(key, out var list)) _edges.Add(key, list = new List<int>());
						list.Add(t);
					}
				}
			}

			private static long Key(int a, int b) => ((long)a << 32) | (uint)b;

			private bool Free(int t) => !_used[t] && _taken[t] != _trial;

			// The free triangles other than t across the edge a-b (either direction: the
			// winding check when one is added to a strip sorts out which can be used)
			private IEnumerable<int> Across(int t, int a, int b)
			{
				if (_edges.TryGetValue(Key(b, a), out var list))
				{
					foreach (int n in list) if (n != t && Free(n)) yield return n;
				}
				if (_edges.TryGetValue(Key(a, b), out list))
				{
					foreach (int n in list) if (n != t && Free(n)) yield return n;
				}
			}

			// Number of free triangles adjacent to t
			private int Valence(int t)
			{
				var tri = _tris[t];
				int count = 0;
				for (int e = 0; e < 3; ++e)
				{
					foreach (int _ in Across(t, tri[e], tri[(e + 1) % 3])) ++count;
				}
				return count;
			}

			private static int Third(int[] tri, int a, int b)
			{
				foreach (int v in tri) if (v != a && v != b) return v;
				return -1;
			}

			public List<List<int>> Run(bool allStarts, bool preferLowValence)
			{
				_used = new bool[_tris.Length];
				Array.Clear(_taken, 0, _taken.Length);
				_trial = 0;
				var strips = new List<List<int>>();
				int remaining = _tris.Length;
				var valences = new int[_tris.Length];

				while (remaining > 0)
				{
					// Candidate starts: every free triangle, or only the least connected ones
					// (strips are best started at the edges of what is left)
					++_trial;
					int minValence = int.MaxValue;
					for (int t = 0; t < _tris.Length; ++t)
					{
						if (_used[t]) continue;
						valences[t] = Valence(t);
						if (valences[t] < minValence) minValence = valences[t];
					}

					List<int> best = null;
					List<int> bestTris = null;
					int bestScore = int.MinValue;
					int bestValence = int.MaxValue;
					for (int t = 0; t < _tris.Length; ++t)
					{
						if (_used[t] || (!allStarts && valences[t] != minValence)) continue;
						for (int r = 0; r < 3; ++r)
						{
							var stripTris = new List<int>();
							var strip = Grow(t, r, preferLowValence, stripTris);
							// Bytes saved over drawing each triangle as a strip of its own
							int score = stripTris.Count * (3 * VertexBytes + StripBytes) - (strip.Count * VertexBytes + StripBytes);
							if (score > bestScore || (score == bestScore && valences[t] < bestValence))
							{
								best = strip;
								bestTris = stripTris;
								bestScore = score;
								bestValence = valences[t];
							}
						}
					}

					foreach (int t in bestTris) _used[t] = true;
					remaining -= bestTris.Count;
					strips.Add(best);
				}

				return strips;
			}

			private List<int> Grow(int start, int rotation, bool preferLowValence, List<int> stripTris)
			{
				++_trial;
				var tri = _tris[start];
				var strip = new List<int> { tri[rotation], tri[(rotation + 1) % 3], tri[(rotation + 2) % 3] };
				stripTris.Add(start);
				_taken[start] = _trial;

				while (true)
				{
					int last = stripTris[stripTris.Count - 1];
					int n = strip.Count;
					int a = strip[n - 3]; // the last triangle is always the last three vertices
					int b = strip[n - 2];
					int c = strip[n - 1];

					// Leave across b-c as usual, or across a-c with a swap
					int bestNext = -1;
					bool bestSwap = false;
					int bestValence = int.MaxValue;
					foreach (bool swap in new[] { false, true })
					{
						foreach (int next in Across(last, swap ? a : b, c))
						{
							int w = Third(_tris[next], swap ? a : b, c);
							var trial = swap ? new List<int> { a, c, w } : new List<int> { b, c, w };
							// The parity the new triangle lands on: a swap shifts it by one
							int index = swap ? n - 1 : n - 2;
							var drawn = (index & 1) == 0 ? (trial[0], trial[1], trial[2]) : (trial[1], trial[0], trial[2]);
							if (!SameWinding(drawn, _tris[next])) continue;

							int valence = preferLowValence ? Valence(next) : 0;
							// Without the valence preference, a plain continuation beats a swap
							if (bestNext < 0 || valence < bestValence)
							{
								bestNext = next;
								bestSwap = swap;
								bestValence = valence;
							}
						}
					}
					if (bestNext < 0) break;

					if (bestSwap)
					{
						// a b c -> a b a c: a degenerate, then the same triangle with a-c newest
						strip.Insert(n - 1, a);
						b = a;
					}
					strip.Add(Third(_tris[bestNext], b, c));
					stripTris.Add(bestNext);
					_taken[bestNext] = _trial;
				}

				return strip;
			}
		}

		/// <summary>
		/// Checks that strips draw exactly the triangles given, each once and with its winding,
		/// plus only degenerate triangles. Returns null if so, or what is wrong.
		/// </summary>
		public static string Verify<T>(IReadOnlyList<(T a, T b, T c)> triangles, List<List<T>> strips, IEqualityComparer<T> comparer = null)
		{
			comparer ??= EqualityComparer<T>.Default;
			var ids = new Dictionary<T, int>(comparer);
			int Id(T v)
			{
				if (!ids.TryGetValue(v, out var id)) ids.Add(v, id = ids.Count);
				return id;
			}

			// Canonical form of a wound triangle: rotated so its smallest id is first
			(int, int, int) Canonical(int x, int y, int z)
			{
				if (x <= y && x <= z) return (x, y, z);
				if (y <= x && y <= z) return (y, z, x);
				return (z, x, y);
			}

			var expected = new Dictionary<(int, int, int), int>();
			foreach (var t in triangles)
			{
				var key = Canonical(Id(t.a), Id(t.b), Id(t.c));
				expected.TryGetValue(key, out int count);
				expected[key] = count + 1;
			}

			foreach (var strip in strips)
			{
				if (strip.Count < 3) return "a strip has fewer than 3 vertices";
				var s = strip.ConvertAll(Id);
				for (int i = 0; i + 2 < s.Count; ++i)
				{
					var (x, y, z) = StripTriangle(s, i);
					if (x == y || y == z || x == z) continue; // degenerate: culled
					var key = Canonical(x, y, z);
					if (!expected.TryGetValue(key, out int count) || count == 0) return $"a strip draws a triangle that is not in the input, or draws one twice: {x} {y} {z}";
					expected[key] = count - 1;
				}
			}

			foreach (var pair in expected)
			{
				if (pair.Value != 0) return $"a triangle is missing from the strips: {pair.Key}";
			}
			return null;
		}
	}
}
