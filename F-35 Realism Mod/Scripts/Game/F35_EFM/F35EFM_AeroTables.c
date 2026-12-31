//! Clean-room F-35B EFM Layer 2: Flat-array aerodynamic coefficient tables.
//! Covers alpha [-30, +90] deg, beta [-30, +30] deg, Mach [0.0, 1.8].
//! Captures relaxed static stability (RSS) subsonic Cm_alpha > 0, transonic wave drag,
//! Mach tuck (AC aft shift), chine/LERX vortex lift, and high-q aeroelastic roll-off.

class F35EFM_AeroTables
{
	static const float S_REF = 42.7;      // Reference wing area (m^2)
	static const float B_SPAN = 10.7;     // Wingspan (m)
	static const float C_BAR = 4.35;      // Mean aerodynamic chord (m)

	ref F35EFM_LUT2D m_CLBase;
	ref F35EFM_LUT2D m_CDBase;
	ref F35EFM_LUT2D m_CmBase;
	ref F35EFM_LUT1D m_CLVortex;
	ref F35EFM_LUT1D m_XacShiftM;
	ref F35EFM_LUT2D m_CtrlEffQ;
	ref F35EFM_LUT2D m_CYBeta;
	ref F35EFM_LUT2D m_ClBeta;
	ref F35EFM_LUT2D m_CnBeta;
	ref F35EFM_LUT2D m_LEFScheduleDeg;
	ref F35EFM_LUT1D m_CDWaveMach;

	void F35EFM_AeroTables()
	{
		m_CLBase = new F35EFM_LUT2D();
		m_CDBase = new F35EFM_LUT2D();
		m_CmBase = new F35EFM_LUT2D();
		m_CLVortex = new F35EFM_LUT1D();
		m_XacShiftM = new F35EFM_LUT1D();
		m_CtrlEffQ = new F35EFM_LUT2D();
		m_CYBeta = new F35EFM_LUT2D();
		m_ClBeta = new F35EFM_LUT2D();
		m_CnBeta = new F35EFM_LUT2D();
		m_LEFScheduleDeg = new F35EFM_LUT2D();
		m_CDWaveMach = new F35EFM_LUT1D();

		BuildAllTables();
	}

