//! Clean-room F-35B EFM Layer 1: Math utilities, frame transforms, and flat-array N-D LUTs.
//! Coordinate system: Enfusion left-handed body frame (+X Right, +Y Up, +Z Forward).
//! Zero heap allocations in all runtime evaluation methods.

class F35EFM_Math
{
	static const float PI = 3.14159265358979;
	static const float TWO_PI = 6.28318530717959;
	static const float HALF_PI = 1.57079632679490;
	static const float DEG2RAD = 0.01745329251994;
	static const float RAD2DEG = 57.29577951308232;
	static const float GRAVITY = 9.80665;
	static const float MS_TO_KT = 1.94384449244060;
	static const float KT_TO_MS = 0.51444444444444;
	static const float M_TO_FT = 3.28083989501312;
	static const float FT_TO_M = 0.3048;
	static const float EPS = 1.0e-6;

	static float Clamp(float v, float lo, float hi)
	{
		if (v < lo)
			return lo;
		if (v > hi)
			return hi;
		return v;
	}

	static float Clamp01(float v)
	{
		if (v < 0.0)
			return 0.0;
		if (v > 1.0)
			return 1.0;
		return v;
	}

	static float Abs(float v)
	{
		if (v < 0.0)
			return -v;
		return v;
	}

	static float Min(float a, float b)
	{
		if (a < b)
			return a;
		return b;
	}

	static float Max(float a, float b)
	{
		if (a > b)
			return a;
		return b;
	}

	static float Sign(float v)
	{
		if (v > 0.0)
			return 1.0;
		if (v < 0.0)
			return -1.0;
		return 0.0;
	}

	static float Lerp(float a, float b, float t)
	{
		return a + (b - a) * t;
	}

	static float InvLerp(float a, float b, float v)
	{
		float d = b - a;
		if (Abs(d) < EPS)
			return 0.0;
		return Clamp01((v - a) / d);
	}

	static float SmoothStep(float e0, float e1, float x)
	{
		float t = InvLerp(e0, e1, x);
		return t * t * (3.0 - 2.0 * t);
	}

	static float SlewToward(float current, float target, float maxRatePerSec, float dt)
	{
		float maxStep = maxRatePerSec * dt;
		float delta = target - current;
		if (delta > maxStep)
			return current + maxStep;
		if (delta < -maxStep)
			return current - maxStep;
		return target;
	}

	static float WrapAngleRad(float angleRad)
	{
		float a = angleRad;
		while (a > PI)
			a -= TWO_PI;
		while (a < -PI)
			a += TWO_PI;
		return a;
	}

	static float SafeDiv(float num, float den, float fallback)
	{
		if (Abs(den) < EPS)
			return fallback;
		return num / den;
	}

	static bool IsFinite(float v)
	{
		if (v != v)
			return false;
		if (v > 1.0e30 || v < -1.0e30)
			return false;
		return true;
	}

	static bool IsFiniteVec(vector v)
	{
		return IsFinite(v[0]) && IsFinite(v[1]) && IsFinite(v[2]);
	}

	static float VectorDot(vector a, vector b)
	{
		return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
	}

	static vector VectorCross(vector a, vector b)
	{
		return Vector(
			a[1] * b[2] - a[2] * b[1],
			a[2] * b[0] - a[0] * b[2],
			a[0] * b[1] - a[1] * b[0]
		);
	}

	static float VectorLenSq(vector v)
	{
		return v[0] * v[0] + v[1] * v[1] + v[2] * v[2];
	}

	static float VectorLen(vector v)
	{
		return Math.Sqrt(VectorLenSq(v));
	}

	static vector VectorNormalizeSafe(vector v, vector fallback)
	{
		float lsq = VectorLenSq(v);
		if (lsq < EPS * EPS)
			return fallback;
		float invL = 1.0 / Math.Sqrt(lsq);
		return Vector(v[0] * invL, v[1] * invL, v[2] * invL);
	}

	//! Transform a direction vector from world space to entity body space
	//! using the orthonormal basis matrix mat[0]=right(+X), mat[1]=up(+Y), mat[2]=fwd(+Z).
	static vector TransformDirToLocal(vector worldDir, vector mat[4])
	{
		return Vector(
			VectorDot(worldDir, mat[0]),
			VectorDot(worldDir, mat[1]),
			VectorDot(worldDir, mat[2])
		);
	}

