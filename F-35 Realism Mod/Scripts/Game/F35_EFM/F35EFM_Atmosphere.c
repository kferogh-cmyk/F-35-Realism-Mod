//! Clean-room F-35B EFM Layer 1: ISA 1976 atmosphere (0-20 km), compressible airdata,
//! wind vector subtraction, and deterministic multi-sine Dryden-like turbulence.
//! Zero heap allocations during runtime sampling.

class F35EFM_AtmosphereSample
{
	float m_fAltitudeM;
	float m_fTemperatureK;
	float m_fPressurePa;
	float m_fDensityKgM3;
	float m_fSpeedOfSoundMs;
	float m_fSigma;
	float m_fTheta;
	float m_fDelta;
}

class F35EFM_Atmosphere
{
	static const float T0 = 288.15;
	static const float P0 = 101325.0;
	static const float RHO0 = 1.225;
	static const float A0 = 340.294;
	static const float R_AIR = 287.05287;
	static const float GAMMA = 1.4;
	static const float LAPSE_TROP = -0.0065;
	static const float H_TROP = 11000.0;
	static const float T_TROP = 216.65;
	static const float P_TROP = 22632.063973;
	static const float H_MAX = 20000.0;

	protected vector m_vBaseWindWorld;
	protected float m_fTurbulenceIntensity;
	protected float m_fTempOffsetK;
	protected float m_fSimTimeS;

	void F35EFM_Atmosphere()
	{
		m_vBaseWindWorld = vector.Zero;
		m_fTurbulenceIntensity = 0.0;
		m_fTempOffsetK = 0.0;
		m_fSimTimeS = 0.0;
	}

	void SetWindWorld(vector windMs)
	{
		m_vBaseWindWorld = windMs;
	}

	void SetTurbulence(float intensity01)
	{
		m_fTurbulenceIntensity = F35EFM_Math.Clamp01(intensity01);
	}

	void SetTemperatureOffsetK(float deltaK)
	{
		m_fTempOffsetK = F35EFM_Math.Clamp(deltaK, -40.0, 40.0);
	}

	void Sample(float altitudeM, F35EFM_AtmosphereSample outSample)
	{
		float h = F35EFM_Math.Clamp(altitudeM, -500.0, H_MAX);
		float tempStdK;
		float pressPa;

		if (h <= H_TROP)
		{
			tempStdK = T0 + LAPSE_TROP * h;
			float exponent = -F35EFM_Math.GRAVITY / (LAPSE_TROP * R_AIR);
			pressPa = P0 * F35EFM_Math.SafePow(tempStdK / T0, exponent);
		}
		else
		{
			tempStdK = T_TROP;
			float dh = h - H_TROP;
			float arg = -F35EFM_Math.GRAVITY * dh / (R_AIR * T_TROP);
			pressPa = P_TROP * Math.Pow(2.718281828459045, arg);
		}

		float tempK = F35EFM_Math.Max(tempStdK + m_fTempOffsetK, 150.0);
		float rho = pressPa / (R_AIR * tempK);
		float a = Math.Sqrt(GAMMA * R_AIR * tempK);

		outSample.m_fAltitudeM = h;
		outSample.m_fTemperatureK = tempK;
		outSample.m_fPressurePa = pressPa;
		outSample.m_fDensityKgM3 = rho;
		outSample.m_fSpeedOfSoundMs = a;
		outSample.m_fSigma = rho / RHO0;
		outSample.m_fTheta = tempK / T0;
		outSample.m_fDelta = pressPa / P0;
	}

	//! Evaluates base wind plus deterministic Dryden-like multi-sine turbulence in world space.
	vector ComputeWindWorld(vector worldPos, float altitudeAGLM, float dt)
	{
		m_fSimTimeS += dt;
		if (m_fTurbulenceIntensity <= 0.001)
			return m_vBaseWindWorld;

		// Scale gust intensity gently with proximity to terrain (surface boundary layer)
		float aglFactor = F35EFM_Math.Lerp(1.35, 0.45, F35EFM_Math.Clamp01(altitudeAGLM / 1500.0));
		float amp = m_fTurbulenceIntensity * aglFactor * 6.5;

		float t = m_fSimTimeS;
		float px = worldPos[0] * 0.008;
		float pz = worldPos[2] * 0.008;

		float gx = Math.Sin(t * 0.73 + px) * 0.55 + Math.Sin(t * 2.11 + pz * 1.7) * 0.30 + Math.Cos(t * 4.37 - px * 0.6) * 0.15;
		float gy = Math.Sin(t * 1.07 - pz * 1.2) * 0.50 + Math.Cos(t * 2.83 + px * 1.4) * 0.35 + Math.Sin(t * 5.21 + pz) * 0.15;
		float gz = Math.Cos(t * 0.61 + pz * 0.9) * 0.55 + Math.Sin(t * 1.93 - px * 1.3) * 0.30 + Math.Sin(t * 3.97 + px) * 0.15;

		return Vector(
			m_vBaseWindWorld[0] + gx * amp,
			m_vBaseWindWorld[1] + gy * amp * 0.55,
			m_vBaseWindWorld[2] + gz * amp
		);
	}

	//! Computes compressible impact pressure qc, CAS, EAS, IAS, and Mach from TAS and atmosphere sample.
	static void ComputeAirspeedMetrics(float tasMs, F35EFM_AtmosphereSample atm, out float mach, out float qbarPa, out float qcPa, out float easMs, out float casMs)
	{
		float a = F35EFM_Math.Max(atm.m_fSpeedOfSoundMs, 100.0);
		float tas = F35EFM_Math.Max(tasMs, 0.0);
		mach = tas / a;
		qbarPa = 0.5 * atm.m_fDensityKgM3 * tas * tas;
		easMs = tas * Math.Sqrt(F35EFM_Math.Max(atm.m_fSigma, 1.0e-5));

		// Isentropic stagnation / impact pressure
		if (mach < 1.0)
		{
			float factor = 1.0 + 0.2 * mach * mach;
			qcPa = atm.m_fPressurePa * (F35EFM_Math.SafePow(factor, 3.5) - 1.0);
		}
		else
		{
			// Rayleigh Pitot tube formula for supersonic flow (gamma = 1.4)
			float m2 = mach * mach;
			float num = F35EFM_Math.SafePow(1.2 * m2, 3.5);
			float den = F35EFM_Math.SafePow((7.0 * m2 - 1.0) / 6.0, 2.5);
			qcPa = atm.m_fPressurePa * (F35EFM_Math.SafeDiv(num, den, 1.0) - 1.0);
		}

		qcPa = F35EFM_Math.Max(qcPa, 0.0);
		float term = F35EFM_Math.SafePow(qcPa / P0 + 1.0, 2.0 / 7.0) - 1.0;
		casMs = A0 * Math.Sqrt(F35EFM_Math.Max(5.0 * term, 0.0));
	}
}
