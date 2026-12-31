//------------------------------------------------------------------------------------------------
//! Clean-sheet 9-element 3D panel/strip aerodynamics engine for the F-35B Lightning II.
//! Zero dependency on Driftusy m_fCm*/m_fCl*/m_fCn* stability derivatives.
//!
//! Features:
//!  - Full 360-degree Viterna-Corrigan + Polhamus LEX vortex lift airfoil model (tailslide/spin safe)
//!  - Compressibility: Prandtl-Glauert subsonic, smooth transonic, Ackeret supersonic, and
//!    physical aerodynamic-center aft shift (Mach tuck) across M 0.88..1.25
//!  - 9 physical stations summed about the live combined CG:
//!      1-2. Left/Right Inner Wing + LEX (asymmetric sideslip vortex burst & deterministic wing rock)
//!      3-4. Left/Right Outer Wing + LEF + Flaperon (washout, tip stall, roll damping, autorotation)
//!      5-6. Left/Right All-Moving Horizontal Stabilator (wing downwash, wake blanketing, tailerons)
//!      7-8. Left/Right 25 deg Outward-Canted Vertical Tail + Rudder (high-alpha blanketing, toe-in brake)
//!      9.   Stealth Chine Fuselage & Configuration Body (destabilizing forebody, Sears-Haack wave drag,
//!           external store wave interference, bay/gear/STOVL door drag, Wieselsberger ground effect)
//------------------------------------------------------------------------------------------------
class F35R_AeroEngine
{
	static const float SIN_CANT = 0.422618; // sin(25 deg)
	static const float COS_CANT = 0.906308; // cos(25 deg)
	static const float PI_HALF = 1.5707963;

	//------------------------------------------------------------------------------------------------
	protected static float SmoothStep01(float a, float b, float x)
	{
		float d = b - a;
		if (Math.AbsFloat(d) < 0.00001)
			return 0.0;

		float t = Math.Clamp((x - a) / d, 0.0, 1.0);
		return t * t * (3.0 - 2.0 * t);
	}

	//------------------------------------------------------------------------------------------------
	//! Evaluates 360-degree Polhamus + Viterna-Corrigan lift/drag for a lifting panel.
	protected static void EvalPanelAero(float alphaRad, float clAlpha, float vortexKv, float stallRad, float cd0, float kInd, float cdMax90, out float cl, out float cd)
	{
		float aa = Math.AbsFloat(alphaRad);
		if (aa > Math.PI)
			aa = Math.PI;

		// Back-side mirror angle for tailslide / backward flight (> 90 deg)
		float effA = aa;
		float signFlip = 1.0;
		if (aa > PI_HALF)
		{
			effA = Math.PI - aa;
			signFlip = -1.0;
		}

		float sinA = Math.Sin(effA);
		float cosA = Math.Cos(effA);

		// Attached potential + Polhamus leading-edge vortex lift
		float clPot = clAlpha * sinA * cosA;
		float clVort = vortexKv * sinA * sinA * cosA;
		float clPre = clPot + clVort;

		// Smooth post-stall Viterna-Corrigan flat-plate blend
		float blend = SmoothStep01(stallRad, stallRad + 0.34, effA);
		float clFlat = 1.12 * Math.Sin(2.0 * effA);
		float clMag = clPre * (1.0 - blend) + clFlat * blend;
		if (effA > 0.05 && blend > 0.001)
			clMag = Math.Max(clMag, clFlat * blend * 0.92);

		if (alphaRad < 0.0)
			cl = -clMag * signFlip;
		else
			cl = clMag * signFlip;

		// Induced + viscous + crossflow separated drag (smooth across 0..180 deg)
		float cdInd = kInd * clPre * clPre * (1.0 - 0.85 * blend);
		float cdSep = cdMax90 * sinA * sinA * (0.28 * SmoothStep01(0.28, stallRad, effA) + 0.72 * blend);
		cd = cd0 + cdInd + cdSep;
	}

