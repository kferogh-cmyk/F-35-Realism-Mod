//! Clean-room F-35B EFM Layer 3: Pratt & Whitney F135-PW-600 propulsion + full STOVL suite.
//! Models non-linear N1/N2 spool dynamics, Mach/density-dependent dry & afterburner thrust,
//! TSFC fuel flow, AB light-off delay & step, windmill drag, compressor stall/surge susceptibility,
//! Lift Fan (up to 88 kN + ram drag), 3-Bearing Swivel Module (3BSM 0-95 deg), wing roll posts,
//! and ground-effect suckdown / hot-gas ingestion.

class F35EFM_EngineState
{
	float m_fN1Pct;             // Fan speed (0..104%)
	float m_fN2Pct;             // Core speed (0..103%)
	float m_fAbTimerS;          // Light-off delay accumulator
	float m_fAbBlend01;         // 0 = dry, 1 = full AB
	float m_fMainThrustN;       // 3BSM core thrust magnitude (N)
	float m_fLiftFanThrustN;    // Shaft-driven Lift Fan thrust (N)
	float m_fRollPostLeftN;     // Left wing roll-post bleed thrust (N)
	float m_fRollPostRightN;    // Right wing roll-post bleed thrust (N)
	float m_fRamDragN;          // Inlet + Lift Fan ram drag (N)
	float m_fFuelFlowKgS;       // Total fuel consumption (kg/s)
	float m_fEgtC;              // Exhaust gas temperature (deg C)
	bool m_bRunning;
	bool m_bAfterburner;
	bool m_bCompressorSurge;
	float m_fSurgeTimerS;

	void Reset()
	{
		m_fN1Pct = 62.0;
		m_fN2Pct = 68.0;
		m_fAbTimerS = 0.0;
		m_fAbBlend01 = 0.0;
		m_fMainThrustN = 0.0;
		m_fLiftFanThrustN = 0.0;
		m_fRollPostLeftN = 0.0;
		m_fRollPostRightN = 0.0;
		m_fRamDragN = 0.0;
		m_fFuelFlowKgS = 0.0;
		m_fEgtC = 540.0;
		m_bRunning = true;
		m_bAfterburner = false;
		m_bCompressorSurge = false;
		m_fSurgeTimerS = 0.0;
	}
}

class F35EFM_Propulsion
{
	static const float SL_THRUST_MIL_N = 120100.0;     // F135-PW-600 dry MIL (N)
	static const float SL_THRUST_AB_N = 182377.0;      // F135-PW-600 MAX AB (N)
	static const float SL_STOVL_TOTAL_N = 185000.0;    // ~185 kN total STOVL hover thrust (published F-35B class)
	static const float SL_LIFT_FAN_MAX_N = 98000.0;    // Lift Fan peak margin for pitch-split modulation
	static const float SL_ROLL_POST_MAX_N = 17300.0;   // Wing roll post bleed thrust (max per side)
	static const float MIL_DETENT = 0.82;              // Throttle fraction for MIL detent
	static const float AB_LIGHTOFF_DELAY_S = 0.65;
	static const float TSFC_MIL = 0.0000215;           // kg/(N*s) (~0.76 lb/lbf/hr)
	static const float TSFC_AB = 0.0000515;            // kg/(N*s) (~1.82 lb/lbf/hr)

	// Enfusion body coordinates (+X Right, +Y Up, +Z Forward)
	static const float NOZZLE_Z = -3.75;
	static const float LIFT_FAN_Z = 3.35;
	static const float ROLL_POST_X = 3.80;
	static const float ROLL_POST_Z = -0.10;

	// Net residual rotor angular momentum (N*m*s)
	static const float ROTOR_H_CORE_MAX = 3600.0;      // Along +Z (forward)
	static const float ROTOR_H_FAN_MAX = 450.0;        // Along +Y (vertical Lift Fan)

	ref F35EFM_EngineState m_State;