	//! Transform a direction vector from entity body space to world space.
	static vector TransformDirToWorld(vector localDir, vector mat[4])
	{
		return mat[0] * localDir[0] + mat[1] * localDir[1] + mat[2] * localDir[2];
	}

	//! Transform a point from entity body space to world space.
	static vector TransformPointToWorld(vector localPt, vector mat[4])
	{
		return mat[3] + TransformDirToWorld(localPt, mat);
	}

	//! Copies a 4-vector world transform matrix without heap allocation.
	static void CopyTransform(vector src[4], vector dst[4])
	{
		dst[0] = src[0];
		dst[1] = src[1];
		dst[2] = src[2];
		dst[3] = src[3];
	}

	//! Integrates an orthonormal basis matrix mat[0..2] forward by dt using Rodrigues' formula
	//! and Gram-Schmidt orthonormalization (Enfusion left-handed frame: Up x Fwd = Right, Fwd x Right = Up).
	static void IntegrateBasisMatrix(vector mat[4], vector omegaWorld, float dt)
	{
		float wMag = VectorLen(omegaWorld);
		float angle = wMag * dt;
		if (angle <= 1.0e-7)
			return;

		vector k = omegaWorld * (1.0 / wMag);
		float c = Math.Cos(angle);
		float s = Math.Sin(angle);
		float omc = 1.0 - c;

		for (int i = 0; i < 3; i++)
		{
			vector v = mat[i];
			float kv = VectorDot(k, v);
			mat[i] = v * c + VectorCross(k, v) * s + k * (kv * omc);
		}

		mat[2] = VectorNormalizeSafe(mat[2], Vector(0.0, 0.0, 1.0));
		mat[0] = VectorNormalizeSafe(VectorCross(mat[1], mat[2]), Vector(1.0, 0.0, 0.0));
		mat[1] = VectorCross(mat[2], mat[0]);
	}

	//! Enfusion body angular velocity (-q, +r, -p) -> aerospace rates (p_roll, q_pitch, r_yaw).
	static vector EnfusionOmegaToAeroRates(vector omegaBody)
	{
		return Vector(-omegaBody[2], -omegaBody[0], omegaBody[1]);
	}

	//! Aerospace rates (p_roll, q_pitch, r_yaw) -> Enfusion body angular velocity (-q, +r, -p).
	static vector AeroRatesToEnfusionOmega(float pRoll, float qPitch, float rYaw)
	{
		return Vector(-qPitch, rYaw, -pRoll);
	}

	//! Aerospace moments (L_roll right-wing-down+, M_pitch nose-up+, N_yaw nose-right+)
	//! -> Enfusion body torque tau = (-M_pitch, +N_yaw, -L_roll).
	static vector AeroMomentsToEnfusionTorque(float rollMomentL, float pitchMomentM, float yawMomentN)
	{
		return Vector(-pitchMomentM, yawMomentN, -rollMomentL);
	}

	//! Compute angle of attack (alpha) and sideslip (beta) in radians from body-frame relative air velocity.
	//! Body frame: +X Right, +Y Up, +Z Forward.
	static void ComputeAlphaBeta(vector vRelBody, out float alphaRad, out float betaRad, out float speedMs)
	{
		float vx = vRelBody[0];
		float vy = vRelBody[1];
		float vz = vRelBody[2];
		speedMs = Math.Sqrt(vx * vx + vy * vy + vz * vz);
		if (speedMs < 0.25)
		{
			alphaRad = 0.0;
			betaRad = 0.0;
			return;
		}
		alphaRad = Math.Atan2(-vy, vz);
		float vHoriz = Math.Sqrt(vy * vy + vz * vz);
		betaRad = Math.Atan2(vx, vHoriz);
	}

	static float SafePow(float baseVal, float exponent)
	{
		if (baseVal <= EPS)
			return 0.0;
		return Math.Pow(baseVal, exponent);
	}

	static float ClampFinite(float v, float lo, float hi, float fallback)
	{
		if (!IsFinite(v))
			return fallback;
		return Clamp(v, lo, hi);
	}
}

//! Pre-allocated 1D lookup table with uniform or non-uniform breakpoints.
//! Zero allocations during Sample().
class F35EFM_LUT1D
{
	protected ref array<float> m_aX;
	protected ref array<float> m_aY;
	protected int m_iNX;