	//------------------------------------------------------------------------------------------------
	//! Evaluates a single lifting panel (horizontal wing/stab or canted vertical tail) and accumulates
	//! body force & CG-referenced moment. `normalBody` is the panel's +lift unit normal.
	protected static void AccumulatePanel(
		F35R_PhysicsState st,
		vector posLocal,
		vector normalBody,
		float areaM2,
		float qScale,
		float clAlpha,
		float vortexKv,
		float stallRad,
		float cd0,
		float kInd,
		float cdMax90,
		float dAlphaRad,
		float clBias,
		inout vector fSum,
		inout vector mSum)
	{
		vector offset = posLocal - st.m_vCgLocal;
		vector vLoc = st.m_vAirVelBody + st.StationRotVelBody(offset);
		float vFwd = vLoc[2];
		float vNorm = vector.Dot(vLoc, normalBody);
		float v2 = vFwd * vFwd + vNorm * vNorm;
		if (v2 < 1.0)
			return;

		float qLoc = 0.5 * st.m_fRho * v2 * qScale;
		float vMag = Math.Sqrt(v2);
		float alphaLoc = Math.Atan2(-vNorm, vFwd) + dAlphaRad;

		float cl = 0.0;
		float cd = 0.0;
		EvalPanelAero(alphaLoc, clAlpha, vortexKv, stallRad, cd0, kInd, cdMax90, cl, cd);
		cl = cl + clBias * Math.Clamp(1.0 - Math.AbsFloat(alphaLoc) / 0.75, 0.0, 1.0);

		// Drag opposes local velocity in the (fwd, normal) plane; lift perpendicular toward +normal
		float invV = 1.0 / vMag;
		float uF = vFwd * invV;
		float uN = vNorm * invV;

		float fLift = qLoc * areaM2 * cl;
		float fDrag = qLoc * areaM2 * cd;
		float compF = -fDrag * uF - fLift * uN;
		float compN = -fDrag * uN + fLift * uF;

		vector fPanel = normalBody * compN;
		fPanel[2] = fPanel[2] + compF;
		fSum = fSum + fPanel;
		mSum = mSum + F35R_PhysicsState.ForceToMomentBody(offset, fPanel);
	}

