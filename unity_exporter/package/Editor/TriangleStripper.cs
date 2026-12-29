using System;
using System.Collections.Generic;

namespace SrBackbuffer.Editor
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
	/// orientation, keeping the cheapest result overall. That costs about the square of the
	/// triangles for each strip, so past ExhaustiveTriangles each strip is grown only from a few
	/// of the least connected triangles, next to the strips already made, which costs about as
	/// much as the triangles.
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

		// The most triangles a submesh strips trying every start for every strip: the teapot's
		// 1560, the most of any mesh in the repository, so that they re-export as they are, takes
		// a second and a half.
		private const int ExhaustiveTriangles = 1600;

		// How many of the least connected triangles each strip is grown from past
		// ExhaustiveTriangles: 16 strips the repository's meshes within half a percent of the
		// bytes trying every start does, and 150000 triangles in about two seconds.
		private const int BoundedStarts = 16;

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
			var starts = tris.Length <= ExhaustiveTriangles ? new[] { Starts.All, Starts.LeastConnected } : new[] { Starts.FewLeastConnected };
			List<List<int>> best = null;
			int bestBytes = int.MaxValue;
			foreach (var start in starts)
			{
				foreach (bool preferLowValence in new[] { false, true })
				{
					var strips = stripper.Run(start, preferLowValence);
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

		private static bool SameWinding(int x, int y, int z, int[] tri)
		{
			for (int r = 0; r < 3; ++r)
			{
				if (x == tri[r] && y == tri[(r + 1) % 3] && z == tri[(r + 2) % 3]) return true;
			}
			return false;
		}

		// Which free triangles each strip is grown from: every one, those least connected, or a
		// few of those least connected (BoundedStarts), the ones next to the last strip first.
		private enum Starts { All, LeastConnected, FewLeastConnected }

		// A long's own hash is its halves xored, the same for every edge whose two vertex ids
		// xor alike, which neighbouring vertices often do: lookups then walk long chains, and
		// stripping takes about the square of the triangles.
		private sealed class EdgeComparer : IEqualityComparer<long>
		{
			public bool Equals(long x, long y) => x == y;
			public int GetHashCode(long key) => (int)(((ulong)key * 0x9E3779B97F4A7C15UL) >> 32);
		}

		private sealed class Stripper
		{
			private readonly int[][] _tris;
			// Directed edge (a << 32 | b) to the triangles that have it
			private readonly Dictionary<long, List<int>> _edges = new (new EdgeComparer());
			private bool[] _used;
			// Triangles taken by the strip being grown, marked with the current trial's number
			private readonly int[] _taken;
			private int _trial;
			// The free triangles across the edge Grow leaves by, reused
			private readonly List<int> _across = new ();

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

			// Puts into across the free triangles other than t across the edge a-b, b-a's first
			// (either direction: the winding check when one is added to a strip sorts out which
			// can be used)
			private void Across(int t, int a, int b, List<int> across)
			{
				across.Clear();
				if (_edges.TryGetValue(Key(b, a), out var list))
				{
					foreach (int n in list) if (n != t && Free(n)) across.Add(n);
				}
				if (_edges.TryGetValue(Key(a, b), out list))
				{
					foreach (int n in list) if (n != t && Free(n)) across.Add(n);
				}
			}

			private int CountAcross(int t, int a, int b)
			{
				int count = 0;
				if (_edges.TryGetValue(Key(b, a), out var list))
				{
					foreach (int n in list) if (n != t && Free(n)) ++count;
				}
				if (_edges.TryGetValue(Key(a, b), out list))
				{
					foreach (int n in list) if (n != t && Free(n)) ++count;
				}
				return count;
			}

			// Number of free triangles adjacent to t
			private int Valence(int t)
			{
				var tri = _tris[t];
				return CountAcross(t, tri[0], tri[1]) + CountAcross(t, tri[1], tri[2]) + CountAcross(t, tri[2], tri[0]);
			}

			private static int Third(int[] tri, int a, int b)
			{
				foreach (int v in tri) if (v != a && v != b) return v;
				return -1;
			}

			public List<List<int>> Run(Starts starts, bool preferLowValence)
			{
				_used = new bool[_tris.Length];
				Array.Clear(_taken, 0, _taken.Length);
				_trial = 0;
				return starts == Starts.FewLeastConnected ? RunBounded(preferLowValence) : RunExhaustive(starts == Starts.All, preferLowValence);
			}

			private List<List<int>> RunExhaustive(bool allStarts, bool preferLowValence)
			{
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
							int score = Score(strip, stripTris);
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

			// Bytes a strip saves over drawing each of its triangles as a strip of its own
			private static int Score(List<int> strip, List<int> stripTris) => stripTris.Count * (3 * VertexBytes + StripBytes) - (strip.Count * VertexBytes + StripBytes);

			// Each strip grown from BoundedStarts of the least connected free triangles, those
			// whose valence fell last first, which are next to the strip made last. The valences
			// are kept as triangles are used rather than counted again for each strip, and each
			// free triangle is on the stack of its valence (3 or more together); a stack's other
			// entries are stale, and skipped when they come to the top.
			private List<List<int>> RunBounded(bool preferLowValence)
			{
				const int stacks = 4;
				var strips = new List<List<int>>();
				int remaining = _tris.Length;
				var valences = new int[_tris.Length];
				var byValence = new List<int>[stacks];
				for (int v = 0; v < stacks; ++v) byValence[v] = new List<int>();
				int StackOf(int valence) => Math.Min(valence, stacks - 1);

				++_trial;
				for (int t = _tris.Length - 1; t >= 0; --t)
				{
					valences[t] = Valence(t);
					byValence[StackOf(valences[t])].Add(t);
				}

				var candidates = new List<int>();
				var across = new List<int>();
				while (remaining > 0)
				{
					// The first BoundedStarts free triangles of the lowest stack that has any
					candidates.Clear();
					for (int v = 0; v < stacks && candidates.Count == 0; ++v)
					{
						var stack = byValence[v];
						while (stack.Count > 0 && candidates.Count < BoundedStarts)
						{
							int t = stack[stack.Count - 1];
							stack.RemoveAt(stack.Count - 1);
							if (!_used[t] && StackOf(valences[t]) == v) candidates.Add(t);
						}
					}

					List<int> best = null;
					List<int> bestTris = null;
					int bestScore = int.MinValue;
					foreach (int t in candidates)
					{
						for (int r = 0; r < 3; ++r)
						{
							var stripTris = new List<int>();
							var strip = Grow(t, r, preferLowValence, stripTris);
							int score = Score(strip, stripTris);
							if (score > bestScore)
							{
								best = strip;
								bestTris = stripTris;
								bestScore = score;
							}
						}
					}

					foreach (int t in bestTris) _used[t] = true;
					remaining -= bestTris.Count;
					strips.Add(best);

					// The candidates not used go back as they were, then the neighbours whose
					// valence fell go on top.
					for (int i = candidates.Count - 1; i >= 0; --i)
					{
						int t = candidates[i];
						if (!_used[t]) byValence[StackOf(valences[t])].Add(t);
					}
					++_trial;
					foreach (int t in bestTris)
					{
						var tri = _tris[t];
						for (int e = 0; e < 3; ++e)
						{
							Across(t, tri[e], tri[(e + 1) % 3], across);
							foreach (int n in across)
							{
								int valence = Valence(n);
								if (valence == valences[n]) continue;
								valences[n] = valence;
								byValence[StackOf(valence)].Add(n);
							}
						}
					}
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
					for (int s = 0; s < 2; ++s)
					{
						bool swap = s == 1;
						int p = swap ? a : b;
						Across(last, p, c, _across);
						foreach (int next in _across)
						{
							int w = Third(_tris[next], p, c);
							// The parity the new triangle lands on: a swap shifts it by one
							int index = swap ? n - 1 : n - 2;
							bool drawn = (index & 1) == 0 ? SameWinding(p, c, w, _tris[next]) : SameWinding(c, p, w, _tris[next]);
							if (!drawn) continue;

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
