//! Clean-room F-35B EFM Layer 4: Gain-Scheduled Inner-Loop Fly-By-Wire (FBW) Control Laws (CLAWs).
//! - CTOL Pitch: High-speed G-command (+7.0g / -3.0g) blending smoothly into low-speed AoA/pitch-rate
//!   command (~50 deg AoA limit), lead-compensated damping, anti-windup PI trim integrator, WoW protection.
//! - CTOL Roll: Stability-axis roll-rate command with anti-windup PI trim and Mach/q control allocation
//!   across differential tailerons and flaperons.
//! - CTOL Yaw: Turn coordination, filtered beta-dot yaw damping, and anti-windup sideslip PI trim.
//! - STOVL UCL: Smooth 0..250 kt blend driving Lift Fan / 3BSM pitch split, wing roll posts, yaw vane,
//!   and Lift Fan louver vanes with anti-windup attitude/rate stabilization.

class F35EFM_FBW
{
	static const int CLAW_CTOL_NORMAL = 0;
	static const int CLAW_CTOL_APPROACH = 1;
	static const int CLAW_STOVL_UCL = 2;
	static const int CLAW_DEGRADED_DIRECT = 3;

	static const float G_LIMIT_POS = 7.0;
	static const float G_LIMIT_NEG = -3.0;
	static const float AOA_LIMIT_DEG = 50.0;
	static const float MAX_STAB_ROLL_RATE = 4.2;   // rad/s (~240 deg/s)

	protected float m_fPitchInt;
	protected float m_fRollInt;
	protected float m_fYawInt;
	protected float m_fStovlPitchInt;
	protected float m_fStovlRollInt;
	protected float m_fPitchCmdFilt;
	protected float m_fBetaDotFilt;
	protected float m_fPrevBetaRad;

	// Scratch fields for Step decomposition (zero-allocation per-substep intermediates)
	protected float m_fScrADeg;
	protected float m_fScrBDeg;
	protected float m_fScrCasKt;
	protected float m_fScrQ;
	protected float m_fScrQGain;
	protected float m_fScrStovlCtrlW;
	protected float m_fScrPilotNozDeg;
	protected float m_fScrActTailSym;
	protected float m_fScrActFlapDiff;
	protected float m_fScrActRudSym;
	protected float m_fScrTailSymCmd;
	protected float m_fScrStovlRollAero;
	protected float m_fScrUYawStovl;
	protected float m_fScrPStab;
	protected float m_fScrTailDiffCmd;
	protected float m_fScrFlapDiffCmd;
	protected float m_fScrFlapDroop;

	// Outputs
	int m_iClawMode;
	float m_fStovlBlend01;
	float m_fStovlPitchCmd;
	float m_fTailLCmdRad;
	float m_fTailRCmdRad;
	float m_fFlapLCmdRad;
	float m_fFlapRCmdRad;
	float m_fLefCmdRad;
	float m_fRudLCmdRad;
	float m_fRudRCmdRad;
	float m_fNozzleCmdDeg;
	float m_fLiftFanDoorCmd01;
	float m_fLiftFanVaneCmdRad;
	float m_fRollPostCmd;
	float m_fYawVaneCmdRad;

	void F35EFM_FBW()
	{
		Reset();
	}

	void Reset()
	{
		m_fPitchInt = 0.0;
		m_fRollInt = 0.0;
		m_fYawInt = 0.0;
		m_fStovlPitchInt = 0.0;
		m_fStovlRollInt = 0.0;
		m_fPitchCmdFilt = 0.0;
		m_fBetaDotFilt = 0.0;
		m_fPrevBetaRad = 0.0;

		m_iClawMode = CLAW_CTOL_NORMAL;
		m_fStovlBlend01 = 0.0;
		m_fStovlPitchCmd = 0.0;
		m_fTailLCmdRad = 0.0;
		m_fTailRCmdRad = 0.0;
		m_fFlapLCmdRad = 0.0;
		m_fFlapRCmdRad = 0.0;
		m_fLefCmdRad = 0.0;
		m_fRudLCmdRad = 0.0;
		m_fRudRCmdRad = 0.0;
		m_fNozzleCmdDeg = 0.0;
		m_fLiftFanDoorCmd01 = 0.0;
		m_fLiftFanVaneCmdRad = 0.0;
		m_fRollPostCmd = 0.0;
		m_fYawVaneCmdRad = 0.0;
	}

