//------------------------------------------------------------------------------------------------
//! Non-standard thermodynamic & hypsometric atmosphere utility for F-35B DCS flight modeling.
//! Extends the 1976 U.S. Standard Atmosphere (ISA) with live world ambient sea-level temperature
//! (via GTG_ThermalClimate & TimeAndWeatherManagerEntity), thermal sea-level barometric pressure,
//! altitude temperature lapse, and temperature-coupled hypsometric pressure & density profiles.
//! Valid from sea level (0 m) through 20,000 m (~65,600 ft).
//! Default parameters (slTempC = 15.0, slPressPa = 101325.0) preserve exact ISA 1976 compatibility.
//------------------------------------------------------------------------------------------------
class F35R_Atmosphere
{
	static const float T0 = 288.15;					// ISA sea-level temperature, K
	static const float P0 = 101325.0;				// ISA sea-level pressure, Pa
	static const float RHO0 = 1.225;				// ISA sea-level air density, kg/m^3
	static const float A0 = 340.294;				// ISA sea-level speed of sound, m/s
	static const float R_AIR = 287.05287;			// Specific gas constant for dry air, J/(kg*K)
	static const float G0 = 9.80665;				// Standard gravitational acceleration, m/s^2
	static const float LAPSE = 0.0065;				// Tropospheric temperature lapse rate, K/m
	static const float BARO_EXP = 5.25588;			// g0 / (R_AIR * LAPSE)
	static const float G_OVER_R = 0.0341632;		// g0 / R_AIR, K/m
	static const float TROPOPAUSE_M = 11000.0;		// Tropopause altitude, m
	static const float T_TROP = 216.65;				// ISA stratospheric isothermal temperature, K
	static const float P_TROP_ISA = 22632.06;		// ISA pressure at 11,000 m, Pa
	static const float RHO_TROP_ISA = 0.363918;		// ISA density at 11,000 m, kg/m^3
	static const float SIGMA_TROP = 0.297076;		// ISA density ratio at 11,000 m
	static const float DELTA_TROP = 0.223361;		// ISA pressure ratio at 11,000 m
	static const float SCALE_HEIGHT_TROP = 6341.62;	// Isothermal scale height R*T_trop/g0, m
	static const float SQRT_GAMMA_R = 20.0468;		// sqrt(gamma * R) for dry air, m/(s*sqrt(K))
	static const float MS_TO_KTS = 1.943844;
	static const float KTS_TO_MS = 0.514444;
	static const float M_TO_FT = 3.28084;

	//------------------------------------------------------------------------------------------------
	//! Deterministic sea-level ambient air temperature (deg C) from world climate & time of day.
	//! Reads GTG_ThermalClimate min/max range and applies a smooth diurnal curve peaking at 15:00
	//! and troughing at 03:00 local time. Falls back to ISA 15.0 C when unavailable.
	static float GetAmbientSeaLevelTempC(BaseWorld world)
	{
		if (!world)
			return 15.0;

		ChimeraWorld cw = ChimeraWorld.CastFrom(world);
		if (!cw)
			return 15.0;

		TimeAndWeatherManagerEntity tm = cw.GetTimeAndWeatherManager();
		if (!tm)
			return 15.0;

		float airMin = GTG_ThermalClimate.GetAirMin();
		float airMax = GTG_ThermalClimate.GetAirMax();
		if (airMax < airMin)
			airMax = airMin;

		float tod = tm.GetTimeOfTheDay();
		float phase = 0.5 - 0.5 * Math.Cos(((tod - 3.0) / 24.0) * Math.PI2);
		return Math.Clamp(airMin + (airMax - airMin) * phase, -50.0, 65.0);
	}

	//------------------------------------------------------------------------------------------------
	//! Thermal synoptic sea-level barometric pressure (Pa).
	//! Warmer air masses develop thermal lows; colder air masses develop denser highs (-45 Pa/K).
	static float GetAmbientSeaLevelPressurePa(float slTempC, float baseQnhPa = 101325.0)
	{
		return Math.Clamp(baseQnhPa - 45.0 * (slTempC - 15.0), 95000.0, 105000.0);
	}