	//------------------------------------------------------------------------------------------------
	//! Evaluates all 9 aerodynamic stations and writes total body force & moment into `st`.
	static void ComputeForcesAndMoments(F35R_PhysicsState st, F35R_FlightModelComponent fm)
	{
		st.m_vAeroForceBody = vector.Zero;
		st.m_vAeroMomentBody = vector.Zero;
		st.m_fTotalDragN = 0.0;
		if (st.m_fTasMs < 1.0)
			return;

		float mach = st.m_fMach;
		float areaScale = Math.Max(fm.GetWingArea(), 10.0) / 42.7;
		float wingSpan = Math.Max(fm.GetWingSpan(), 4.0);
		float clAlpha = fm.ComputeLiftSlope(mach);
		float kvBase = fm.GetVortexKv();
		float cl0 = fm.GetCL0();
		float gearDown = 1.0 - st.m_fGearAnim;

		// Transonic aerodynamic-center aft shift (physical Mach tuck: 0 -> -0.38 m)
		float acShiftZ = -0.38 * SmoothStep01(0.88, 1.25, mach) + 0.09 * SmoothStep01(1.25, 1.60, mach);

		// Wieselsberger ground effect within one wingspan AGL (tapered in pure hover)
		float geLift = 1.0;
		float geInd = 1.0;
		if (st.m_fAglM < wingSpan)
		{
			float geMask = 1.0 - 0.70 * st.m_fStovlBlend;
			float ge = Math.Clamp(1.0 - st.m_fAglM / wingSpan, 0.0, 1.0) * geMask;
			geLift = 1.0 + fm.GetGroundEffectLiftGain() * ge;
			geInd = 1.0 - fm.GetGroundEffectInducedReduction() * ge;
		}

		float ar = (wingSpan * wingSpan) / Math.Max(fm.GetWingArea(), 1.0);
		float kInd = (1.0 / (Math.PI * Math.Max(ar, 0.5) * Math.Max(fm.GetOswaldE(), 0.3))) * (1.0 + 0.52 * SmoothStep01(0.88, 1.35, mach)) * geInd;

		vector fSum = vector.Zero;
		vector mSum = vector.Zero;
		vector nUp = Vector(0.0, 1.0, 0.0);

		// Asymmetric sideslip shifts LEX vortex burst between windward and leeward panels
		float burstBiasL = Math.Clamp(-st.m_fBetaRad * 0.42, -0.14, 0.14);
		float stallInnerL = 0.628 + burstBiasL;
		float stallInnerR = 0.628 - burstBiasL;
		float kvAsymL = kvBase * (1.0 + Math.Clamp(-st.m_fBetaRad * 0.25, -0.18, 0.18));
		float kvAsymR = kvBase * (1.0 + Math.Clamp(st.m_fBetaRad * 0.25, -0.18, 0.18));

		// Deterministic LEX vortex-asymmetry wing rock lift delta in 26..48 deg AoA
		float wrEnv = SmoothStep01(26.0, 35.0, Math.AbsFloat(st.m_fAoARad) * Math.RAD2DEG) * (1.0 - SmoothStep01(45.0, 53.0, Math.AbsFloat(st.m_fAoARad) * Math.RAD2DEG));
		float wrLift = 0.0;
		if (wrEnv > 0.001)
		{
			float wrGain = 0.032;
			if (st.m_bProMode)
				wrGain = 0.095;
			wrLift = wrEnv * wrGain * Math.Sin(st.m_fWingRockPhase);
		}

		// Stations 1 & 2: Left & Right Inner Wing + LEX (11.8 m^2 each)
		float sIn = 11.8 * areaScale;
		AccumulatePanel(st, Vector(-1.55, 2.36, 0.68 + acShiftZ), nUp, sIn, geLift, clAlpha, kvAsymL, stallInnerL, 0.002, kInd, 1.18, wrLift * 0.4, cl0 + wrLift, fSum, mSum);
		AccumulatePanel(st, Vector(1.55, 2.36, 0.68 + acShiftZ), nUp, sIn, geLift, clAlpha, kvAsymR, stallInnerR, 0.002, kInd, 1.18, -wrLift * 0.4, cl0 - wrLift, fSum, mSum);

		// Stations 3 & 4: Left & Right Outer Wing + LEF + Flaperon (9.55 m^2 each)
		float sOut = 9.55 * areaScale;
		float lefExtL = Math.Clamp(st.m_fLefLRad * 0.32, 0.0, 0.16);
		float lefExtR = Math.Clamp(st.m_fLefRRad * 0.32, 0.0, 0.16);
		float flpEffL = st.m_fFlaperonLRad * 0.52 + gearDown * 0.055;
		float flpEffR = st.m_fFlaperonRRad * 0.52 + gearDown * 0.055;
		float stallOutL = 0.56 + lefExtL + burstBiasL * 0.6;
		float stallOutR = 0.56 + lefExtR - burstBiasL * 0.6;
		AccumulatePanel(st, Vector(-3.65, 2.41, -0.18 + acShiftZ), nUp, sOut, geLift, clAlpha * 0.96, kvBase * 0.65, stallOutL, 0.002, kInd * 1.05, 1.15, flpEffL, cl0 * 0.65, fSum, mSum);
		AccumulatePanel(st, Vector(3.65, 2.41, -0.18 + acShiftZ), nUp, sOut, geLift, clAlpha * 0.96, kvBase * 0.65, stallOutR, 0.002, kInd * 1.05, 1.15, flpEffR, cl0 * 0.65, fSum, mSum);

		// Stations 5 & 6: Left & Right All-Moving Horizontal Stabilators (5.85 m^2 each — real F-35B geometry)
		float downwash = 0.34 * Math.Clamp(st.m_fAoARad, -0.55, 0.72) * (1.0 - 0.35 * SmoothStep01(0.90, 1.40, mach));
		float etaStab = 0.94 - 0.24 * SmoothStep01(50.0, 70.0, Math.AbsFloat(st.m_fAoARad) * Math.RAD2DEG) * (1.0 - SmoothStep01(72.0, 90.0, Math.AbsFloat(st.m_fAoARad) * Math.RAD2DEG));
		float stabSlope = Math.Clamp(clAlpha * 0.95, 2.4, 4.8);
		AccumulatePanel(st, Vector(-1.61, 2.42, -4.44), nUp, 5.85 * areaScale, etaStab, stabSlope, 0.38, 0.56, 0.003, 0.22, 1.12, -downwash + st.m_fStabLRad * 0.92, 0.0, fSum, mSum);
		AccumulatePanel(st, Vector(1.61, 2.42, -4.44), nUp, 5.85 * areaScale, etaStab, stabSlope, 0.38, 0.56, 0.003, 0.22, 1.12, -downwash + st.m_fStabRRad * 0.92, 0.0, fSum, mSum);

		// Stations 7 & 8: Left & Right 25 deg Outward-Canted Vertical Tails + Rudders (4.35 m^2 each)
		float vTailEta = 0.92 * (1.0 - 0.42 * SmoothStep01(34.0, 58.0, Math.AbsFloat(st.m_fAoARad) * Math.RAD2DEG));
		float vTailSlope = Math.Clamp(clAlpha * 0.82, 1.8, 3.8);
		vector nFinL = Vector(COS_CANT, SIN_CANT, 0.0);
		vector nFinR = Vector(COS_CANT, -SIN_CANT, 0.0);
		float rudL = st.m_fRudderLRad + st.m_fRudderToeInRad;
		float rudR = st.m_fRudderRRad - st.m_fRudderToeInRad;
		AccumulatePanel(st, Vector(-1.83, 3.55, -4.23), nFinL, 4.35 * areaScale, vTailEta, vTailSlope, 0.15, 0.48, 0.002, 0.25, 1.15, -rudL * 0.55, 0.0, fSum, mSum);
		AccumulatePanel(st, Vector(1.81, 3.54, -4.22), nFinR, 4.35 * areaScale, vTailEta, vTailSlope, 0.15, 0.48, 0.002, 0.25, 1.15, -rudR * 0.55, 0.0, fSum, mSum);

		// Station 9: Stealth Chine Fuselage & Configuration Body Drag/Moments
		AccumulateFuselageBody(st, fm, fSum, mSum);

		// Natural high-speed pitch/roll/yaw body damping floor (from fuselage/chines/inlets)
		float qRef = st.m_fQBar * Math.Max(fm.GetWingArea(), 10.0);
		float vSafe = Math.Max(st.m_fTasMs, 15.0);
		mSum[0] = mSum[0] - qRef * 10.7 * 0.045 * (st.m_fP * 10.7 / (2.0 * vSafe));
		mSum[1] = mSum[1] - qRef * 4.6 * 0.42 * (st.m_fQ * 4.6 / (2.0 * vSafe));
		mSum[2] = mSum[2] - qRef * 10.7 * 0.095 * (st.m_fR * 10.7 / (2.0 * vSafe));

		st.m_vAeroForceBody = fSum;
		st.m_vAeroMomentBody = mSum;

		// Total aerodynamic drag magnitude projected along opposing air-velocity direction
		vector vAirUnit = st.m_vAirVelBody * (1.0 / st.m_fTasMs);
		st.m_fTotalDragN = Math.Max(0.0, -vector.Dot(fSum, vAirUnit));
	}