	void ResetTrim()
	{
		m_fPitchInt = 0.0;
		m_fRollInt = 0.0;
		m_fYawInt = 0.0;
		m_fStovlPitchInt = 0.0;
		m_fStovlRollInt = 0.0;
	}

	void Step(
		F35EFM_PilotInput inp,
		F35EFM_AirdataState air,
		F35EFM_AeroTables tables,
		F35EFM_ActuatorState act,
		F35EFM_DamageState dmg,
		bool weightOnWheels,
		float totalMassKg,
		float dt
	)
	{
		if (inp.m_bTrimReset)
			ResetTrim();

		if (ComputeSchedulingAndMode(inp, air, tables, act, dmg, weightOnWheels, totalMassKg, dt))
			return;
		ComputePitchClaw(inp, air, weightOnWheels, dt);
		ComputeStovlUcl(inp, air, act, weightOnWheels, dt);
		ComputeRollClaw(inp, air, act, weightOnWheels, dt);
		ComputeYawClawAndOutputs(inp, air, act, weightOnWheels, dt);
	}

	protected bool ComputeSchedulingAndMode(
		F35EFM_PilotInput inp,
		F35EFM_AirdataState air,
		F35EFM_AeroTables tables,
		F35EFM_ActuatorState act,
		F35EFM_DamageState dmg,
		bool weightOnWheels,
		float totalMassKg,
		float dt
	)
	{
		float aDeg = air.m_fAlphaRad * F35EFM_Math.RAD2DEG;
		float bDeg = air.m_fBetaRad * F35EFM_Math.RAD2DEG;
		float casKt = air.m_fCAS * F35EFM_Math.MS_TO_KT;
		float q = air.m_fQbarPa;
		m_fScrADeg = aDeg;
		m_fScrBDeg = bDeg;
		m_fScrCasKt = casKt;
		m_fScrQ = q;

		// Auto-scheduled leading-edge flap from LUT
		float lefDeg = tables.m_LEFScheduleDeg.Sample(aDeg, air.m_fMach);
		m_fLefCmdRad = lefDeg * F35EFM_Math.DEG2RAD;

		// Wing-lift-protected STOVL nozzle scheduling (jet never drops out of the sky during conversion)
		float stovlReq = 0.0;
		if (inp.m_bStovlMode)
			stovlReq = F35EFM_Math.Clamp01(inp.m_fStovlNozzle);
		float weightN = F35EFM_Math.Max(totalMassKg * F35EFM_Math.GRAVITY, 60000.0);
		float wingLiftCap = q * F35EFM_AeroTables.S_REF * 0.92;
		float vertDeficit = F35EFM_Math.Clamp01(1.0 - F35EFM_Math.Clamp01(wingLiftCap / weightN));
		float reqSin = F35EFM_Math.Clamp(vertDeficit * 0.92 - air.m_vVelWorld[1] * 0.10, 0.0, 0.95);
		reqSin *= F35EFM_Math.SmoothStep(0.0, 0.14, vertDeficit);
		float nozMinSafeDeg = Math.Atan2(reqSin, Math.Sqrt(F35EFM_Math.Max(1.0 - reqSin * reqSin, 1.0e-6))) * F35EFM_Math.RAD2DEG;
		float nozMaxSpeedDeg = F35EFM_Math.Lerp(90.0, 0.0, F35EFM_Math.SmoothStep(135.0, 215.0, casKt));

		float brakeExtraDeg = 0.0;
		if (stovlReq > 0.95 && casKt < 50.0 && air.m_vRelVelBody[2] > 1.5)
			brakeExtraDeg = F35EFM_Math.Clamp((air.m_vRelVelBody[2] - 1.5) * 0.6, 0.0, 5.0);
		float pilotNozDeg = F35EFM_Math.Clamp(stovlReq * 90.0 + brakeExtraDeg, 0.0, 95.0);
		m_fScrPilotNozDeg = pilotNozDeg;

		if (weightOnWheels)
			m_fNozzleCmdDeg = F35EFM_Math.Min(pilotNozDeg, nozMaxSpeedDeg + brakeExtraDeg);
		else if (inp.m_bStovlMode)
			m_fNozzleCmdDeg = F35EFM_Math.Min(F35EFM_Math.Max(pilotNozDeg, nozMinSafeDeg), nozMaxSpeedDeg + brakeExtraDeg);
		else if (m_fStovlBlend01 > 0.05 && vertDeficit > 0.05)
			m_fNozzleCmdDeg = F35EFM_Math.Min(nozMinSafeDeg, nozMaxSpeedDeg);
		else
			m_fNozzleCmdDeg = 0.0;

		bool keepStovl = (inp.m_bStovlMode && (stovlReq > 0.05 || m_fNozzleCmdDeg > 2.5) && casKt < 215.0) || (!weightOnWheels && m_fStovlBlend01 > 0.05 && m_fNozzleCmdDeg > 2.5);
		float stovlTarget = 0.0;
		if (keepStovl)
			stovlTarget = 1.0;
		m_fStovlBlend01 = F35EFM_Math.SlewToward(m_fStovlBlend01, stovlTarget, 0.55, dt);

		m_fLiftFanDoorCmd01 = 0.0;
		if (m_fStovlBlend01 > 0.10 || act.m_fNozzleDeg > 5.0)
			m_fLiftFanDoorCmd01 = 1.0;

		float stovlCtrlW = F35EFM_Math.Clamp01(m_fStovlBlend01 * (1.0 - F35EFM_Math.SmoothStep(115.0, 175.0, casKt)));
		m_fScrStovlCtrlW = stovlCtrlW;

		// Degraded direct-law fallback if FCS damaged
		if (dmg.m_fFcsHealth < 0.35)
		{
			m_iClawMode = CLAW_DEGRADED_DIRECT;
			float d2r = F35EFM_Math.DEG2RAD;
			float tailBase = -inp.m_fPitch * 22.0 * d2r;
			float aileronBase = -inp.m_fRoll * 22.0 * d2r;
			m_fTailLCmdRad = tailBase - aileronBase * 0.45;
			m_fTailRCmdRad = tailBase + aileronBase * 0.45;
			m_fFlapLCmdRad = -aileronBase;
			m_fFlapRCmdRad = aileronBase;
			m_fRudLCmdRad = inp.m_fYaw * 24.0 * d2r;
			m_fRudRCmdRad = inp.m_fYaw * 24.0 * d2r;
			m_fStovlPitchCmd = inp.m_fPitch * m_fStovlBlend01;
			m_fRollPostCmd = inp.m_fRoll * m_fStovlBlend01;
			m_fYawVaneCmdRad = inp.m_fYaw * 0.25 * m_fStovlBlend01;
			return true;
		}

		// Mode selection
		bool approachMode = inp.m_bGearDown && casKt < 185.0;
		if (m_fStovlBlend01 > 0.25)
			m_iClawMode = CLAW_STOVL_UCL;
		else if (approachMode)
			m_iClawMode = CLAW_CTOL_APPROACH;
		else
			m_iClawMode = CLAW_CTOL_NORMAL;

		// Dynamic pressure & aeroelastic control-effectiveness gain scheduling
		float ctrlEff = tables.m_CtrlEffQ.Sample(q, air.m_fMach);
		float effQ = F35EFM_Math.Max(q * ctrlEff, 1800.0);
		float qGain = F35EFM_Math.Clamp(12000.0 / effQ, 0.14, 2.40);
		m_fScrQGain = qGain;

		// Current actuator feedback for anti-windup saturation detection
		float actTailSym = 0.5 * (act.m_fTaileronLRad + act.m_fTaileronRRad);
		float actFlapDiff = 0.5 * (act.m_fFlaperonRRad - act.m_fFlaperonLRad);
		float actRudSym = 0.5 * (act.m_fRudderLRad + act.m_fRudderRRad);
		m_fScrActTailSym = actTailSym;
		m_fScrActFlapDiff = actFlapDiff;
		m_fScrActRudSym = actRudSym;
		return false;
	}