	//------------------------------------------------------------------------------------------------
	//! Static air temperature, K, with tropospheric lapse rate up to 11,000 m and isothermal above.
	static float GetTemperatureK(float altM, float slTempC = 15.0)
	{
		float alt = Math.Clamp(altM, 0.0, 20000.0);
		float tSl = Math.Clamp(slTempC + 273.15, 210.0, 360.0);
		if (alt <= TROPOPAUSE_M)
			return Math.Max(180.0, tSl - LAPSE * alt);

		return Math.Max(180.0, tSl - LAPSE * TROPOPAUSE_M);
	}

	//------------------------------------------------------------------------------------------------
	//! Temperature ratio theta = T / T0 (relative to ISA sea-level 288.15 K).
	static float GetTempRatio(float altM, float slTempC = 15.0)
	{
		return GetTemperatureK(altM, slTempC) / T0;
	}

	//------------------------------------------------------------------------------------------------
	//! Static air pressure, Pa, using the temperature-coupled hypsometric barometric equation.
	//! Warm air columns expand so pressure drops more slowly with altitude; cold columns compress
	//! so pressure drops more rapidly with altitude.
	static float GetPressurePa(float altM, float slTempC = 15.0, float slPressPa = 101325.0)
	{
		float alt = Math.Clamp(altM, 0.0, 20000.0);
		float tSl = Math.Clamp(slTempC + 273.15, 210.0, 360.0);
		float pSl = Math.Clamp(slPressPa, 85000.0, 110000.0);
		if (alt <= TROPOPAUSE_M)
		{
			float tAlt = Math.Max(180.0, tSl - LAPSE * alt);
			return pSl * Math.Pow(tAlt / tSl, BARO_EXP);
		}

		float tTrop = Math.Max(180.0, tSl - LAPSE * TROPOPAUSE_M);
		float pTrop = pSl * Math.Pow(tTrop / tSl, BARO_EXP);
		return pTrop * Math.Pow(2.718281828459045, -G_OVER_R * (alt - TROPOPAUSE_M) / tTrop);
	}

	//------------------------------------------------------------------------------------------------
	//! Pressure ratio delta = P / P0 (relative to ISA sea-level 101,325 Pa).
	static float GetPressureRatio(float altM, float slTempC = 15.0, float slPressPa = 101325.0)
	{
		return GetPressurePa(altM, slTempC, slPressPa) / P0;
	}

	//------------------------------------------------------------------------------------------------
	//! Static air density from the ideal gas law rho = P / (R * T), kg/m^3.
	static float GetAirDensity(float altM, float slTempC = 15.0, float slPressPa = 101325.0)
	{
		return GetPressurePa(altM, slTempC, slPressPa) / (R_AIR * GetTemperatureK(altM, slTempC));
	}

	//------------------------------------------------------------------------------------------------
	//! Density ratio sigma = rho / rho0 (relative to ISA sea-level 1.225 kg/m^3).
	static float GetDensityRatio(float altM, float slTempC = 15.0, float slPressPa = 101325.0)
	{
		return GetAirDensity(altM, slTempC, slPressPa) / RHO0;
	}

	//------------------------------------------------------------------------------------------------
	//! Local speed of sound, m/s.
	static float GetSoundSpeed(float altM, float slTempC = 15.0)
	{
		return SQRT_GAMMA_R * Math.Sqrt(GetTemperatureK(altM, slTempC));
	}

	//------------------------------------------------------------------------------------------------
	//! Mach number from true airspeed (m/s), altitude (m MSL), and sea-level temperature (deg C).
	static float GetMach(float tasMs, float altM, float slTempC = 15.0)
	{
		return tasMs / Math.Max(GetSoundSpeed(altM, slTempC), 200.0);
	}

	//------------------------------------------------------------------------------------------------
	//! Incompressible dynamic pressure q = 0.5 * rho * V^2, Pa.
	static float GetDynamicPressure(float tasMs, float altM, float slTempC = 15.0, float slPressPa = 101325.0)
	{
		return 0.5 * GetAirDensity(altM, slTempC, slPressPa) * tasMs * tasMs;
	}

