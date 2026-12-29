using System;

namespace SR
{
	/// <summary>The threads that 3D is drawn on in an SR.Texture, and so in an SR.Screen.</summary>
	public static class Threads
	{
		/// <summary>
		/// How many threads, the calling one included: as many as there are processors, until it is set. 1 is the
		/// calling thread alone. It counts from each texture's next frame on, and until the scripts are reloaded.
		/// </summary>
		/// <remarks>An SR.Backbuffer made with new, not an SR.Texture's, is drawn on the calling thread.</remarks>
		/// <exception cref="ArgumentOutOfRangeException">It is set to less than 1 or more than 64.</exception>
		public static int count
		{
			get => (int)Native.sr_unity_threads();
			set
			{
				if (value < 1 || value > Native.SR_UNITY_THREADS_MAX) { throw new ArgumentOutOfRangeException(nameof(count), value, $"It must be from 1 to {Native.SR_UNITY_THREADS_MAX}."); }
				Native.sr_unity_set_threads((uint)value);
			}
		}
	}
}