	protected void ComputePitchClaw(
		F35EFM_PilotInput inp,
		F35EFM_AirdataState air,
		bool weightOnWheels,
		float dt
	)
	{
		float aDeg = m_fScrADeg;
		float casKt = m_fScrCasKt;
		float q = m_fScrQ;
		float qGain = m_fScrQGain;
		float stovlCtrlW = m_fScrStovlCtrlW;
		float actTailSym = m_fScrActTailSym;

		// ------------------------------------------------------------------
		// 1. PITCH CLAW (High-speed +7.0G <-> Low-speed AoA/q-rate ~50 deg)
		// ------------------------------------------------------------------
		float pFiltAlpha = F35EFM_Math.Clamp01(dt / (0.08 + dt));
		m_fPitchCmdFilt = m_fPitchCmdFilt + (F35EFM_Math.Clamp(inp.m_fPitch, -1.0, 1.0) - m_fPitchCmdFilt) * pFiltAlpha;
		float pCmd = m_fPitchCmdFilt;

		float speedBlend = F35EFM_Math.SmoothStep(155.0, 230.0, casKt);
		float gTarget = 1.0;
		if (pCmd >= 0.0)
			gTarget = 1.0 + pCmd * (G_LIMIT_POS - 1.0);
		else
			gTarget = 1.0 + pCmd * (1.0 - G_LIMIT_NEG);

		// Gravity-compensated 1G reference (body-normal component in pitched/banked flight)
		float cosBank = F35EFM_Math.Clamp(Math.Cos(air.m_fRollRad), 0.50, 1.0);
		float cosPitch = F35EFM_Math.Clamp(Math.Cos(air.m_fPitchRad), 0.50, 1.0);
		float gLevel = F35EFM_Math.Clamp(cosPitch / cosBank, 0.5, 2.0);
		float gRef = F35EFM_Math.Clamp(F35EFM_Math.Lerp(gLevel, gTarget, F35EFM_Math.Abs(pCmd)), G_LIMIT_NEG, G_LIMIT_POS);

		// Steady-turn pitch rate feedforward
		float qSteady = F35EFM_Math.GRAVITY * (gRef - cosPitch * cosBank) / F35EFM_Math.Max(air.m_fTAS, 45.0);
		float qExcess = air.m_fPitchRateQ - qSteady;

		// High-speed G-command inner loop (positive taileron = TE down = nose down)
		float gErr = (gRef - air.m_fNz) - 0.85 * qExcess;
		float uG = (-0.095 * gErr + 0.22 * qExcess) * qGain;

		// Low-speed AoA / pitch-rate command
		float uLow = 0.0;
		if (F35EFM_Math.Abs(pCmd) < 0.04)
		{
			float gErrLow = gRef - air.m_fNz;
			uLow = (-0.068 * gErrLow + 0.24 * air.m_fPitchRateQ) * qGain;
		}
		else if (pCmd > 0.0)
		{
			float aRefDeg = F35EFM_Math.Lerp(aDeg, AOA_LIMIT_DEG, pCmd);
			if (pCmd > 0.85)
				aRefDeg = AOA_LIMIT_DEG - 0.5;
			float aErrDeg = aRefDeg - aDeg;
			uLow = (-0.036 * aErrDeg + 0.68 * air.m_fPitchRateQ) * F35EFM_Math.Clamp(qGain, 0.35, 2.0);
		}
		else
		{
			float qCmdNeg = pCmd * 0.85;
			float qErrNeg = qCmdNeg - air.m_fPitchRateQ;
			uLow = (-0.34 * qErrNeg + 0.24 * air.m_fPitchRateQ) * F35EFM_Math.Clamp(qGain, 0.35, 2.0);
		}

		float uPitchDyn = F35EFM_Math.Lerp(uLow, uG, speedBlend);

		// Explicit tactical envelope protection walls (positive tail = nose down)
		float aoaExcess = F35EFM_Math.Max(aDeg - 47.5, 0.0);
		float uAoaProt = -0.44;
		if (aoaExcess > 0.0)
			uAoaProt = (aoaExcess * 0.065 + F35EFM_Math.Max(air.m_fPitchRateQ, 0.0) * 0.62) * F35EFM_Math.Clamp(qGain, 0.40, 2.10);

		float gExcess = F35EFM_Math.Max(air.m_fNz - 6.65, 0.0);
		float uGProt = -0.44;
		if (gExcess > 0.0)
			uGProt = (gExcess * 0.14 + F35EFM_Math.Max(qExcess, 0.0) * 0.22) * qGain;

		if (aoaExcess > 0.0 && uAoaProt > uPitchDyn)
			uPitchDyn = uAoaProt;
		if (gExcess > 0.0 && uGProt > uPitchDyn)
			uPitchDyn = uGProt;

		// Anti-windup PI pitch trim integrator
		float tailRaw = uPitchDyn + m_fPitchInt - inp.m_fPitchTrim * 0.14;
		float tailSymCmd = F35EFM_Math.Clamp(tailRaw, -0.44, 0.40);
		if (weightOnWheels || stovlCtrlW > 0.25 || q < 1200.0)
		{
			m_fPitchInt *= F35EFM_Math.Clamp01(1.0 - dt * 5.0);
		}
		else
		{
			float intErr = 0.0;
			if (F35EFM_Math.Abs(inp.m_fPitch) < 0.05)
				intErr = (gRef - air.m_fNz) * 0.55 - air.m_fPitchRateQ * 0.42;
			else if (speedBlend > 0.5 && gExcess < 0.1 && aoaExcess < 0.5)
				intErr = (gRef - air.m_fNz) * 0.18;

			float intDelta = -intErr * 0.065;
			bool pushingSat = (tailRaw > 0.40 && intDelta > 0.0) || (tailRaw < -0.44 && intDelta < 0.0);
			bool rateLag = F35EFM_Math.Abs(tailSymCmd - actTailSym) > 0.08;
			if (!pushingSat && !rateLag)
				m_fPitchInt += intDelta * dt;
			// Back-calculation anti-windup tracking
			m_fPitchInt += (tailSymCmd - tailRaw) * 2.0 * dt;
			m_fPitchInt = F35EFM_Math.Clamp(m_fPitchInt, -0.36, 0.36);
		}

		tailRaw = uPitchDyn + m_fPitchInt - inp.m_fPitchTrim * 0.14;
		tailSymCmd = F35EFM_Math.Clamp(tailRaw, -0.44, 0.40);
		m_fScrTailSymCmd = tailSymCmd;
	}