	// Scratch fields for Step decomposition (zero-allocation per-substep intermediates)
	protected float m_fScrSigma;
	protected float m_fScrTheta;
	protected float m_fScrDryFrac;
	protected float m_fScrThrustScaleN1;
	protected float m_fScrAvailMil;
	protected float m_fScrAvailAb;
	protected float m_fScrCoreThrust;
	protected float m_fScrLiftFanActive;
	protected float m_fScrNozRad;
	protected float m_fScrJetSuckdownN;
	protected float m_fScrFanBudget;
	protected float m_fScrFanY;
	protected float m_fScrFanZ;
	protected float m_fScrMainThrust;
	protected float m_fScrRollL;
	protected float m_fScrRollR;
	protected float m_fScrRamDrag;
	protected float m_fScrNozX;
	protected float m_fScrNozY;
	protected float m_fScrNozZ;

	void F35EFM_Propulsion()
	{
		m_State = new F35EFM_EngineState();
		m_State.Reset();
	}

	void Reset(bool running)
	{
		m_State.Reset();
		m_State.m_bRunning = running;
		if (!running)
		{
			m_State.m_fN1Pct = 0.0;
			m_State.m_fN2Pct = 0.0;
			m_State.m_fEgtC = 20.0;
		}
	}

	void Step(
		float throttle01,
		bool engineStart,
		float nozzleDeg,
		float liftFanDoor01,
		float rollPostCmd,
		float yawVaneRad,
		float stovlPitchCmd,
		float liftFanVaneRad,
		float stovlBlend01,
		F35EFM_AtmosphereSample atm,
		F35EFM_AirdataState air,
		F35EFM_DamageState dmg,
		vector cgLocal,
		float dt,
		out vector outForceBody,
		out vector outTorqueBody
	)
	{
		UpdateEngineAndCore(throttle01, engineStart, stovlBlend01, atm, air, dmg, dt);
		ComputeStovlPowerSplit(nozzleDeg, liftFanDoor01, rollPostCmd, liftFanVaneRad, stovlPitchCmd, stovlBlend01, air, dmg, cgLocal);
		ComputePropulsionForce(yawVaneRad, outForceBody);
		ComputePropulsionTorque(cgLocal, outTorqueBody);
		UpdateFuelAndEgt(dt);
	}