	protected void BuildAllTables()
	{
		// Alpha breakpoints (deg): 15 points covering -30 to +90
		array<float> alphaGrid = new array<float>();
		alphaGrid.Insert(-30.0);
		alphaGrid.Insert(-15.0);
		alphaGrid.Insert(-8.0);
		alphaGrid.Insert(-4.0);
		alphaGrid.Insert(0.0);
		alphaGrid.Insert(4.0);
		alphaGrid.Insert(8.0);
		alphaGrid.Insert(14.0);
		alphaGrid.Insert(20.0);
		alphaGrid.Insert(28.0);
		alphaGrid.Insert(36.0);
		alphaGrid.Insert(45.0);
		alphaGrid.Insert(55.0);
		alphaGrid.Insert(70.0);
		alphaGrid.Insert(90.0);

		// Mach breakpoints: 8 points covering 0.0 to 1.8
		array<float> machGrid = new array<float>();
		machGrid.Insert(0.0);
		machGrid.Insert(0.4);
		machGrid.Insert(0.75);
		machGrid.Insert(0.92);
		machGrid.Insert(1.05);
		machGrid.Insert(1.25);
		machGrid.Insert(1.50);
		machGrid.Insert(1.80);

		int na = alphaGrid.Count();
		int nm = machGrid.Count();

		// 1D transonic wave drag rise CD_wave(Mach)
		array<float> cdWave = new array<float>();
		cdWave.Insert(0.0000);
		cdWave.Insert(0.0000);
		cdWave.Insert(0.0012);
		cdWave.Insert(0.0110);
		cdWave.Insert(0.0295);
		cdWave.Insert(0.0240);
		cdWave.Insert(0.0185);
		cdWave.Insert(0.0155);
		m_CDWaveMach.Build(machGrid, cdWave);

		// 1D AC aft shift with Mach (positive = aft shift -> negative delta-Cm)
		array<float> xacShift = new array<float>();
		xacShift.Insert(0.00);
		xacShift.Insert(0.00);
		xacShift.Insert(0.04);
		xacShift.Insert(0.18);
		xacShift.Insert(0.46);
		xacShift.Insert(0.56);
		xacShift.Insert(0.62);
		xacShift.Insert(0.66);
		m_XacShiftM.Build(machGrid, xacShift);

		// 1D chine/LERX vortex lift increment CL_vortex(alpha_deg)
		array<float> clVortex = new array<float>();
		clVortex.Insert(-0.18);
		clVortex.Insert(-0.08);
		clVortex.Insert(-0.02);
		clVortex.Insert(0.00);
		clVortex.Insert(0.00);
		clVortex.Insert(0.02);
		clVortex.Insert(0.06);
		clVortex.Insert(0.15);
		clVortex.Insert(0.28);
		clVortex.Insert(0.42);
		clVortex.Insert(0.48);
		clVortex.Insert(0.38);
		clVortex.Insert(0.22);
		clVortex.Insert(0.08);
		clVortex.Insert(0.00);
		m_CLVortex.Build(alphaGrid, clVortex);

		// 2D CL, CD, Cm tables (row-major: alpha * nm + mach)
		array<float> clFlat = new array<float>();
		array<float> cdFlat = new array<float>();
		array<float> cmFlat = new array<float>();
		array<float> lefFlat = new array<float>();

		for (int i = 0; i < na; i++)
		{
			float aDeg = alphaGrid[i];
			float aRad = aDeg * F35EFM_Math.DEG2RAD;
			float sinA = Math.Sin(aRad);
			float cosA = Math.Cos(aRad);
			float absADeg = F35EFM_Math.Abs(aDeg);

			for (int j = 0; j < nm; j++)
			{
				float m = machGrid[j];

				// Prandtl-Glauert / supersonic lift-slope scaling
				float slopeScale = 1.0;
				if (m < 0.86)
					slopeScale = 1.0 / Math.Sqrt(F35EFM_Math.Max(1.0 - m * m, 0.25));
				else if (m < 1.15)
					slopeScale = F35EFM_Math.Lerp(1.38, 1.18, F35EFM_Math.InvLerp(0.86, 1.15, m));
				else
					slopeScale = F35EFM_Math.Clamp(1.32 / Math.Sqrt(m * m - 0.55), 0.72, 1.18);

				// Attached lift + flat-plate post-stall blending (smooth, continuous)
				float clLin = 0.068 * aDeg * slopeScale;
				float clStall = 1.55 * sinA * cosA * (1.28 - 0.22 * sinA * sinA);
				float postBlend = F35EFM_Math.SmoothStep(18.0, 42.0, absADeg);
				float clBase = F35EFM_Math.Lerp(clLin, clStall, postBlend);
				// Soft peak saturation around 18-32 deg before vortex collapse
				if (absADeg > 16.0 && absADeg < 42.0)
					clBase = F35EFM_Math.Clamp(clBase, -1.65, 1.68);
				if (aDeg >= 89.0)
					clBase = 0.04;
				clFlat.Insert(clBase);

				// Drag polar: CD0 + wave + induced + separated pressure drag
				float cd0 = 0.0175 + cdWave[j];
				float kInduced = 0.145;
				if (m > 0.95)
					kInduced = F35EFM_Math.Lerp(0.145, 0.240, F35EFM_Math.Clamp01((m - 0.95) / 0.65));
				float cdSep = 1.48 * sinA * sinA * F35EFM_Math.SmoothStep(16.0, 55.0, absADeg);
				float cdVal = cd0 + kInduced * clBase * clBase * (1.0 - 0.55 * F35EFM_Math.SmoothStep(25.0, 60.0, absADeg)) + cdSep;
				cdFlat.Insert(cdVal);

				// Bare airframe Cm(alpha, Mach):
				// Subsonic: relaxed static stability (mildly positive Cm_alpha ~ +0.0022/deg)
				// Supersonic: AC moves aft -> statically stable (negative Cm_alpha)
				float machTrans = F35EFM_Math.SmoothStep(0.84, 1.18, m);
				float cmAlphaSub = 0.0022 * aDeg - 0.00018 * aDeg * F35EFM_Math.SmoothStep(12.0, 45.0, absADeg);
				float cmAlphaSup = -0.0068 * aDeg - 0.0035 * machTrans;
				float cmVal = F35EFM_Math.Lerp(cmAlphaSub, cmAlphaSup, machTrans);
				// Deep-stall nose-down aerodynamic restoration above 48 deg
				if (aDeg > 42.0)
					cmVal -= 0.0095 * (aDeg - 42.0);
				if (aDeg < -18.0)
					cmVal += 0.0065 * (-18.0 - aDeg);
				cmFlat.Insert(cmVal);

				// Auto-scheduled leading-edge flap (LEF) deflection (deg, positive = LE down)
				float lef = F35EFM_Math.Clamp(1.35 * (aDeg - 2.0), -2.0, 34.0);
				lef *= F35EFM_Math.Lerp(1.0, 0.25, F35EFM_Math.SmoothStep(0.85, 1.25, m));
				lefFlat.Insert(lef);
			}
		}

		m_CLBase.Build(alphaGrid, machGrid, clFlat);
		m_CDBase.Build(alphaGrid, machGrid, cdFlat);
		m_CmBase.Build(alphaGrid, machGrid, cmFlat);
		m_LEFScheduleDeg.Build(alphaGrid, machGrid, lefFlat);

		// Lateral-directional 2D tables: beta (-30..+30 deg) x alpha (-20..+80 deg)
		array<float> betaGrid = new array<float>();
		betaGrid.Insert(-30.0);
		betaGrid.Insert(-15.0);
		betaGrid.Insert(-5.0);
		betaGrid.Insert(0.0);
		betaGrid.Insert(5.0);
		betaGrid.Insert(15.0);
		betaGrid.Insert(30.0);

		array<float> aLatGrid = new array<float>();
		aLatGrid.Insert(-20.0);
		aLatGrid.Insert(0.0);
		aLatGrid.Insert(12.0);
		aLatGrid.Insert(25.0);
		aLatGrid.Insert(40.0);
		aLatGrid.Insert(60.0);
		aLatGrid.Insert(80.0);

		array<float> cyFlat = new array<float>();
		array<float> clbFlat = new array<float>();
		array<float> cnbFlat = new array<float>();

		for (int bi = 0; bi < betaGrid.Count(); bi++)
		{
			float bDeg = betaGrid[bi];
			float bRad = bDeg * F35EFM_Math.DEG2RAD;
			for (int ai = 0; ai < aLatGrid.Count(); ai++)
			{
				float alDeg = aLatGrid[ai];
				// Side force opposing sideslip
				float cy = -0.78 * bRad;
				// Dihedral effect Cl_beta < 0 (positive beta rolls left wing up -> negative L)
				float clbSlope = F35EFM_Math.Lerp(-0.095, -0.045, F35EFM_Math.SmoothStep(18.0, 55.0, F35EFM_Math.Abs(alDeg)));
				// Weathercock directional stability Cn_beta > 0, weakens at very high AoA
				float cnbSlope = F35EFM_Math.Lerp(0.165, 0.035, F35EFM_Math.SmoothStep(22.0, 62.0, F35EFM_Math.Abs(alDeg)));

				cyFlat.Insert(cy);
				clbFlat.Insert(clbSlope * bRad);
				cnbFlat.Insert(cnbSlope * bRad);
			}
		}

		m_CYBeta.Build(betaGrid, aLatGrid, cyFlat);
		m_ClBeta.Build(betaGrid, aLatGrid, clbFlat);
		m_CnBeta.Build(betaGrid, aLatGrid, cnbFlat);

		// High-q aeroelastic control effectiveness roll-off: qbar (Pa) x Mach
		array<float> qGrid = new array<float>();
		qGrid.Insert(0.0);
		qGrid.Insert(15000.0);
		qGrid.Insert(35000.0);
		qGrid.Insert(60000.0);
		qGrid.Insert(90000.0);

		array<float> mqGrid = new array<float>();
		mqGrid.Insert(0.0);
		mqGrid.Insert(0.8);
		mqGrid.Insert(1.1);
		mqGrid.Insert(1.6);

		array<float> effFlat = new array<float>();
		for (int qi = 0; qi < qGrid.Count(); qi++)
		{
			float qk = qGrid[qi] / 1000.0;
			for (int mi = 0; mi < mqGrid.Count(); mi++)
			{
				float mv = mqGrid[mi];
				float rollOff = 1.0 - 0.0038 * Math.Max(qk - 25.0, 0.0);
				if (mv > 0.95)
					rollOff *= F35EFM_Math.Lerp(1.0, 0.80, F35EFM_Math.Clamp01((mv - 0.95) / 0.75));
				effFlat.Insert(F35EFM_Math.Clamp(rollOff, 0.48, 1.0));
			}
		}
		m_CtrlEffQ.Build(qGrid, mqGrid, effFlat);
	}
}