	protected void ComputeStovlUcl(
		F35EFM_PilotInput inp,
		F35EFM_AirdataState air,
		F35EFM_ActuatorState act,
		bool weightOnWheels,
		float dt
	)
	{
		float casKt = m_fScrCasKt;
		float qGain = m_fScrQGain;
		float stovlCtrlW = m_fScrStovlCtrlW;
		float pilotNozDeg = m_fScrPilotNozDeg;
		float tailSymCmd = m_fScrTailSymCmd;

		// ------------------------------------------------------------------
		// STOVL UCL demands (computed before roll/yaw so all effectors push the same way)
		// ------------------------------------------------------------------
		m_fStovlPitchCmd = 0.0;
		m_fRollPostCmd = 0.0;
		m_fYawVaneCmdRad = 0.0;
		m_fLiftFanVaneCmdRad = 0.0;
		float stovlRollAero = 0.0;
		float uYawStovl = 0.0;

		if (m_fStovlBlend01 > 0.01)
		{
			float pitchBaseDeg = F35EFM_Math.Lerp(0.5, 7.5, F35EFM_Math.SmoothStep(30.0, 110.0, casKt));
			pitchBaseDeg = F35EFM_Math.Lerp(pitchBaseDeg, 3.5, F35EFM_Math.SmoothStep(135.0, 185.0, casKt));
			float pitchTarget = pitchBaseDeg * F35EFM_Math.DEG2RAD + inp.m_fPitch * 0.28;
			float pitchAttErr = pitchTarget - air.m_fPitchRad;
			float pitchStovlRaw = pitchAttErr * 3.0 - air.m_fPitchRateQ * 2.5 + m_fStovlPitchInt;
			float pitchStovlClamped = F35EFM_Math.Clamp(pitchStovlRaw, -1.0, 1.0);
			if (weightOnWheels)
			{
				m_fStovlPitchInt *= F35EFM_Math.Clamp01(1.0 - dt * 5.0);
			}
			else
			{
				if (pitchStovlRaw == pitchStovlClamped)
					m_fStovlPitchInt += pitchAttErr * 0.55 * dt;
				m_fStovlPitchInt += (pitchStovlClamped - pitchStovlRaw) * 2.0 * dt;
				m_fStovlPitchInt = F35EFM_Math.Clamp(m_fStovlPitchInt, -0.65, 0.65);
			}
			m_fStovlPitchCmd = pitchStovlClamped * m_fStovlBlend01;

			float stovlTailCmd = F35EFM_Math.Clamp(-pitchStovlClamped * 0.36 * F35EFM_Math.Clamp(qGain, 0.35, 1.8), -0.44, 0.40);
			tailSymCmd = F35EFM_Math.Lerp(tailSymCmd, stovlTailCmd, stovlCtrlW);
			if (stovlCtrlW > 0.25 && !weightOnWheels)
				m_fPitchInt += (F35EFM_Math.Clamp(stovlTailCmd, -0.32, 0.32) - m_fPitchInt) * F35EFM_Math.Clamp01(dt * 3.0);

			// Lift Fan louver vane (VAVBN) longitudinal vectoring for smooth accel/decel conversion
			float vaneCmd = F35EFM_Math.Clamp(-air.m_vRelVelBody[2] * 0.035, -0.14, 0.14);
			if (!weightOnWheels && pilotNozDeg < act.m_fNozzleDeg - 3.0)
				vaneCmd = 0.314 * F35EFM_Math.Clamp01((act.m_fNozzleDeg - pilotNozDeg) / 40.0);
			else if (!weightOnWheels && pilotNozDeg > act.m_fNozzleDeg + 3.0 && air.m_vRelVelBody[2] > 2.0)
				vaneCmd = -0.21;
			m_fLiftFanVaneCmdRad = vaneCmd;

			// Hover roll stabilization via wing roll posts + matching aero roll
			float rollTarget = inp.m_fRoll * 0.45;
			float rollAttErr = rollTarget - air.m_fRollRad;
			float rollStovlRaw = rollAttErr * 2.6 - air.m_fRollRateP * 1.9 + m_fStovlRollInt;
			float rollStovlClamped = F35EFM_Math.Clamp(rollStovlRaw, -1.0, 1.0);
			if (weightOnWheels)
			{
				m_fStovlRollInt *= F35EFM_Math.Clamp01(1.0 - dt * 5.0);
			}
			else
			{
				if (rollStovlRaw == rollStovlClamped)
					m_fStovlRollInt += rollAttErr * 0.45 * dt;
				m_fStovlRollInt += (rollStovlClamped - rollStovlRaw) * 2.0 * dt;
				m_fStovlRollInt = F35EFM_Math.Clamp(m_fStovlRollInt, -0.50, 0.50);
			}
			m_fRollPostCmd = rollStovlClamped * m_fStovlBlend01;
			stovlRollAero = F35EFM_Math.Clamp(-rollStovlClamped * 0.35, -0.42, 0.42);

			uYawStovl = F35EFM_Math.Clamp((inp.m_fYaw * 0.85 - air.m_fYawRateR) * 0.55 - air.m_fBetaRad * 0.65 * F35EFM_Math.SmoothStep(20.0, 70.0, casKt), -0.32, 0.32);
			m_fYawVaneCmdRad = uYawStovl * m_fStovlBlend01;
		}
		else
		{
			m_fStovlPitchInt *= F35EFM_Math.Clamp01(1.0 - dt * 4.0);
			m_fStovlRollInt *= F35EFM_Math.Clamp01(1.0 - dt * 4.0);
		}
		m_fScrTailSymCmd = tailSymCmd;
		m_fScrStovlRollAero = stovlRollAero;
		m_fScrUYawStovl = uYawStovl;
	}