	protected void UpdateEngineAndCore(
		float throttle01,
		bool engineStart,
		float stovlBlend01,
		F35EFM_AtmosphereSample atm,
		F35EFM_AirdataState air,
		F35EFM_DamageState dmg,
		float dt
	)
	{
		F35EFM_EngineState st = m_State;
		float thr = F35EFM_Math.Clamp01(throttle01);
		float mach = air.m_fMach;
		float sigma = F35EFM_Math.Clamp(atm.m_fSigma, 0.05, 1.35);
		float theta = F35EFM_Math.Clamp(atm.m_fTheta, 0.65, 1.25);
		m_fScrSigma = sigma;
		m_fScrTheta = theta;

		st.m_bRunning = engineStart && dmg.m_fEngineHealth > 0.15;

		// Non-linear spool targets: N2 core leads N1 fan
		float dryFrac = F35EFM_Math.Clamp01(thr / MIL_DETENT);
		m_fScrDryFrac = dryFrac;
		float n2Target = 0.0;
		float n1Target = 0.0;
		if (st.m_bRunning)
		{
			n2Target = F35EFM_Math.Lerp(64.0, 100.0, dryFrac);
			n1Target = F35EFM_Math.Lerp(55.0, 102.0, dryFrac * dryFrac * 0.25 + dryFrac * 0.75);
		}
		else
		{
			// Windmilling speed from forward airspeed
			n1Target = F35EFM_Math.Clamp(air.m_fTAS * 0.12, 0.0, 26.0);
			n2Target = n1Target * 0.65;
		}

		// Non-linear spool time constants: slower from idle->75%, fast above 75%
		float spoolRateFactor = F35EFM_Math.Lerp(0.45, 1.55, F35EFM_Math.SmoothStep(60.0, 92.0, st.m_fN1Pct));
		float tauN2 = 0.85 / spoolRateFactor;
		float tauN1 = 1.25 / spoolRateFactor;
		if (!st.m_bRunning)
		{
			tauN2 = 3.2;
			tauN1 = 4.0;
		}
		st.m_fN2Pct = F35EFM_Math.Lerp(st.m_fN2Pct, n2Target, F35EFM_Math.Clamp01(dt / tauN2));
		st.m_fN1Pct = F35EFM_Math.Lerp(st.m_fN1Pct, n1Target, F35EFM_Math.Clamp01(dt / tauN1));

		// Afterburner logic: disabled in STOVL hover mode & below 94% N1
		bool abAllowed = st.m_bRunning && stovlBlend01 < 0.20 && st.m_fN1Pct > 94.0 && dmg.m_fEngineHealth > 0.4;
		bool abReq = abAllowed && thr > MIL_DETENT + 0.02;
		float abFrac = F35EFM_Math.InvLerp(MIL_DETENT, 1.0, thr);
		if (abReq)
		{
			st.m_fAbTimerS += dt;
			if (st.m_fAbTimerS >= AB_LIGHTOFF_DELAY_S)
			{
				st.m_bAfterburner = true;
				st.m_fAbBlend01 = F35EFM_Math.SlewToward(st.m_fAbBlend01, F35EFM_Math.Max(0.28, abFrac), 2.8, dt);
			}
		}
		else
		{
			st.m_fAbTimerS = F35EFM_Math.Max(0.0, st.m_fAbTimerS - dt * 2.5);
			st.m_bAfterburner = false;
			st.m_fAbBlend01 = F35EFM_Math.SlewToward(st.m_fAbBlend01, 0.0, 5.0, dt);
		}

		// Compressor stall / surge susceptibility at extreme alpha/beta transients + high Mach
		float aDeg = F35EFM_Math.Abs(air.m_fAlphaRad * F35EFM_Math.RAD2DEG);
		float bDeg = F35EFM_Math.Abs(air.m_fBetaRad * F35EFM_Math.RAD2DEG);
		bool extremeInlet = (aDeg > 58.0 && bDeg > 18.0 && mach > 0.45) || (bDeg > 26.0 && mach > 0.65);
		if (st.m_bRunning && extremeInlet)
		{
			st.m_fSurgeTimerS = F35EFM_Math.Min(st.m_fSurgeTimerS + dt, 2.5);
			if (st.m_fSurgeTimerS > 0.45)
				st.m_bCompressorSurge = true;
		}
		else
		{
			st.m_fSurgeTimerS = F35EFM_Math.Max(0.0, st.m_fSurgeTimerS - dt * 1.6);
			if (st.m_fSurgeTimerS < 0.05)
				st.m_bCompressorSurge = false;
		}

		// Altitude & Mach lapse model for F135-PW-600 (DSI recovery roll-off past M1.35 caps top speed near M1.6)
		float milLapse = F35EFM_Math.SafePow(sigma, 0.72) * (1.0 - 0.14 * F35EFM_Math.Clamp(mach, 0.0, 0.9) + 0.14 * F35EFM_Math.Clamp(mach - 0.6, 0.0, 0.8));
		float dsiLoss = F35EFM_Math.Max(mach - 1.35, 0.0) * 0.24;
		float abLapse = F35EFM_Math.SafePow(sigma, 0.68) * F35EFM_Math.Max(1.0 + 0.16 * F35EFM_Math.Clamp(mach, 0.0, 1.55) - dsiLoss, 0.45);

		float thrustScaleN1 = F35EFM_Math.SafePow(F35EFM_Math.Clamp(st.m_fN1Pct / 100.0, 0.0, 1.05), 3.15);
		float availMil = SL_THRUST_MIL_N * milLapse * dmg.m_fEngineHealth;
		float availAb = SL_THRUST_AB_N * abLapse * dmg.m_fEngineHealth;
		m_fScrThrustScaleN1 = thrustScaleN1;
		m_fScrAvailMil = availMil;
		m_fScrAvailAb = availAb;

		float coreThrust = 0.0;
		if (st.m_bRunning)
		{
			float dryT = availMil * F35EFM_Math.Clamp01(thrustScaleN1);
			float abDelta = F35EFM_Math.Max(availAb - availMil, 0.0) * st.m_fAbBlend01;
			coreThrust = dryT + abDelta;
			if (st.m_bCompressorSurge)
				coreThrust *= 0.42;
		}
		m_fScrCoreThrust = coreThrust;
	}

