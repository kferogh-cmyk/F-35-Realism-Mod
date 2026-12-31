//------------------------------------------------------------------------------------------------
//! Pratt & Whitney F135-PW-600 dual-spool turbofan & physical 3-post Rolls-Royce LiftSystem
//! propulsion solver for the F-35B Lightning II.
//!
//! Computes exact forces & moments at the 3 real propulsion stations:
//!  1. Forward shaft-driven LiftFan at (0.0, 1.55, +4.15) + dorsal inlet ram drag at (0.0, 3.25, +3.60)
//!  2. Aft 3-Bearing Swivel Module (3BSM) interpolating from (0.0, 2.42, -4.58) to (0.0, 1.85, -3.65)
//!  3. Left/Right wing Roll Posts at (-2.80, 2.33, -0.30) and (+2.80, 2.33, -0.30) (5 deg outward splay)
//------------------------------------------------------------------------------------------------
class F35R_PropulsionEngine
{
	static const float SPLAY_SIN = 0.087156; // sin(5 deg)
	static const float SPLAY_COS = 0.996195; // cos(5 deg)
	static const float MAX_LIFT_FAN_SL = 89000.0;   // ~20,000 lbf cold fan thrust
	static const float MAX_3BSM_SL = 80000.0;       // ~18,000 lbf hot swivel nozzle thrust
	static const float MAX_ROLL_POST_SL = 8700.0;   // ~1,950 lbf each (3,900 lbf total)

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
	//! Updates F135 dual-spool N2/N1/AB state, STOVL conversion kinematics, and hardware actuators.
	static void StepSpoolAndActuators(F35R_PhysicsState st, F35R_FlightModelComponent fm, float startTimeS, float convertTimeS, float dt)
	{
		bool engineOn = st.m_bEngineCmd && st.m_fInternalFuelKg > 0.0;
		if (engineOn)
			st.m_fEngineStart = Math.Min(1.0, st.m_fEngineStart + dt / Math.Max(startTimeS, 0.5));
		else
			st.m_fEngineStart = Math.Max(0.0, st.m_fEngineStart - dt / Math.Max(startTimeS * 1.3, 0.5));

		// Conversion blend & LiftSystem door/clutch sequence
		float convRate = dt / Math.Max(convertTimeS, 0.5);
		if (st.m_bStovlCmd)
			st.m_fStovlBlend = Math.Min(1.0, st.m_fStovlBlend + convRate);
		else
			st.m_fStovlBlend = Math.Max(0.0, st.m_fStovlBlend - convRate);

		st.m_fSupport = st.m_fStovlBlend;
		if (st.m_bTransOut)
			st.m_fSupport = Math.Max(st.m_fStovlBlend, SmoothStep01(80.0, 40.0, st.m_fSpeed));

		st.m_fDoorOpen01 = SmoothStep01(0.0, 0.30, st.m_fStovlBlend);
		st.m_fLiftFanClutch01 = fm.ComputeLiftFanAuthority(st.m_fStovlBlend);

		// Target unified RPM (0..1 = idle..MIL, >1 = AB 1..5)
		float rpmTarget = 0.0;
		if (engineOn)
		{
			rpmTarget = 0.15 + 0.85 * Math.Clamp(st.m_fInThrottle, 0.0, 1.0);
			if (st.m_fInThrottle > 1.02 && st.m_fStovlBlend < 0.04)
				rpmTarget = 1.0 + (st.m_fInThrottle - 1.0) * 5.0;

			if (st.m_fStovlBlend > 0.05 || st.m_fSupport > 0.05)
			{
				float floor = 0.85;
				if (st.m_bWeightOnWheels)
					floor = 0.55;
				rpmTarget = Math.Max(rpmTarget, Math.Clamp(st.m_fHoverDemand01 * 1.15 + 0.12, floor, 1.0));
			}
		}

		// Non-linear core/fan spool with AB light-off delay
		float n2Prev = st.m_fN2Core;
		st.m_fRpmUnified = fm.ComputeNonLinearSpool(st.m_fRpmUnified, rpmTarget, st.m_fEngineStart, dt, st.m_fAbLightTimer);

		float n2Target = 0.0;
		float n1Target = 0.0;
		if (engineOn && st.m_fEngineStart > 0.05)
		{
			float dryNorm = Math.Clamp(st.m_fRpmUnified, 0.0, 1.0);
			n2Target = 0.62 + 0.38 * dryNorm;
			n1Target = 0.28 + 0.72 * dryNorm;
			if (st.m_fRpmUnified > 1.0)
			{
				n2Target = Math.Min(1.04, n2Target + 0.03 * (st.m_fRpmUnified - 1.0));
				n1Target = Math.Min(1.08, n1Target + 0.05 * (st.m_fRpmUnified - 1.0));
			}
		}

		float n2Rate = Math.Clamp(dt * 3.8, 0.0, 1.0);
		if (n2Target < n2Prev)
			n2Rate = Math.Clamp(dt * 2.4, 0.0, 1.0);
		st.m_fN2Core = n2Prev + (n2Target - n2Prev) * n2Rate;
		st.m_fN1Fan = st.m_fN1Fan + (n1Target - st.m_fN1Fan) * Math.Clamp(dt * 3.0, 0.0, 1.0);

		// 5-zone afterburner stage & variable exhaust nozzle area
		if (st.m_fRpmUnified > 1.0 && st.m_fStovlBlend < 0.04)
			st.m_fAbZone = Math.Clamp((st.m_fRpmUnified - 1.0) * 2.0, 0.0, 1.0);
		else
			st.m_fAbZone = 0.0;

		float targetNozArea = Math.Max(st.m_fAbZone, 0.40 * (1.0 - SmoothStep01(0.25, 0.70, st.m_fRpmUnified)));
		st.m_fNozzleArea01 = st.m_fNozzleArea01 + (targetNozArea - st.m_fNozzleArea01) * Math.Clamp(dt * 3.0, 0.0, 1.0);

		// Net engine rotor angular momentum (counter-rotating LiftFan cancels 65% in STOVL)
		st.m_fRotorMomentumH = 1850.0 * st.m_fN2Core * (1.0 - 0.65 * st.m_fLiftFanClutch01);

		// Actuator rate-limiting for 3BSM pitch/yaw, VAVBN vanes, and 3-post thrust valves
		float maxAngle = fm.GetNozzleMaxAngleDeg();
		float pitchTgt = Math.Clamp(st.m_f3BsmPitchCmdDeg, 0.0, maxAngle);
		float yawTgt = Math.Clamp(st.m_f3BsmYawCmdDeg, -12.0, 12.0);
		float vaneTgt = Math.Clamp(st.m_fVavbnPitchCmdDeg, -10.0, 25.0);
		st.m_f3BsmPitchDeg = st.m_f3BsmPitchDeg + Math.Clamp(pitchTgt - st.m_f3BsmPitchDeg, -42.0 * dt, 42.0 * dt);
		st.m_f3BsmYawDeg = st.m_f3BsmYawDeg + Math.Clamp(yawTgt - st.m_f3BsmYawDeg, -36.0 * dt, 36.0 * dt);
		st.m_fVavbnPitchDeg = st.m_fVavbnPitchDeg + Math.Clamp(vaneTgt - st.m_fVavbnPitchDeg, -48.0 * dt, 48.0 * dt);

		float tRate = Math.Clamp(dt * 9.5, 0.0, 1.0);
		st.m_fThrustLiftFanN = st.m_fThrustLiftFanN + (st.m_fThrustLiftFanCmdN - st.m_fThrustLiftFanN) * tRate;
		st.m_fThrust3BsmN = st.m_fThrust3BsmN + (st.m_fThrust3BsmCmdN - st.m_fThrust3BsmN) * tRate;
		st.m_fThrustRollPostLN = st.m_fThrustRollPostLN + (st.m_fThrustRollPostLCmdN - st.m_fThrustRollPostLN) * tRate;
		st.m_fThrustRollPostRN = st.m_fThrustRollPostRN + (st.m_fThrustRollPostRCmdN - st.m_fThrustRollPostRN) * tRate;
	}