	void F35EFM_LUT1D()
	{
		m_aX = new array<float>();
		m_aY = new array<float>();
		m_iNX = 0;
	}

	void Build(array<float> xGrid, array<float> yData)
	{
		m_aX.Clear();
		m_aY.Clear();
		int n = xGrid.Count();
		if (n < 2 || yData.Count() != n)
			return;
		m_iNX = n;
		for (int i = 0; i < n; i++)
		{
			m_aX.Insert(xGrid[i]);
			m_aY.Insert(yData[i]);
		}
	}

	float Sample(float x)
	{
		if (m_iNX < 2)
			return 0.0;
		if (x <= m_aX[0])
			return m_aY[0];
		if (x >= m_aX[m_iNX - 1])
			return m_aY[m_iNX - 1];

		int lo = 0;
		int hi = m_iNX - 1;
		while (hi - lo > 1)
		{
			int mid = (lo + hi) >> 1;
			if (x >= m_aX[mid])
				lo = mid;
			else
				hi = mid;
		}
		float x0 = m_aX[lo];
		float x1 = m_aX[hi];
		float t = (x - x0) / (x1 - x0);
		return m_aY[lo] + (m_aY[hi] - m_aY[lo]) * t;
	}

	int Count()
	{
		return m_iNX;
	}
}

//! Pre-allocated 2D lookup table stored as a flat row-major float array: y[ix * ny + iy].
//! Zero allocations during Sample().
class F35EFM_LUT2D
{
	protected ref array<float> m_aX;
	protected ref array<float> m_aY;
	protected ref array<float> m_aZ;
	protected int m_iNX;
	protected int m_iNY;

	void F35EFM_LUT2D()
	{
		m_aX = new array<float>();
		m_aY = new array<float>();
		m_aZ = new array<float>();
		m_iNX = 0;
		m_iNY = 0;
	}

	void Build(array<float> xGrid, array<float> yGrid, array<float> zFlat)
	{
		m_aX.Clear();
		m_aY.Clear();
		m_aZ.Clear();
		int nx = xGrid.Count();
		int ny = yGrid.Count();
		if (nx < 2 || ny < 2 || zFlat.Count() != nx * ny)
			return;
		m_iNX = nx;
		m_iNY = ny;
		for (int i = 0; i < nx; i++)
			m_aX.Insert(xGrid[i]);
		for (int j = 0; j < ny; j++)
			m_aY.Insert(yGrid[j]);
		int total = nx * ny;
		for (int k = 0; k < total; k++)
			m_aZ.Insert(zFlat[k]);
	}

	float Sample(float x, float y)
	{
		if (m_iNX < 2 || m_iNY < 2)
			return 0.0;

		float xc = F35EFM_Math.Clamp(x, m_aX[0], m_aX[m_iNX - 1]);
		float yc = F35EFM_Math.Clamp(y, m_aY[0], m_aY[m_iNY - 1]);

		int ix0 = 0;
		int ix1 = m_iNX - 1;
		while (ix1 - ix0 > 1)
		{
			int mx = (ix0 + ix1) >> 1;
			if (xc >= m_aX[mx])
				ix0 = mx;
			else
				ix1 = mx;
		}
		int iy0 = 0;
		int iy1 = m_iNY - 1;
		while (iy1 - iy0 > 1)
		{
			int my = (iy0 + iy1) >> 1;
			if (yc >= m_aY[my])
				iy0 = my;
			else
				iy1 = my;
		}

		float tx = (xc - m_aX[ix0]) / (m_aX[ix1] - m_aX[ix0]);
		float ty = (yc - m_aY[iy0]) / (m_aY[iy1] - m_aY[iy0]);

		int row0 = ix0 * m_iNY;
		int row1 = ix1 * m_iNY;
		float z00 = m_aZ[row0 + iy0];
		float z01 = m_aZ[row0 + iy1];
		float z10 = m_aZ[row1 + iy0];
		float z11 = m_aZ[row1 + iy1];

		float z0 = z00 + (z01 - z00) * ty;
		float z1 = z10 + (z11 - z10) * ty;
		return z0 + (z1 - z0) * tx;
	}
}

