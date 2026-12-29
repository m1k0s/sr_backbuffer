using UnityEngine;

namespace SR
{
	/// <summary>
	/// Turns Unity's positions, rotations and cameras into the library's, and back. Unity's z is away from the
	/// viewer and the library's towards it, so each is mirrored in z, as the exporter mirrors what it exports:
	/// what is beside a GameObject in Unity is beside its node in a world.
	/// </summary>
	public static class Convert
	{
		// A quaternion's members are 2.30.
		private const float QuaternionOne = 1 << 30;

		/// <summary>A position or a direction.</summary>
		public static Vector3 ToSR(UnityEngine.Vector3 v) => new (v.x, v.y, -v.z);

		/// <summary>A rotation, which must be of length 1, as Unity's are.</summary>
		public static Quaternion ToSR(UnityEngine.Quaternion q)
		{
			// Rounding a member of 1 up would pass 1.
			static int Unit(float value) => (int)(Mathf.Clamp(value, -1.0f, 1.0f) * QuaternionOne);
			return new Quaternion { x = Unit(-q.x), y = Unit(-q.y), z = Unit(q.z), w = Unit(q.w) };
		}

		/// <summary>A matrix that places something, such as Transform.localToWorldMatrix.</summary>
		public static Transform ToSR(Matrix4x4 matrix)
		{
			var mirror = Matrix4x4.Scale(new UnityEngine.Vector3(1.0f, 1.0f, -1.0f));
			var mirrored = mirror * matrix * mirror;
			var transform = new Transform { t = new Vector3(mirrored.m03, mirrored.m13, mirrored.m23) };
			for (int row = 0; row < 3; ++row)
			{
				for (int column = 0; column < 3; ++column) { transform.m[row, column] = mirrored[row, column]; }
			}
			return transform;
		}

		/// <summary>Where a GameObject is in the world, with its scale.</summary>
		public static Transform ToSR(UnityEngine.Transform transform) => ToSR(transform.localToWorldMatrix);

		/// <summary>Where a GameObject is in its parent, for Node.placement.</summary>
		public static Placement ToPlacement(UnityEngine.Transform transform)
		{
			var scale = transform.localScale;
			return new Placement
			{
				position = ToSR(transform.localPosition), rotation = ToSR(transform.localRotation), scale = new Vector3(scale.x, scale.y, scale.z),
			};
		}

		/// <summary>
		/// A camera, for a picture of a size in pixels, whose shape stands in for the camera's own aspect. An
		/// orthographic one's near plane is drawn as it is, and a perspective one's must be over 0.
		/// </summary>
		public static Camera ToSR(UnityEngine.Camera camera, int width, int height)
		{
			var place = camera.transform;
			Fixed aspect = (float)width / height;
			Fixed tall = 2.0f * camera.orthographicSize;
			return new Camera
			{
				transform = ToSR(Matrix4x4.TRS(place.position, place.rotation, UnityEngine.Vector3.one)),
				projection = camera.orthographic
					? Projection.Orthographic(tall * aspect, tall, camera.nearClipPlane, camera.farClipPlane)
					: Projection.Perspective(camera.fieldOfView, aspect, camera.nearClipPlane, camera.farClipPlane),
				halfWidth = width / 2.0f,
				halfHeight = height / 2.0f,
			};
		}

		/// <summary>A position or a direction, as Unity has it.</summary>
		public static UnityEngine.Vector3 ToUnity(Vector3 v) => new ((float)v.x, (float)v.y, -(float)v.z);

		/// <summary>A rotation, as Unity has it.</summary>
		public static UnityEngine.Quaternion ToUnity(Quaternion q)
		{
			return new UnityEngine.Quaternion(-q.x / QuaternionOne, -q.y / QuaternionOne, q.z / QuaternionOne, q.w / QuaternionOne);
		}

		/// <summary>A transform as the matrix that Unity would place something with.</summary>
		public static Matrix4x4 ToUnity(in Transform transform)
		{
			var matrix = Matrix4x4.identity;
			for (int row = 0; row < 3; ++row)
			{
				for (int column = 0; column < 3; ++column) { matrix[row, column] = (float)transform.m[row, column]; }
			}
			matrix.m03 = (float)transform.t.x;
			matrix.m13 = (float)transform.t.y;
			matrix.m23 = (float)transform.t.z;
			var mirror = Matrix4x4.Scale(new UnityEngine.Vector3(1.0f, 1.0f, -1.0f));
			return mirror * matrix * mirror;
		}
	}
}