	//------------------------------------------------------------------------------------------------
	//! Computes DSI inlet recovery factor (rolls off above M 1.35 and high sideslip).
	static float ComputeDsiRecovery(float mach, float betaRad)
	{
		float machLoss = 1.0 - 0.14 * SmoothStep01(1.35, 1.62, mach);
		float betaLoss = 1.0 - 0.08 * SmoothStep01(18.0 * Math.DEG2RAD, 36.0 * Math.DEG2RAD, Math.AbsFloat(betaRad));
		return Math.Clamp(machLoss * betaLoss, 0.78, 1.0);
	}

	//------------------------------------------------------------------------------------------------
	//! Evaluates total available Rolls-Royce LiftSystem vertical thrust (N), including delta/theta
	//! lapse, suckdown, fountain lift, and wind-coupled Hot Gas Ingestion (HGI).
	static float ComputeHoverAvailN(F35R_PhysicsState st, F35R_FlightModelComponent fm, float rpm)
	{
		return fm.ComputeMaxHoverThrustN(
			rpm,
			st.m_fAltM,
			st.m_fAglM,
			st.m_fHoverHealth,
			st.m_fSlTempC,
			st.m_fSlPressPa,
			-st.m_fRelWindFwdMs,
			st.m_fRelWindSideMs,
			st.m_fBankRad);
	}

