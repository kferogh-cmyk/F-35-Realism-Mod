//! Clean-room F-35B EFM Layer 4: Fly-By-Wire (FBW) Control Laws (CLAWs).
//! - CTOL Pitch: High-speed G-command (+7.0g / -3.0g) blending into low-speed AoA/pitch-rate
//!   command, automatic 1G trim integrator, bare-RSS pitch damping, tactical 50 deg AoA limiter.
//! - CTOL Roll: Stability-axis roll-rate command with differential taileron + flaperon mixing
//!   and high-AoA adverse-yaw suppression.
//! - CTOL Yaw: Turn coordination, sideslip suppression, beta-dot damping.
//! - STOVL UCL: Smooth 0..250 kt blend balancing Lift Fan + 3BSM pitch moment, wing roll posts,
//!   and yaw vane heading control.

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

	protected float m_fPitchTrimInt;
	protected float m_fRollTrimInt;
	protected float m_fYawTrimInt;
	protected float m_fPrevBetaRad;

	// Outputs
	int m_iClawMode;
	float m_fStovlBlend01;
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
		m_fPitchTrimInt = 0.0;
		m_fRollTrimInt = 0.0;
		m_fYawTrimInt = 0.0;
		m_fPrevBetaRad = 0.0;
		m_iClawMode = CLAW_CTOL_NORMAL;
		m_fStovlBlend01 = 0.0;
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
		m_fPitchTrimInt = 0.0;
		m_fRollTrimInt = 0.0;
		m_fYawTrimInt = 0.0;
	}

	void Step(
		F35EFM_PilotInput inp,
		F35EFM_AirdataState air,
		F35EFM_AeroTables tables,
		F35EFM_DamageState dmg,
		bool weightOnWheels,
		float dt
	)
	{
		if (inp.m_bTrimReset)
			ResetTrim();

		float aDeg = air.m_fAlphaRad * F35EFM_Math.RAD2DEG;
		float bDeg = air.m_fBetaRad * F35EFM_Math.RAD2DEG;
		float casKt = air.m_fCAS * F35EFM_Math.MS_TO_KT;
		float q = air.m_fQbarPa;

		// Auto-scheduled leading-edge flap from LUT
		float lefDeg = tables.m_LEFScheduleDeg.Sample(aDeg, air.m_fMach);
		m_fLefCmdRad = lefDeg * F35EFM_Math.DEG2RAD;

		// Determine STOVL blend (0 = CTOL, 1 = full hover)
		float stovlReq = 0.0;
		if (inp.m_bStovlMode)
			stovlReq = F35EFM_Math.Clamp01(inp.m_fStovlNozzle);
		float speedFade = 1.0 - F35EFM_Math.SmoothStep(160.0, 250.0, casKt);
		float stovlTarget = stovlReq * speedFade;
		m_fStovlBlend01 = F35EFM_Math.SlewToward(m_fStovlBlend01, stovlTarget, 0.35, dt);

		m_fLiftFanDoorCmd01 = 0.0;
		if (m_fStovlBlend01 > 0.05)
			m_fLiftFanDoorCmd01 = 1.0;
		m_fNozzleCmdDeg = m_fStovlBlend01 * 90.0;
		if (inp.m_bStovlMode && inp.m_fStovlNozzle > 0.92 && casKt < 20.0)
			m_fNozzleCmdDeg = 95.0; // Slight forward braking angle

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
			m_fRollPostCmd = inp.m_fRoll * m_fStovlBlend01;
			m_fYawVaneCmdRad = inp.m_fYaw * 0.25 * m_fStovlBlend01;
			return;
		}

		// Mode selection
		bool approachMode = inp.m_bGearDown && casKt < 185.0;
		if (m_fStovlBlend01 > 0.25)
			m_iClawMode = CLAW_STOVL_UCL;
		else if (approachMode)
			m_iClawMode = CLAW_CTOL_APPROACH;
		else
			m_iClawMode = CLAW_CTOL_NORMAL;

		// Dynamic pressure gain scheduling (inversely scales authority with qbar)
		float qGain = F35EFM_Math.Clamp(10500.0 / F35EFM_Math.Max(q, 2200.0), 0.22, 1.85);

		// ------------------------------------------------------------------
		// 1. PITCH CLAW (G-command high speed <-> AoA/q-command low speed)
		// ------------------------------------------------------------------
		float speedBlend = F35EFM_Math.SmoothStep(145.0, 215.0, casKt);
		float gTarget = 1.0;
		if (inp.m_fPitch >= 0.0)
			gTarget = 1.0 + inp.m_fPitch * (G_LIMIT_POS - 1.0);
		else
			gTarget = 1.0 + inp.m_fPitch * (1.0 - G_LIMIT_NEG);

		// Gravity-compensated 1G trim reference in banked flight (capped for comfort)
		float cosBank = F35EFM_Math.Clamp(Math.Cos(air.m_fRollRad), 0.50, 1.0);
		float gRef = F35EFM_Math.Lerp(1.0 / cosBank, gTarget, F35EFM_Math.Abs(inp.m_fPitch));

		// Soft tactical AoA limiter approaching 50 deg
		float aoaLimitErr = F35EFM_Math.Max(aDeg - (AOA_LIMIT_DEG - 4.0), 0.0);
		float aoaProt = -aoaLimitErr * 0.075;

		float nzErr = gRef - air.m_fNz;
		// Low-speed pitch-rate command
		float qCmd = inp.m_fPitch * 0.95;
		float qErr = qCmd - air.m_fPitchRateQ;

		// Active pitch damping (stabilizes bare relaxed-static-stability airframe)
		float qDamp = air.m_fPitchRateQ * 0.52;
		float alphaStab = 0.0;

		// Auto 1G trim integrator (only active airborne & hands near neutral)
		if (!weightOnWheels && m_fStovlBlend01 < 0.35 && q > 1800.0)
		{
			float trimErr = 0.0;
			if (F35EFM_Math.Abs(inp.m_fPitch) < 0.06)
				trimErr = nzErr * 0.45 - air.m_fPitchRateQ * 0.35;
			m_fPitchTrimInt = F35EFM_Math.Clamp(m_fPitchTrimInt + trimErr * 0.032 * dt, -0.32, 0.32);
		}

		// Positive taileron = TE down = nose down -> negative pitch moment
		// When nz < 1 (nzErr > 0), we want nose UP -> NEGATIVE tailSymCmd (TE up)
		// When q > 0 (pitching up), we want nose DOWN -> POSITIVE tailSymCmd (TE down)
		float pitchCtrlG = (-0.065 * nzErr + qDamp + alphaStab - aoaProt) * qGain;
		float pitchCtrlQ = (-0.42 * qErr + qDamp - aoaProt) * F35EFM_Math.Clamp(qGain, 0.4, 1.6);
		float tailSymCmd = F35EFM_Math.Lerp(pitchCtrlQ, pitchCtrlG, speedBlend) + m_fPitchTrimInt - inp.m_fPitchTrim * 0.14;
		tailSymCmd = F35EFM_Math.Clamp(tailSymCmd, -0.44, 0.40);

		// ------------------------------------------------------------------
		// 2. ROLL CLAW (Stability-axis roll rate command)
		// ------------------------------------------------------------------
		float pCmd = inp.m_fRoll * MAX_STAB_ROLL_RATE * F35EFM_Math.Lerp(1.0, 0.45, F35EFM_Math.SmoothStep(18.0, 42.0, F35EFM_Math.Abs(aDeg)));
		float pErr = pCmd - air.m_fRollRateP;
		// Compensate asymmetric fuel/store roll moment gently when stick is centered
		if (!weightOnWheels && m_fStovlBlend01 < 0.35 && F35EFM_Math.Abs(inp.m_fRoll) < 0.05 && q > 2500.0)
		{
			m_fRollTrimInt = F35EFM_Math.Clamp(m_fRollTrimInt - air.m_fRollRateP * 0.25 * dt, -0.22, 0.22);
		}
		// Positive aileronDiff (right TE down - left TE up) produces LEFT roll (-L)
		float rollCmd = -(0.28 * pErr) * F35EFM_Math.Clamp(qGain, 0.28, 1.55) + m_fRollTrimInt;
		rollCmd = F35EFM_Math.Clamp(rollCmd, -0.42, 0.42);

		// Mix differential taileron with flaperons
		float tailDiffCmd = rollCmd * 0.55;
		float flapDiffCmd = rollCmd * 0.90;

		// High-lift flap droop when gear down and slow
		float flapDroop = 0.0;
		if (inp.m_bGearDown && casKt < 210.0)
			flapDroop = F35EFM_Math.Lerp(18.0, 4.0, F35EFM_Math.Clamp01((casKt - 125.0) / 85.0)) * F35EFM_Math.DEG2RAD;

		// ------------------------------------------------------------------
		// 3. YAW CLAW (Turn coordination, stability-axis roll coupling & beta-dot)
		// ------------------------------------------------------------------
		float betaDot = F35EFM_Math.Clamp((air.m_fBetaRad - m_fPrevBetaRad) / F35EFM_Math.Max(dt, 1.0e-4), -4.0, 4.0);
		m_fPrevBetaRad = air.m_fBetaRad;

		// Stability-axis kinematic yaw rate required during high-AoA roll: r_coord = p * tan(alpha)
		float rCoord = air.m_fRollRateP * Math.Sin(air.m_fAlphaRad);
		float rErr = rCoord - air.m_fYawRateR;
		float rudCmd = (inp.m_fYaw * 0.48 + 0.018 * bDeg + 0.16 * betaDot + 0.55 * rErr) * F35EFM_Math.Clamp(qGain, 0.30, 1.35);
		rudCmd = F35EFM_Math.Clamp(rudCmd, -0.50, 0.50);

		// ------------------------------------------------------------------
		// 4. STOVL Unified Control Law (UCL) blending
		// ------------------------------------------------------------------
		float stovlB = m_fStovlBlend01;
		m_fRollPostCmd = 0.0;
		m_fYawVaneCmdRad = 0.0;
		m_fLiftFanVaneCmdRad = 0.0;

		if (stovlB > 0.01)
		{
			// Hover pitch attitude & rate stabilization via Lift Fan / 3BSM balance
			float pitchErr = (inp.m_fPitch * 0.22 - air.m_fPitchRad) * 1.4 - air.m_fPitchRateQ * 1.8;
			m_fLiftFanVaneCmdRad = F35EFM_Math.Clamp(pitchErr * 0.25, -0.28, 0.28);

			// Hover roll stabilization via wing roll posts
			float rollHover = (inp.m_fRoll * 0.45 - air.m_fRollRad) * 1.65 - air.m_fRollRateP * 1.35;
			m_fRollPostCmd = F35EFM_Math.Clamp(rollHover, -1.0, 1.0);

			// Hover yaw heading damping via 3BSM yaw vane
			m_fYawVaneCmdRad = F35EFM_Math.Clamp((inp.m_fYaw * 0.85 - air.m_fYawRateR) * 0.55, -0.32, 0.32);

			// Blend aero surfaces out smoothly at very low airspeed
			tailSymCmd *= F35EFM_Math.Lerp(1.0, 0.35, stovlB);
			rollCmd *= F35EFM_Math.Lerp(1.0, 0.25, stovlB);
		}

		// Final per-surface commands
		m_fTailLCmdRad = tailSymCmd - tailDiffCmd;
		m_fTailRCmdRad = tailSymCmd + tailDiffCmd;
		m_fFlapLCmdRad = flapDroop - flapDiffCmd;
		m_fFlapRCmdRad = flapDroop + flapDiffCmd;
		m_fRudLCmdRad = rudCmd;
		m_fRudRCmdRad = rudCmd;
	}
}