	protected void ComputeStovlPowerSplit(
		float nozzleDeg,
		float liftFanDoor01,
		float rollPostCmd,
		float liftFanVaneRad,
		float stovlPitchCmd,
		float stovlBlend01,
		F35EFM_AirdataState air,
		F35EFM_DamageState dmg,
		vector cgLocal
	)
	{
		F35EFM_EngineState st = m_State;
		float sigma = m_fScrSigma;
		float thrustScaleN1 = m_fScrThrustScaleN1;
		float coreThrust = m_fScrCoreThrust;

		// STOVL Lift Fan & Hot-Gas Ingestion / Suckdown ground effect
		float doorReady = F35EFM_Math.SmoothStep(0.55, 0.95, liftFanDoor01);
		float liftFanActive = F35EFM_Math.Clamp01(doorReady * stovlBlend01) * dmg.m_fLiftFanHealth;
		m_fScrLiftFanActive = liftFanActive;
		float nozRadBal = F35EFM_Math.Clamp(nozzleDeg, 0.0, 95.0) * F35EFM_Math.DEG2RAD;
		m_fScrNozRad = nozRadBal;
		float sinNoz = F35EFM_Math.Clamp01(Math.Sin(nozRadBal));
		float casKtProp = air.m_fCAS * F35EFM_Math.MS_TO_KT;
		float xflow = F35EFM_Math.SmoothStep(15.0, 55.0, casKtProp) * (1.0 - F35EFM_Math.SmoothStep(105.0, 165.0, casKtProp));
		float jetSuckdownN = 0.0;
		float suckdownScale = 1.0;
		float hgiEgtRise = 0.0;
		if (liftFanActive > 0.05 && air.m_fAltitudeAGL < 8.5)
		{
			float hFactor = 1.0 - F35EFM_Math.Clamp01(air.m_fAltitudeAGL / 8.5);
			// Hot gas ingestion lowers thrust and raises EGT near the deck; mild fountain lift cushions very low AGL
			suckdownScale = 1.0 - 0.065 * hFactor * hFactor + 0.03 * F35EFM_Math.SmoothStep(4.0, 1.0, air.m_fAltitudeAGL);
			hgiEgtRise = 120.0 * hFactor * hFactor;
		}
		if (hgiEgtRise > 0.0)
			st.m_fEgtC = F35EFM_Math.Max(st.m_fEgtC, 650.0 + hgiEgtRise);

		// In STOVL mode, power splits between 3BSM core nozzle (~46%), shaft-driven Lift Fan (~46%),
		// and wing roll-post bleed ducts (~8% total), moment-balanced about CG.
		float fanBudget = 0.0;
		float fFanY = 0.0;
		float fFanZ = 0.0;
		float mainThrust = coreThrust;
		float rollL = 0.0;
		float rollR = 0.0;
		// Forward-speed inlet ram/spillage drag (prevents unrealistic supersonic excess past M1.6)
		float ramDrag = air.m_fQbarPa * 0.88 * (0.18 + 0.45 * F35EFM_Math.Max(air.m_fMach - 1.0, 0.0));

		if (liftFanActive > 0.01 && st.m_bRunning)
		{
			// Power transfer from core turbine to Lift Fan via drive shaft
			float stovlAvail = SL_STOVL_TOTAL_N * F35EFM_Math.SafePow(sigma, 0.75) * dmg.m_fEngineHealth * suckdownScale;
			float shaftPower = stovlAvail * F35EFM_Math.Clamp01(thrustScaleN1);
			// Power conservation: shaft power unloaded from the Lift Fan returns to the 3BSM core as the nozzle rotates aft
			float vertShare = F35EFM_Math.Clamp01(sinNoz * liftFanActive);
			float nozNom = F35EFM_Math.Lerp(coreThrust, shaftPower * 0.460, vertShare);
			float postBase = shaftPower * 0.040 * vertShare;

			// Active FBW pitch-moment thrust split (+stovlPitchCmd = nose UP -> more Lift Fan, less 3BSM)
			float pitchAuth = F35EFM_Math.Clamp01(liftFanActive * F35EFM_Math.SmoothStep(0.02, 0.25, sinNoz));
			float pitchShift = F35EFM_Math.Clamp(stovlPitchCmd, -1.0, 1.0) * 0.22 * shaftPower * pitchAuth;
			mainThrust = F35EFM_Math.Max(nozNom - pitchShift * 0.55, 0.0);

			float fanArm = F35EFM_Math.Max(LIFT_FAN_Z - cgLocal[2], 0.5);
			float nozArm = F35EFM_Math.Max(cgLocal[2] - NOZZLE_Z, 0.5);
			float fanBal = (mainThrust * sinNoz * nozArm) / fanArm;
			float fanTarget = F35EFM_Math.Clamp(fanBal + pitchShift, 0.0, SL_LIFT_FAN_MAX_N * suckdownScale);
			fanBudget = fanTarget * F35EFM_Math.SmoothStep(0.01, 0.15, liftFanActive);

			// Wing roll-post differential thrust (+rollPostCmd = right wing down -> lift LEFT wing up)
			float rCmd = F35EFM_Math.Clamp(rollPostCmd, -1.0, 1.0);
			float postDiff = SL_ROLL_POST_MAX_N * 0.65 * vertShare * rCmd;
			rollL = F35EFM_Math.Max(0.0, postBase + postDiff);
			rollR = F35EFM_Math.Max(0.0, postBase - postDiff);

			// Lift Fan vectoring louver vane
			float vane = F35EFM_Math.Clamp(liftFanVaneRad, -0.28, 0.40);
			fFanY = fanBudget * Math.Cos(vane);
			fFanZ = fanBudget * Math.Sin(vane);

			// Lift Fan inlet momentum (ram) drag opposes forward airspeed
			float mDotFan = fanBudget / 360.0;
			ramDrag = mDotFan * F35EFM_Math.Max(air.m_vRelVelBody[2], 0.0);

			// Jet-in-crossflow suckdown
			jetSuckdownN = 0.055 * (fanBudget + mainThrust * sinNoz) * xflow;
		}
		else if (!st.m_bRunning)
		{
			// Windmill drag when engine is shut down
			ramDrag = air.m_fQbarPa * 0.24;
		}

		m_fScrJetSuckdownN = jetSuckdownN;
		m_fScrFanBudget = fanBudget;
		m_fScrFanY = fFanY;
		m_fScrFanZ = fFanZ;
		m_fScrMainThrust = mainThrust;
		m_fScrRollL = rollL;
		m_fScrRollR = rollR;
		m_fScrRamDrag = ramDrag;
	}