	protected void ComputeRollClaw(
		F35EFM_PilotInput inp,
		F35EFM_AirdataState air,
		F35EFM_ActuatorState act,
		bool weightOnWheels,
		float dt
	)
	{
		float aDeg = m_fScrADeg;
		float casKt = m_fScrCasKt;
		float q = m_fScrQ;
		float qGain = m_fScrQGain;
		float stovlCtrlW = m_fScrStovlCtrlW;
		float stovlRollAero = m_fScrStovlRollAero;
		float actFlapDiff = m_fScrActFlapDiff;

		// ------------------------------------------------------------------
		// 2. ROLL CLAW (Stability-axis roll-rate command + anti-windup PI)
		// ------------------------------------------------------------------
		float pStab = air.m_fRollRateP * Math.Cos(air.m_fAlphaRad) + air.m_fYawRateR * Math.Sin(air.m_fAlphaRad);
		float pRollCmd = inp.m_fRoll * MAX_STAB_ROLL_RATE * F35EFM_Math.Lerp(1.0, 0.45, F35EFM_Math.SmoothStep(18.0, 42.0, F35EFM_Math.Abs(aDeg)));
		float pErr = pRollCmd - pStab;

		// Positive rollCmd (right TE down - left TE up) produces LEFT roll (-L)
		float rollDyn = -(0.32 * pErr) * F35EFM_Math.Clamp(qGain, 0.24, 1.75);
		float rollRaw = rollDyn + m_fRollInt;
		float rollCmd = F35EFM_Math.Clamp(rollRaw, -0.42, 0.42);

		if (weightOnWheels || m_fStovlBlend01 > 0.45 || q < 1500.0)
		{
			m_fRollInt *= F35EFM_Math.Clamp01(1.0 - dt * 5.0);
		}
		else
		{
			float rollIntDelta = -pErr * 0.22;
			if (F35EFM_Math.Abs(inp.m_fRoll) < 0.05)
				rollIntDelta += air.m_fRollRad * 0.12;
			bool rollSat = (rollRaw > 0.42 && rollIntDelta > 0.0) || (rollRaw < -0.42 && rollIntDelta < 0.0);
			bool flapLag = F35EFM_Math.Abs(rollCmd * 0.90 - actFlapDiff) > 0.12;
			if (!rollSat && !flapLag)
				m_fRollInt += rollIntDelta * dt;
			m_fRollInt += (rollCmd - rollRaw) * 2.0 * dt;
			m_fRollInt = F35EFM_Math.Clamp(m_fRollInt, -0.28, 0.28);
		}
		rollRaw = rollDyn + m_fRollInt;
		rollCmd = F35EFM_Math.Clamp(rollRaw, -0.42, 0.42);
		rollCmd = F35EFM_Math.Lerp(rollCmd, stovlRollAero, stovlCtrlW);

		// Control allocation across flaperons & differential tailerons (shifts to tail at high Mach)
		float machAlloc = F35EFM_Math.SmoothStep(0.85, 1.35, air.m_fMach);
		float tailDiffMix = F35EFM_Math.Lerp(0.50, 0.72, machAlloc);
		float flapDiffMix = F35EFM_Math.Lerp(0.90, 0.55, machAlloc);
		float tailDiffCmd = rollCmd * tailDiffMix;
		float flapDiffCmd = rollCmd * flapDiffMix;

		// High-lift flap droop when gear down and slow
		float flapDroop = 0.0;
		if (inp.m_bGearDown && casKt < 210.0)
			flapDroop = F35EFM_Math.Lerp(18.0, 4.0, F35EFM_Math.Clamp01((casKt - 125.0) / 85.0)) * F35EFM_Math.DEG2RAD;
		if ((m_fStovlBlend01 > 0.10 || act.m_fLiftFanDoor01 > 0.25) && casKt < 210.0)
		{
			float stovlDroop = F35EFM_Math.Lerp(18.0, 0.0, F35EFM_Math.SmoothStep(130.0, 210.0, casKt)) * F35EFM_Math.DEG2RAD;
			flapDroop = F35EFM_Math.Max(flapDroop, stovlDroop);
		}
		m_fScrPStab = pStab;
		m_fScrTailDiffCmd = tailDiffCmd;
		m_fScrFlapDiffCmd = flapDiffCmd;
		m_fScrFlapDroop = flapDroop;
	}