	//------------------------------------------------------------------------------------------------
	//! Station 9: Stealth chine forebody moment (relaxed static stability), Sears-Haack wave drag,
	//! external store wave interference, bay/gear/STOVL door drag, rudder toe-in airbrake, and side drag.
	protected static void AccumulateFuselageBody(F35R_PhysicsState st, F35R_FlightModelComponent fm, inout vector fSum, inout vector mSum)
	{
		float sRef = Math.Max(fm.GetWingArea(), 10.0);
		float qBar = st.m_fQBar;
		float mach = st.m_fMach;
		float gearDown = 1.0 - st.m_fGearAnim;

		float effExtCD0 = Math.Max(st.m_fExtCD0, 0.0) * (1.0 + 0.85 * SmoothStep01(0.88, 1.18, mach));
		float waveDrag = fm.ComputeWaveDrag(mach);
		float bayDrag = 0.0;
		if (st.m_bBaysOpen)
			bayDrag = 0.014;

		float abDrag = 0.0;
		if (st.m_bAirBrake)
			abDrag = 0.135 * (1.0 - 0.30 * SmoothStep01(0.85, 1.25, mach));

		float stovlDrag = fm.GetStovlDragCD0() * Math.Clamp(st.m_fDoorOpen01, 0.0, 1.0);
		float gearDrag = fm.GetGearDragCD0() * gearDown;
		float asymDrag = 0.0028 * Math.Clamp(Math.AbsFloat(st.m_fAsymRollMomentKgM / 2500.0), 0.0, 2.0);
		float cdBody = fm.GetCD0Clean() + effExtCD0 + waveDrag + bayDrag + abDrag + stovlDrag + gearDrag + asymDrag;

		vector vUnit = st.m_vAirVelBody * (1.0 / Math.Max(st.m_fTasMs, 1.0));
		vector fParasite = -vUnit * (qBar * sRef * cdBody);
		fSum = fSum + fParasite;

		// Asymmetric external store drag yaw arm
		if (Math.AbsFloat(st.m_fAsymYawDragArm) > 0.0001)
			mSum[2] = mSum[2] + qBar * sRef * st.m_fAsymYawDragArm;

		// Side-force crossflow drag on fuselage + stealth chines
		float sinB = Math.Sin(Math.Clamp(st.m_fBetaRad, -PI_HALF, PI_HALF));
		float fSideFus = -0.34 * qBar * sRef * sinB * Math.AbsFloat(sinB) - 0.24 * qBar * sRef * st.m_fBetaRad;
		fSum[0] = fSum[0] + fSideFus;

		// Destabilizing chine forebody pitch moment (F-35 has slight relaxed static stability subsonically)
		float chineStability = 0.032 * (1.0 - 0.55 * SmoothStep01(0.92, 1.25, mach));
		mSum[1] = mSum[1] + qBar * sRef * Math.Max(fm.GetMeanChord(), 1.0) * chineStability * Math.Sin(2.0 * st.m_fAoARad) * 0.5;
	}

	//------------------------------------------------------------------------------------------------
	//! Lightweight trim/envelope query used by CLAW NDI feedforward without mutating aero state.
	static void EvaluateEnvelope(F35R_PhysicsState st, F35R_FlightModelComponent fm, out float clAlphaTotal, out float clMaxAvail)
	{
		float mach = st.m_fMach;
		clAlphaTotal = fm.ComputeLiftSlope(mach);
		float gearDown = 1.0 - st.m_fGearAnim;
		float aMax = fm.GetMaxAoADeg() * Math.DEG2RAD;
		float clUnused = 0.0;
		float cdUnused = 0.0;
		EvalPanelAero(aMax, clAlphaTotal, fm.GetVortexKv() * 0.85, 0.62, 0.01, 0.14, 1.15, clUnused, cdUnused);
		clMaxAvail = Math.Max(0.45, clUnused + fm.GetCL0() + fm.GetGearCLBonus() * gearDown);
	}
}