	protected void ComputePropulsionForce(float yawVaneRad, out vector outForceBody)
	{
		// 3BSM nozzle vectoring angle (0 deg = pure aft/forward thrust, 95 deg = slightly forward brake)
		float nozRad = m_fScrNozRad;
		float fNozY = m_fScrMainThrust * Math.Sin(nozRad);
		float fNozZ = m_fScrMainThrust * Math.Cos(nozRad);
		float fNozX = -m_fScrMainThrust * Math.Sin(yawVaneRad) * m_fScrLiftFanActive * 0.35;
		m_fScrNozX = fNozX;
		m_fScrNozY = fNozY;
		m_fScrNozZ = fNozZ;

		// Net propulsion force in Enfusion body frame (+X right, +Y up, +Z fwd)
		float totalFx = fNozX;
		float totalFy = fNozY + m_fScrFanY + m_fScrRollL + m_fScrRollR - m_fScrJetSuckdownN;
		float totalFz = fNozZ + m_fScrFanZ - m_fScrRamDrag;
		outForceBody = Vector(totalFx, totalFy, totalFz);
	}

	protected void ComputePropulsionTorque(vector cgLocal, out vector outTorqueBody)
	{
		// Compute exact moments around dynamic CG
		vector rNoz = Vector(0.0 - cgLocal[0], -0.15 - cgLocal[1], NOZZLE_Z - cgLocal[2]);
		vector rFan = Vector(0.0 - cgLocal[0], 0.75 - cgLocal[1], LIFT_FAN_Z - cgLocal[2]);
		vector rPostL = Vector(-ROLL_POST_X - cgLocal[0], 0.0 - cgLocal[1], ROLL_POST_Z - cgLocal[2]);
		vector rPostR = Vector(ROLL_POST_X - cgLocal[0], 0.0 - cgLocal[1], ROLL_POST_Z - cgLocal[2]);

		vector tNoz = F35EFM_Math.VectorCross(rNoz, Vector(m_fScrNozX, m_fScrNozY, m_fScrNozZ));
		vector tFan = F35EFM_Math.VectorCross(rFan, Vector(0.0, m_fScrFanY, m_fScrFanZ - m_fScrRamDrag * 0.6));
		vector tPostL = F35EFM_Math.VectorCross(rPostL, Vector(0.0, m_fScrRollL, 0.0));
		vector tPostR = F35EFM_Math.VectorCross(rPostR, Vector(0.0, m_fScrRollR, 0.0));
		outTorqueBody = tNoz + tFan + tPostL + tPostR;
	}