	protected void ComputeYawClawAndOutputs(
		F35EFM_PilotInput inp,
		F35EFM_AirdataState air,
		F35EFM_ActuatorState act,
		bool weightOnWheels,
		float dt
	)
	{
		float bDeg = m_fScrBDeg;
		float q = m_fScrQ;
		float qGain = m_fScrQGain;
		float stovlCtrlW = m_fScrStovlCtrlW;
		float pStab = m_fScrPStab;
		float uYawStovl = m_fScrUYawStovl;
		float actRudSym = m_fScrActRudSym;

		// ------------------------------------------------------------------
		// 3. YAW CLAW (Turn coordination, filtered beta-dot & sideslip PI)
		// ------------------------------------------------------------------
		float rawBetaDot = F35EFM_Math.Clamp((air.m_fBetaRad - m_fPrevBetaRad) / F35EFM_Math.Max(dt, 1.0e-4), -4.0, 4.0);
		m_fPrevBetaRad = air.m_fBetaRad;
		float bdAlpha = F35EFM_Math.Clamp01(dt / (0.02 + dt));
		m_fBetaDotFilt = m_fBetaDotFilt + (rawBetaDot - m_fBetaDotFilt) * bdAlpha;

		// Stability-axis kinematic yaw rate required during high-AoA roll
		float rCoord = F35EFM_Math.Clamp(pStab * Math.Sin(air.m_fAlphaRad), -1.5, 1.5);
		float rErr = rCoord - air.m_fYawRateR;
		float rudDyn = (inp.m_fYaw * 0.48 + 0.028 * bDeg + 0.24 * m_fBetaDotFilt + 0.50 * rErr) * F35EFM_Math.Clamp(qGain, 0.22, 1.55);
		float rudRaw = rudDyn + m_fYawInt;
		float rudCmd = F35EFM_Math.Clamp(rudRaw, -0.50, 0.50);

		if (weightOnWheels || m_fStovlBlend01 > 0.45 || q < 1500.0)
		{
			m_fYawInt *= F35EFM_Math.Clamp01(1.0 - dt * 5.0);
		}
		else
		{
			float yawIntDelta = 0.0;
			if (F35EFM_Math.Abs(inp.m_fYaw) < 0.05)
				yawIntDelta = 0.045 * bDeg;
			bool rudSat = (rudRaw > 0.50 && yawIntDelta > 0.0) || (rudRaw < -0.50 && yawIntDelta < 0.0);
			bool rudLag = F35EFM_Math.Abs(rudCmd - actRudSym) > 0.12;
			if (!rudSat && !rudLag)
				m_fYawInt += yawIntDelta * dt;
			m_fYawInt += (rudCmd - rudRaw) * 2.0 * dt;
			m_fYawInt = F35EFM_Math.Clamp(m_fYawInt, -0.32, 0.32);
		}
		rudRaw = rudDyn + m_fYawInt;
		rudCmd = F35EFM_Math.Clamp(rudRaw, -0.50, 0.50);

		rudCmd = F35EFM_Math.Lerp(rudCmd, F35EFM_Math.Clamp(uYawStovl * 1.2, -0.50, 0.50), stovlCtrlW);

		float tailDiffCmd = m_fScrTailDiffCmd;
		float flapDiffCmd = m_fScrFlapDiffCmd;
		float flapDroop = m_fScrFlapDroop;

		// Blend aero surfaces out only partially while hover propulsion dominates
		if (m_fStovlBlend01 > 0.01)
		{
			float aeroScale = 1.0 - 0.35 * m_fStovlBlend01 * (1.0 - stovlCtrlW);
			tailDiffCmd *= aeroScale;
			flapDiffCmd *= aeroScale;
		}

		// Final per-surface commands
		m_fTailLCmdRad = m_fScrTailSymCmd - tailDiffCmd;
		m_fTailRCmdRad = m_fScrTailSymCmd + tailDiffCmd;
		m_fFlapLCmdRad = flapDroop - flapDiffCmd;
		m_fFlapRCmdRad = flapDroop + flapDiffCmd;
		m_fRudLCmdRad = rudCmd;
		m_fRudRCmdRad = rudCmd;
	}
}
