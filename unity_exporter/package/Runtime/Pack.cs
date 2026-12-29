using UnityEngine;

namespace SR
{
	/// <summary>
	/// A .srpack file in the project, as Unity imports it (PackImporter.cs): give a script a field of this type and
	/// drag the file onto it.
	/// </summary>
	public sealed class Pack : ScriptableObject
	{
		[SerializeField, HideInInspector] private byte[] bytes;

		private Assets _assets;

		/// <summary>
		/// What is in the pack, loaded when first asked for. It isn't to be disposed of: it stays until the scripts are
		/// reloaded, so that worlds and Refs outlive this object, which Unity unloads and imports again as it likes.
		/// </summary>
		public Assets assets
		{
			get
			{
				if (!_assets.exists) { _assets = Assets.Load(bytes, Library.PackKind); }
				return _assets;
			}
		}

		// Another import's bytes are another pack.
		private void OnEnable() => _assets = default;

		internal static Pack Of(byte[] bytes)
		{
			var pack = CreateInstance<Pack>();
			pack.bytes = bytes;
			return pack;
		}
	}
}