	//------------------------------------------------------------------------------------------------
	//! Sums exact body forces & CG-referenced moments from the CTOL/3BSM main nozzle, forward
	//! LiftFan + dorsal inlet ram drag, and left/right wing Roll Posts.
	static void ComputeForcesAndMoments(F35R_PhysicsState st, F35R_FlightModelComponent fm)
	{
		st.m_vPropForceBody = vector.Zero;
		st.m_vPropMomentBody = vector.Zero;
		st.m_fRamDragN = 0.0;

		float dsi = ComputeDsiRecovery(st.m_fMach, st.m_fBetaRad);
		st.m_fThrustDryMaxN = fm.ComputeDryThrustMaxN(st.m_fAltM, st.m_fMach, st.m_fSlTempC, st.m_fSlPressPa) * dsi;

		// Available hover capacity (live RPM and 100%-MIL reference for VL margin telemetry)
		st.m_fMaxHoverAvailN = ComputeHoverAvailN(st, fm, st.m_fRpmUnified);
		st.m_fMaxHoverMilAvailN = fm.ComputeMaxHoverThrustN(1.0, st.m_fAltM, Math.Min(st.m_fAglM, 50.0), st.m_fHoverHealth, st.m_fSlTempC, st.m_fSlPressPa);

		float windMagGe = Math.Sqrt(st.m_fRelWindFwdMs * st.m_fRelWindFwdMs + st.m_fRelWindSideMs * st.m_fRelWindSideMs);
		st.m_fStovlGeIntensity = Math.Clamp((1.0 - st.m_fAglM / 14.0) * st.m_fStovlBlend * (0.65 + 0.35 * Math.Clamp(windMagGe / 12.0, 0.0, 1.0)), 0.0, 1.0);

		vector fSum = vector.Zero;
		vector mSum = vector.Zero;

		// 1. Main engine / 3BSM thrust vector (interpolates position from CTOL exit to STOVL swivel)
		float nozRad = st.m_f3BsmPitchDeg * Math.DEG2RAD;
		float yawRad = st.m_f3BsmYawDeg * Math.DEG2RAD;
		float tMain = st.m_fThrust3BsmN;
		if (st.m_fStovlBlend < 0.01 && st.m_fSupport < 0.01)
		{
			tMain = fm.ComputeThrustN(st.m_fRpmUnified, st.m_fAltM, st.m_fMach, st.m_fCasMs, 0.0, st.m_fSlTempC, st.m_fSlPressPa);
			tMain = tMain * (1.0 - 0.08 * SmoothStep01(18.0 * Math.DEG2RAD, 36.0 * Math.DEG2RAD, Math.AbsFloat(st.m_fBetaRad)));
			st.m_fThrust3BsmN = tMain;
		}
		st.m_fThrustCtolN = Math.Max(0.0, tMain * Math.Cos(nozRad));

		float sinNoz = Math.Sin(nozRad);
		float cosNoz = Math.Cos(nozRad);
		vector f3Bsm = Vector(-tMain * Math.Sin(yawRad), tMain * sinNoz, tMain * cosNoz * Math.Cos(yawRad));
		float z3Bsm = -4.58 + 0.93 * SmoothStep01(0.0, 90.0, st.m_f3BsmPitchDeg);
		float y3Bsm = 2.42 - 0.57 * SmoothStep01(0.0, 90.0, st.m_f3BsmPitchDeg);
		vector p3Bsm = Vector(0.0, y3Bsm, z3Bsm);
		fSum = fSum + f3Bsm;
		mSum = mSum + F35R_PhysicsState.ForceToMomentBody(p3Bsm - st.m_vCgLocal, f3Bsm);

		// 2. Forward LiftFan + dorsal inlet momentum (ram) drag
		float tFan = st.m_fThrustLiftFanN;
		if (tFan > 1.0)
		{
			float vaneRad = st.m_fVavbnPitchDeg * Math.DEG2RAD;
			vector fFan = Vector(0.0, tFan * Math.Cos(vaneRad), -tFan * Math.Sin(vaneRad));
			fSum = fSum + fFan;
			mSum = mSum + F35R_PhysicsState.ForceToMomentBody(Vector(0.0, 1.55, 4.15) - st.m_vCgLocal, fFan);
		}

		if (st.m_fStovlBlend > 0.01 && st.m_fTasMs > 1.0)
		{
			float ramN = fm.ComputeStovlRamDragN(st.m_fMaxHoverAvailN, st.m_fTasMs, st.m_fLiftFanClutch01);
			st.m_fRamDragN = ramN;
			if (ramN > 1.0)
			{
				vector fRam = -st.m_vAirVelBody * (ramN / Math.Max(st.m_fTasMs, 1.0));
				fSum = fSum + fRam;
				mSum = mSum + F35R_PhysicsState.ForceToMomentBody(Vector(0.0, 3.25, 3.60) - st.m_vCgLocal, fRam);
			}
		}

		// 3. Left & Right wing Roll Posts (5 deg outward splay)
		float tRpL = st.m_fThrustRollPostLN;
		if (tRpL > 1.0)
		{
			vector fRpL = Vector(tRpL * SPLAY_SIN, tRpL * SPLAY_COS, 0.0);
			fSum = fSum + fRpL;
			mSum = mSum + F35R_PhysicsState.ForceToMomentBody(Vector(-2.80, 2.33, -0.30) - st.m_vCgLocal, fRpL);
		}

		float tRpR = st.m_fThrustRollPostRN;
		if (tRpR > 1.0)
		{
			vector fRpR = Vector(-tRpR * SPLAY_SIN, tRpR * SPLAY_COS, 0.0);
			fSum = fSum + fRpR;
			mSum = mSum + F35R_PhysicsState.ForceToMomentBody(Vector(2.80, 2.33, -0.30) - st.m_vCgLocal, fRpR);
		}

		st.m_vPropForceBody = fSum;
		st.m_vPropMomentBody = mSum;

		// Instantaneous fuel flow
		if (st.m_bEngineCmd && st.m_fInternalFuelKg > 0.0)
		{
			float dryN = Math.Min(st.m_fThrustDryMaxN, tMain);
			st.m_fFuelFlowKgS = fm.ComputeFuelFlowKgS(st.m_fRpmUnified, dryN, tMain, st.m_fStovlBlend, st.m_fHoverDemand01, st.m_fMach, st.m_fAltM, st.m_fSlTempC);
		}
		else
		{
			st.m_fFuelFlowKgS = 0.0;
		}
	}
}