	//------------------------------------------------------------------------------------------------
	//! Exact compressible calibrated airspeed (CAS, m/s) from TAS (m/s) under live ambient conditions.
	//! Uses isentropic impact pressure subsonically and the Rayleigh-Pitot shock relation supersonically.
	static float TasToCas(float tasMs, float altM, float slTempC = 15.0, float slPressPa = 101325.0)
	{
		float p = GetPressurePa(altM, slTempC, slPressPa);
		float mach = GetMach(tasMs, altM, slTempC);
		if (mach <= 0.001)
			return 0.0;

		float qc;
		if (mach <= 1.0)
		{
			qc = p * (Math.Pow(1.0 + 0.2 * mach * mach, 3.5) - 1.0);
		}
		else
		{
			float m2 = mach * mach;
			qc = p * (Math.Pow(1.2 * m2, 3.5) * Math.Pow(6.0 / (7.0 * m2 - 1.0), 2.5) - 1.0);
		}

		return A0 * Math.Sqrt(Math.Max(5.0 * (Math.Pow(qc / P0 + 1.0, 2.0 / 7.0) - 1.0), 0.0));
	}

	//------------------------------------------------------------------------------------------------
	//! Pressure altitude (m) obtained by inverting the ISA pressure profile.
	static float GetPressureAltitudeM(float pressurePa)
	{
		float p = Math.Clamp(pressurePa, 5000.0, 115000.0);
		if (p >= P_TROP_ISA)
			return (T0 / LAPSE) * (1.0 - Math.Pow(p / P0, 1.0 / BARO_EXP));

		return TROPOPAUSE_M - SCALE_HEIGHT_TROP * Math.Log(p / P_TROP_ISA);
	}

	//------------------------------------------------------------------------------------------------
	//! Density altitude (m) obtained by inverting the ISA density profile.
	static float GetDensityAltitudeM(float densityKgM3)
	{
		float rho = Math.Clamp(densityKgM3, 0.08, 1.65);
		if (rho >= RHO_TROP_ISA)
			return (T0 / LAPSE) * (1.0 - Math.Pow(rho / RHO0, 1.0 / (BARO_EXP - 1.0)));

		return TROPOPAUSE_M - SCALE_HEIGHT_TROP * Math.Log(rho / RHO_TROP_ISA);
	}

	//------------------------------------------------------------------------------------------------
	//! Inverse compressible calibrated airspeed (CAS, m/s) -> TAS (m/s) under live ambient conditions.
	//! Uses isentropic subsonic inversion and Newton-Raphson inversion of Rayleigh-Pitot above M=1.
	static float CasToTas(float casMs, float altM, float slTempC = 15.0, float slPressPa = 101325.0)
	{
		if (casMs <= 0.05)
			return 0.0;

		float p = Math.Max(GetPressurePa(altM, slTempC, slPressPa), 100.0);
		float a = Math.Max(GetSoundSpeed(altM, slTempC), 200.0);
		float mCas = casMs / A0;
		float qc = P0 * (Math.Pow(1.0 + 0.2 * mCas * mCas, 3.5) - 1.0);
		float ratio = qc / p + 1.0;

		// Subsonic boundary: at M=1, p0/p = 1.2^3.5 = 1.892929
		if (ratio <= 1.892929)
		{
			float machSub = Math.Sqrt(Math.Max(5.0 * (Math.Pow(ratio, 2.0 / 7.0) - 1.0), 0.0));
			return machSub * a;
		}

		// Supersonic Rayleigh-Pitot inversion (6 fixed Newton iterations, deterministic, zero allocation)
		float m = 1.0 + 0.35 * Math.Sqrt(Math.Max(ratio - 1.892929, 0.0));
		m = Math.Clamp(m, 1.02, 2.6);
		for (int i = 0; i < 6; i++)
		{
			float m2 = m * m;
			float denom = 7.0 * m2 - 1.0;
			float fVal = Math.Pow(1.2 * m2, 3.5) * Math.Pow(6.0 / denom, 2.5);
			float err = fVal - ratio;
			if (Math.AbsFloat(err) < 0.0005)
				break;

			// Exact logarithmic derivative d(ln f)/dm = 7/m - 35*m/(7*m^2 - 1)
			float dlnf = 7.0 / m - (35.0 * m) / denom;
			float df = fVal * dlnf;
			if (Math.AbsFloat(df) < 0.0001)
				break;

			m = Math.Clamp(m - err / df, 1.001, 3.0);
		}

		return m * a;
	}