	protected void UpdateFuelAndEgt(float dt)
	{
		F35EFM_EngineState st = m_State;

		// TSFC fuel flow
		float dryFlow = F35EFM_Math.Max(m_fScrCoreThrust - (m_fScrAvailAb - m_fScrAvailMil) * st.m_fAbBlend01, 0.0) * TSFC_MIL * Math.Sqrt(m_fScrTheta);
		float abFlow = F35EFM_Math.Max(m_fScrAvailAb - m_fScrAvailMil, 0.0) * st.m_fAbBlend01 * TSFC_AB * Math.Sqrt(m_fScrTheta);
		if (st.m_bRunning)
			st.m_fFuelFlowKgS = F35EFM_Math.Max(dryFlow + abFlow, 0.18);
		else
			st.m_fFuelFlowKgS = 0.0;

		// EGT estimate
		float egtTarget = 20.0;
		if (st.m_bRunning)
			egtTarget = F35EFM_Math.Lerp(480.0, 960.0, m_fScrDryFrac) + 220.0 * st.m_fAbBlend01;
		st.m_fEgtC = F35EFM_Math.Lerp(st.m_fEgtC, egtTarget, F35EFM_Math.Clamp01(dt * 0.8));

		st.m_fMainThrustN = m_fScrMainThrust;
		st.m_fLiftFanThrustN = m_fScrFanBudget;
		st.m_fRollPostLeftN = m_fScrRollL;
		st.m_fRollPostRightN = m_fScrRollR;
		st.m_fRamDragN = m_fScrRamDrag;
	}

	//! Returns F135 core + Lift Fan residual rotor angular momentum vector in Enfusion body frame (N*m*s).
	vector GetRotorAngularMomentumBody()
	{
		float fanFrac = F35EFM_Math.Clamp01(m_State.m_fLiftFanThrustN / 89000.0);
		float coreFrac = F35EFM_Math.Clamp01(m_State.m_fN2Pct / 100.0);
		return Vector(0.0, ROTOR_H_FAN_MAX * fanFrac, ROTOR_H_CORE_MAX * coreFrac);
	}
}