//! Pre-allocated 3D lookup table stored as a flat row-major float array:
//! data[(ix * ny + iy) * nz + iz]. Zero allocations during Sample().
class F35EFM_LUT3D
{
	protected ref array<float> m_aX;
	protected ref array<float> m_aY;
	protected ref array<float> m_aZ;
	protected ref array<float> m_aV;
	protected int m_iNX;
	protected int m_iNY;
	protected int m_iNZ;

	void F35EFM_LUT3D()
	{
		m_aX = new array<float>();
		m_aY = new array<float>();
		m_aZ = new array<float>();
		m_aV = new array<float>();
		m_iNX = 0;
		m_iNY = 0;
		m_iNZ = 0;
	}

	void Build(array<float> xGrid, array<float> yGrid, array<float> zGrid, array<float> vFlat)
	{
		m_aX.Clear();
		m_aY.Clear();
		m_aZ.Clear();
		m_aV.Clear();
		int nx = xGrid.Count();
		int ny = yGrid.Count();
		int nz = zGrid.Count();
		if (nx < 2 || ny < 2 || nz < 2 || vFlat.Count() != nx * ny * nz)
			return;
		m_iNX = nx;
		m_iNY = ny;
		m_iNZ = nz;
		for (int i = 0; i < nx; i++)
			m_aX.Insert(xGrid[i]);
		for (int j = 0; j < ny; j++)
			m_aY.Insert(yGrid[j]);
		for (int k = 0; k < nz; k++)
			m_aZ.Insert(zGrid[k]);
		int total = nx * ny * nz;
		for (int m = 0; m < total; m++)
			m_aV.Insert(vFlat[m]);
	}

	float Sample(float x, float y, float z)
	{
		if (m_iNX < 2 || m_iNY < 2 || m_iNZ < 2)
			return 0.0;

		float xc = F35EFM_Math.Clamp(x, m_aX[0], m_aX[m_iNX - 1]);
		float yc = F35EFM_Math.Clamp(y, m_aY[0], m_aY[m_iNY - 1]);
		float zc = F35EFM_Math.Clamp(z, m_aZ[0], m_aZ[m_iNZ - 1]);

		int ix0 = 0;
		int ix1 = m_iNX - 1;
		while (ix1 - ix0 > 1)
		{
			int mx = (ix0 + ix1) >> 1;
			if (xc >= m_aX[mx])
				ix0 = mx;
			else
				ix1 = mx;
		}
		int iy0 = 0;
		int iy1 = m_iNY - 1;
		while (iy1 - iy0 > 1)
		{
			int my = (iy0 + iy1) >> 1;
			if (yc >= m_aY[my])
				iy0 = my;
			else
				iy1 = my;
		}
		int iz0 = 0;
		int iz1 = m_iNZ - 1;
		while (iz1 - iz0 > 1)
		{
			int mz = (iz0 + iz1) >> 1;
			if (zc >= m_aZ[mz])
				iz0 = mz;
			else
				iz1 = mz;
		}

		float tx = (xc - m_aX[ix0]) / (m_aX[ix1] - m_aX[ix0]);
		float ty = (yc - m_aY[iy0]) / (m_aY[iy1] - m_aY[iy0]);
		float tz = (zc - m_aZ[iz0]) / (m_aZ[iz1] - m_aZ[iz0]);

		int strideY = m_iNZ;
		int strideX = m_iNY * m_iNZ;
		int b00 = ix0 * strideX + iy0 * strideY;
		int b01 = ix0 * strideX + iy1 * strideY;
		int b10 = ix1 * strideX + iy0 * strideY;
		int b11 = ix1 * strideX + iy1 * strideY;

		float c00 = m_aV[b00 + iz0] + (m_aV[b00 + iz1] - m_aV[b00 + iz0]) * tz;
		float c01 = m_aV[b01 + iz0] + (m_aV[b01 + iz1] - m_aV[b01 + iz0]) * tz;
		float c10 = m_aV[b10 + iz0] + (m_aV[b10 + iz1] - m_aV[b10 + iz0]) * tz;
		float c11 = m_aV[b11 + iz0] + (m_aV[b11 + iz1] - m_aV[b11 + iz0]) * tz;

		float c0 = c00 + (c01 - c00) * ty;
		float c1 = c10 + (c11 - c10) * ty;
		return c0 + (c1 - c0) * tx;
	}
}