	//------------------------------------------------------------------------------------------------
	//! Deterministic 3D spatial Dryden-like turbulence vector (m/s, world space).
	//! Zero RNG: identical on server and pilot client for exact multiplayer prediction parity.
	static vector SampleSpatialTurbulence(vector worldPos, float aglM, float baseWindMs, float gustSigma)
	{
		if (gustSigma <= 0.001)
			return vector.Zero;

		float sg = gustSigma * (1.0 + Math.Max(baseWindMs, 0.0) * 0.08);
		if (aglM > 200.0)
			sg = sg * 0.6;
		else if (aglM < 60.0 && baseWindMs > 3.0)
			sg = sg * (1.0 + 0.35 * (1.0 - Math.Clamp(aglM / 60.0, 0.0, 1.0)));

		float px = worldPos[0];
		float py = worldPos[1];
		float pz = worldPos[2];
		float gx = sg * (0.60 * Math.Sin(0.011 * px + 0.70 * Math.Sin(0.004 * pz) + 0.002 * py) + 0.40 * Math.Sin(0.027 * pz + 1.90));
		float gy = sg * 0.70 * (0.50 * Math.Sin(0.017 * px + 2.10 + 0.003 * py) + 0.50 * Math.Sin(0.013 * pz + 0.90));
		float gz = sg * (0.60 * Math.Sin(0.009 * pz + 2.60) + 0.40 * Math.Sin(0.023 * px + 0.30));
		return Vector(gx, gy, gz);
	}

	//------------------------------------------------------------------------------------------------
	//! Meters per second to knots.
	static float MsToKts(float ms)
	{
		return ms * MS_TO_KTS;
	}

	//------------------------------------------------------------------------------------------------
	//! Reads live world wind speed (m/s) and direction (deg, 0 = North/+Z, 90 = East/+X).
	static void GetWorldWindSpeedAndDir(BaseWorld world, out float speedMs, out float dirDeg)
	{
		speedMs = 0.0;
		dirDeg = 0.0;
		if (!world)
			return;

		ChimeraWorld cw = ChimeraWorld.CastFrom(world);
		if (!cw)
			return;

		TimeAndWeatherManagerEntity tm = cw.GetTimeAndWeatherManager();
		if (!tm)
			return;

		speedMs = Math.Max(tm.GetWindSpeed(), 0.0);
		dirDeg = tm.GetWindDirection();
	}

	//------------------------------------------------------------------------------------------------
	//! World-space wind velocity vector (m/s) with boundary-layer shear (0.65x..1.0x over 0..100 m AGL),
	//! aloft growth (up to 1.45x at 10,000 m MSL), and subtle Ekman veering (+12 deg over 1,000 m AGL).
	static vector GetWorldWindVector(BaseWorld world, float aglM, float altM)
	{
		float baseSpd = 0.0;
		float baseDirDeg = 0.0;
		GetWorldWindSpeedAndDir(world, baseSpd, baseDirDeg);
		if (baseSpd < 0.01)
			return vector.Zero;

		float blScale = 0.65 + 0.35 * Math.Clamp(aglM / 100.0, 0.0, 1.0);
		float aloftScale = 1.0 + 0.45 * Math.Clamp(altM / 10000.0, 0.0, 1.0);
		float veerDeg = 12.0 * Math.Clamp(aglM / 1000.0, 0.0, 1.0);
		float dirRad = (baseDirDeg + veerDeg) * Math.DEG2RAD;
		float spd = baseSpd * blScale * aloftScale;
		return Vector(Math.Sin(dirRad) * spd, 0.0, Math.Cos(dirRad) * spd);
	}
}
