//------------------------------------------------------------------------------------------------
//! F-35B Lightning II Integrated Flight & Propulsion Control (IFPC) / NDI CLAW Engine.
//!
//! Modes:
//!  - CLAW_GND   (0): Ground roll, direct rotation pitch schedule, 13.5 deg tailstrike limiter, NWS
//!  - CLAW_UA    (1): Up & Away NDI (q-command -> Nz-command blend, stability-axis roll, carefree
//!                    50 deg AoA & dynamic +7.0g/-3.0g limiters, unrestricted 360 deg rolls/loops)
//!  - CLAW_PA    (2): Power Approach (gear down < 220 KCAS), weight-adaptive 10.5..13.0 deg On-Speed AoA
//!  - CLAW_STOVL (3): Semi-jetborne conversion + jetborne TRC hover + exact 3-post propulsion allocator
//!  - CLAW_PRO   (4): Direct/degraded law (no AoA/G limiters -> full post-stall/spin departures)
//------------------------------------------------------------------------------------------------
class F35R_FlightControlSystem
{
	static const float GRAVITY = 9.81;
	static const float MAX_STAB_RAD = 0.523599;   // 30 deg
	static const float MAX_FLAP_UP_RAD = 0.436332; // 25 deg up
	static const float MAX_FLAP_DN_RAD = 0.523599; // 30 deg down
	static const float MAX_LEF_RAD = 0.471239;     // 27 deg droop
	static const float MAX_RUD_RAD = 0.523599;     // 30 deg
	static const float MAX_TOEIN_RAD = 0.418879;   // 24 deg airbrake toe-in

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
	protected static float WrapAnglePi(float a)
	{
		while (a > Math.PI)
			a = a - Math.PI2;
		while (a < -Math.PI)
			a = a + Math.PI2;
		return a;
	}

	//------------------------------------------------------------------------------------------------
	//! Entry point: classifies CLAW mode, computes rate commands & 3-post STOVL allocation,
	//! runs NDI surface mixer, and slews hydraulic actuators.
	static void StepControlLaws(IEntity owner, F35R_PhysicsState st, F35R_FlightModelComponent fm, vector apTarget, float gcasTimeS, bool gcasAllowed, float dt)
	{
		st.m_bGLimiting = false;
		st.m_bAoALimiting = false;
		st.m_fActiveGLimit = fm.ComputeActiveGLimit(st.m_fGrossMassKg);
		st.m_fOnSpeedAoADeg = fm.ComputeOnSpeedAoADeg(st.m_fGrossMassKg);

		// Mode selection with bumpless transition reset
		float casKts = F35R_Atmosphere.MsToKts(st.m_fCasMs);
		int mode = F35R_PhysicsState.CLAW_UA;
		if (st.m_bWeightOnWheels && st.m_fStovlBlend < 0.35)
			mode = F35R_PhysicsState.CLAW_GND;
		else if (st.m_fStovlBlend >= 0.35)
			mode = F35R_PhysicsState.CLAW_STOVL;
		else if (st.m_bProMode)
			mode = F35R_PhysicsState.CLAW_PRO;
		else if (st.m_fGearAnim < 0.5 && casKts < 220.0)
			mode = F35R_PhysicsState.CLAW_PA;

		if (mode != st.m_iPrevClawMode)
		{
			if ((st.m_iPrevClawMode == F35R_PhysicsState.CLAW_PA && mode == F35R_PhysicsState.CLAW_UA) ||
				(st.m_iPrevClawMode == F35R_PhysicsState.CLAW_UA && mode == F35R_PhysicsState.CLAW_PA))
			{
				st.m_bHoldPitchValid = false;
				st.m_fPitchInt = 0.0;
			}
			if (mode != F35R_PhysicsState.CLAW_STOVL)
			{
				st.m_bHoverHoldAltActive = false;
				st.m_bHoverHoldHdgActive = false;
			}
			st.m_iPrevClawMode = mode;
		}
		st.m_iClawMode = mode;

		// Auto-GCAS inhibit decay
		if (st.m_fGcasInhibitS > 0.0)
			st.m_fGcasInhibitS = Math.Max(0.0, st.m_fGcasInhibitS - dt);

		// Autopilot disengage checks
		if (st.m_bAutopilot && (Math.AbsFloat(st.m_fInPitch) > 0.30 || Math.AbsFloat(st.m_fInRoll) > 0.30 || mode != F35R_PhysicsState.CLAW_UA || st.m_bGcasActive))
			st.m_bAutopilot = false;

		// Clear STOVL propulsion commands by default (STOVL mode populates them below)
		float nozCtol = 0.0;
		st.m_fThrustLiftFanCmdN = 0.0;
		st.m_fThrustRollPostLCmdN = 0.0;
		st.m_fThrustRollPostRCmdN = 0.0;
		st.m_f3BsmYawCmdDeg = 0.0;
		st.m_fVavbnPitchCmdDeg = 0.0;
		st.m_fHoverDemand01 = 0.0;

		if (mode == F35R_PhysicsState.CLAW_GND)
		{
			StepGroundLaw(st, fm, dt);
			st.m_f3BsmPitchCmdDeg = nozCtol;
			st.m_fThrust3BsmCmdN = st.m_fThrustCtolN;
		}
		else if (mode == F35R_PhysicsState.CLAW_PRO)
		{
			StepProDirectLaw(st, fm, dt);
			st.m_f3BsmPitchCmdDeg = nozCtol;
			st.m_fThrust3BsmCmdN = st.m_fThrustCtolN;
		}
		else if (mode == F35R_PhysicsState.CLAW_STOVL)
		{
			StepStovlIfpc(owner, st, fm, dt);
		}
		else
		{
			StepAirborneClaw(owner, st, fm, apTarget, gcasTimeS, gcasAllowed, mode == F35R_PhysicsState.CLAW_PA, dt);
			st.m_f3BsmPitchCmdDeg = nozCtol;
			st.m_fThrust3BsmCmdN = st.m_fThrustCtolN;
		}

		// Semi-jetborne transition-out lift support before exiting STOVL
		if (st.m_fStovlBlend > 0.01 && st.m_fStovlBlend < 0.35)
		{
			float blendedNoz = fm.ComputeNozzleAngleDeg(st.m_fStovlBlend);
			st.m_f3BsmPitchCmdDeg = Math.Max(st.m_f3BsmPitchCmdDeg, blendedNoz);
			float fanAuth = fm.ComputeLiftFanAuthority(st.m_fStovlBlend);
			float avail = st.m_fMaxHoverAvailN;
			float fanShare = Math.Clamp(avail * 0.48 * fanAuth * st.m_fHoverHealth, 0.0, F35R_PropulsionEngine.MAX_LIFT_FAN_SL);
			if (st.m_bEngineCmd && st.m_fRpmUnified > 0.35)
			{
				float fwdT = fm.ComputeThrustN(st.m_fRpmUnified, st.m_fAltM, st.m_fMach, st.m_fCasMs, st.m_fStovlBlend, st.m_fSlTempC, st.m_fSlPressPa);
				float liftT = Math.Min(fanShare, Math.Max(0.0, st.m_fGrossMassKg * GRAVITY * fanAuth));
				st.m_fThrustLiftFanCmdN = liftT;
				st.m_fThrust3BsmCmdN = Math.Max(fwdT, liftT * 0.65);
			}
		}

		StepAeroMixerAndActuators(st, fm, dt);
	}

	//------------------------------------------------------------------------------------------------
	//! CLAW_GND: smooth rotation schedule, WoW tailstrike pitch limiter, neutral crosswind roll trim.
	protected static void StepGroundLaw(F35R_PhysicsState st, F35R_FlightModelComponent fm, float dt)
	{
		st.m_bGcasActive = false;
		st.m_bHoldPitchValid = false;
		st.m_fPitchInt = 0.0;
		st.m_fRollInt = 0.0;
		st.m_fYawInt = 0.0;

		float rotPitchMax = 11.0 * Math.DEG2RAD;
		float pCmd = st.m_fInPitch * rotPitchMax;
		float pitchDeg = st.m_fPitchRad * Math.RAD2DEG;
		if (st.m_fSpeed > 25.0)
		{
			// WoW tailstrike limiter (13.5 deg max pitch attitude on main gear)
			if (pitchDeg > 11.5 && pCmd > 0.0)
				pCmd = Math.Min(pCmd, (13.5 - pitchDeg) * Math.DEG2RAD * 2.2);
			if (st.m_fInPitch <= 0.04 && pitchDeg > 1.0)
				pCmd = Math.Min(pCmd, -st.m_fPitchRad * 1.4);
		}
		else
		{
			pCmd = 0.0;
		}

		st.m_fPitchCmdRadS = pCmd;
		st.m_fRollCmdRadS = Math.Clamp(-st.m_fBankRad * 1.8, -0.5, 0.5);
		st.m_fYawCmdRadS = st.m_fInYaw * 0.45;
		st.m_fNcmd = st.m_fLoadFactorG;
	}

	//------------------------------------------------------------------------------------------------
	//! CLAW_PRO: direct/degraded control law (bypasses G/AoA limiters for departure & spin testing).
	protected static void StepProDirectLaw(F35R_PhysicsState st, F35R_FlightModelComponent fm, float dt)
	{
		st.m_bGcasActive = false;
		st.m_bHoldPitchValid = false;
		float qScale = Math.Max(0.35, SmoothStep01(1000.0, 11000.0, st.m_fQBar));
		st.m_fPitchCmdRadS = st.m_fInPitch * 1.35 * qScale;
		st.m_fRollCmdRadS = st.m_fInRoll * (fm.GetMaxRollRateDegS() * 1.25 * Math.DEG2RAD) * qScale;
		st.m_fYawCmdRadS = st.m_fInYaw * 0.85;
		st.m_fNcmd = st.m_fLoadFactorG;
	}

	//------------------------------------------------------------------------------------------------
	//! CLAW_UA & CLAW_PA: NDI pitch-rate/Nz blend, carefree AoA & G limiters, unrestricted 360 deg
	//! stability-axis roll, Dutch-roll suppression, autopilot, and 3D Auto-GCAS.
	protected static void StepAirborneClaw(IEntity owner, F35R_PhysicsState st, F35R_FlightModelComponent fm, vector apTarget, float gcasTimeS, bool gcasAllowed, bool isPa, float dt)
	{
		float vEff = Math.Max(st.m_fTasMs, 35.0);
		float qS = st.m_fQBar * Math.Max(fm.GetWingArea(), 10.0);
		float casKts = F35R_Atmosphere.MsToKts(st.m_fCasMs);
		float clAlpha = 3.15;
		float clMax = 1.6;
		F35R_AeroEngine.EvaluateEnvelope(st, fm, clAlpha, clMax);

		float nAvail = Math.Clamp(qS * clMax / Math.Max(st.m_fGrossMassKg * GRAVITY, 1.0), 1.2, st.m_fActiveGLimit);
		float negGLim = fm.GetNegGLimit();
		float aMaxRad = fm.GetMaxAoADeg() * Math.DEG2RAD;

		// 3D Energy-aware Auto-GCAS (only when enabled and not in Power Approach)
		bool gcasArmed = gcasAllowed && gcasTimeS > 0.0 && st.m_fGcasInhibitS <= 0.0 && !isPa;
		if (st.m_bGcasActive && st.m_fInPitch < -0.30)
		{
			st.m_bGcasActive = false;
			st.m_fGcasInhibitS = 3.0;
		}
		else if (gcasArmed && !st.m_bGcasActive && st.m_vVelWorld[1] < -4.0 && st.m_fInPitch < 0.50 && (st.m_fGearAnim > 0.5 || st.m_fGammaRad < -0.18 || st.m_fSpeed > 110.0))
		{
			float pullLoss = 0.0;
			if (st.m_fGammaRad < 0.0)
				pullLoss = (st.m_fSpeed * st.m_fSpeed / (GRAVITY * Math.Max(nAvail - 1.0, 0.35))) * (1.0 - Math.Cos(st.m_fGammaRad));

			float gcasH = pullLoss * 1.15 + 18.0 - st.m_vVelWorld[1] * (gcasTimeS + Math.AbsFloat(st.m_fBankRad) * 0.55);
			vector ahead = st.m_vPos + Vector(st.m_vVelWorld[0], 0.0, st.m_vVelWorld[2]) * (gcasTimeS * 1.8);
			float gAgl = Math.Min(st.m_fAglM, st.m_vPos[1] - Math.Max(owner.GetWorld().GetSurfaceY(ahead[0], ahead[2]), 0.0));
			if (gAgl < gcasH)
				st.m_bGcasActive = true;
		}
		if (st.m_bGcasActive && (st.m_vVelWorld[1] > 3.0 || st.m_fInPitch >= 0.50))
			st.m_bGcasActive = false;

		// Dynamic roll-rate authority (unrestricted 360 deg continuous rolls — NO bank clamp!)
		float iRollScale = Math.Clamp(st.m_fIxx / 37800.0, 0.80, 1.55);
		float dynRollMax = fm.ComputeMaxRollRateRad(st.m_fQBar, st.m_fAoARad, st.m_fMach, iRollScale);
		float pStabCmd = 0.0;

		if (st.m_bGcasActive)
		{
			// Shortest-way roll to wings level, then max-available pull
			pStabCmd = Math.Clamp(-WrapAnglePi(st.m_fBankRad) * 3.0, -2.8, 2.8);
		}
		else if (st.m_bAutopilot)
		{
			float hdgErr = WrapAnglePi(apTarget[1] * Math.DEG2RAD - st.m_fHeadingRad);
			float bankTarget = Math.Clamp(hdgErr * 1.5, -35.0 * Math.DEG2RAD, 35.0 * Math.DEG2RAD);
			pStabCmd = Math.Clamp((bankTarget - st.m_fBankRad) * 2.4, -dynRollMax * 0.5, dynRollMax * 0.5);
		}
		else
		{
			pStabCmd = st.m_fInRoll * dynRollMax;
		}

		// Stability-axis roll decomposition (cones cleanly around velocity vector at high AoA)
		float alphaSafe = Math.Clamp(st.m_fAoARad, -0.35, 0.87);
		float rollBodyCmd = pStabCmd * Math.Cos(alphaSafe);
		float yawCoordCmd = pStabCmd * Math.Sin(alphaSafe);

		// Longitudinal command: Power Approach On-Speed AoA vs Up & Away q -> Nz blend
		float qCmd = 0.0;
		if (st.m_bGcasActive)
		{
			float nGcas = 0.4;
			if (Math.AbsFloat(st.m_fBankRad) < 0.70)
				nGcas = nAvail;
			st.m_fNcmd = st.m_fNcmd + Math.Clamp(nGcas - st.m_fNcmd, -12.0 * dt, 12.0 * dt);
			qCmd = GRAVITY * (st.m_fNcmd - Math.Cos(st.m_fPitchRad) * Math.Cos(st.m_fBankRad)) / vEff;
		}
		else if (isPa && !st.m_bAutopilot)
		{
			float onSpeedRad = st.m_fOnSpeedAoADeg * Math.DEG2RAD;
			float aoaTarget = onSpeedRad + st.m_fInPitch * (11.5 * Math.DEG2RAD);
			if (st.m_fInPitch < 0.0)
				aoaTarget = onSpeedRad + st.m_fInPitch * (13.0 * Math.DEG2RAD);
			aoaTarget = Math.Clamp(aoaTarget, -2.0 * Math.DEG2RAD, 22.0 * Math.DEG2RAD);
			if (aoaTarget >= 21.5 * Math.DEG2RAD && st.m_fInPitch > 0.1)
				st.m_bAoALimiting = true;

			float aoaErr = aoaTarget - st.m_fAoARad;
			st.m_fPitchInt = Math.Clamp(st.m_fPitchInt + aoaErr * dt, -0.25, 0.25);
			qCmd = aoaErr * 2.2 + st.m_fPitchInt * 0.85;
			st.m_fNcmd = st.m_fLoadFactorG;
		}
		else
		{
			// Hands-off 1g trajectory hold (only damps gamma drift in upright mild attitudes;
			// in steep/inverted attitudes holds zero body rate so loops & inverted flight stay clean)
			float nzBlend = SmoothStep01(230.0, 275.0, casKts);
			float n1g = Math.Cos(st.m_fPitchRad) * Math.Cos(st.m_fBankRad);
			float nReq = n1g;

			if (st.m_bAutopilot)
			{
				float altErr = apTarget[0] - st.m_vPos[1];
				float gTgt = Math.Asin(Math.Clamp(altErr * 0.08 / vEff, -0.30, 0.30));
				float gErr = gTgt - st.m_fGammaRad;
				st.m_fPitchInt = Math.Clamp(st.m_fPitchInt + gErr * dt, -0.10, 0.10);
				nReq = Math.Clamp(n1g + (gErr * 2.2 + st.m_fPitchInt * 0.6) * vEff / GRAVITY, 0.25, nAvail);
				qCmd = GRAVITY * (nReq - n1g) / vEff;
			}
			else if (Math.AbsFloat(st.m_fInPitch) < 0.02)
			{
				// Trim to 1g upright flight path without forcing wings level or snapping steep pitches
				if (Math.AbsFloat(st.m_fBankRad) < 1.15 && Math.AbsFloat(st.m_fPitchRad) < 0.95)
				{
					if (!st.m_bHoldPitchValid)
					{
						st.m_bHoldPitchValid = true;
						st.m_fHoldPitchRad = st.m_fGammaRad;
						st.m_fPitchInt = 0.0;
					}
					float pathErr = st.m_fHoldPitchRad - st.m_fGammaRad;
					st.m_fPitchInt = Math.Clamp(st.m_fPitchInt + pathErr * dt, -0.06, 0.06);
					nReq = n1g + Math.Clamp((pathErr * 1.4 + st.m_fPitchInt * 0.4) * vEff / GRAVITY, -0.8, 0.8);
					qCmd = GRAVITY * (nReq - n1g) / vEff;
				}
				else
				{
					st.m_bHoldPitchValid = false;
					st.m_fPitchInt = 0.0;
					qCmd = 0.0;
				}
			}
			else
			{
				st.m_bHoldPitchValid = false;
				if (st.m_fInPitch > 0.0)
					nReq = n1g + st.m_fInPitch * (nAvail - n1g);
				else
					nReq = n1g + st.m_fInPitch * (n1g - negGLim);

				float qRatePath = st.m_fInPitch * 0.62;
				float qNzPath = GRAVITY * (nReq - n1g) / vEff + (nReq - st.m_fLoadFactorG) * 0.06;
				qCmd = qRatePath * (1.0 - nzBlend) + qNzPath * nzBlend;
			}

			// Enforce dynamic structural G-limit with smooth cushion so pulls lock cleanly at +7.0g
			nReq = Math.Clamp(nReq, negGLim, nAvail);
			if (nReq >= st.m_fActiveGLimit - 0.15 && st.m_fInPitch > 0.12)
				st.m_bGLimiting = true;
			st.m_fNcmd = st.m_fNcmd + Math.Clamp(nReq - st.m_fNcmd, -12.0 * dt, 12.0 * dt);

			if (st.m_fLoadFactorG > st.m_fActiveGLimit - 0.65 && qCmd > 0.0)
			{
				float gSoft = Math.Clamp((st.m_fActiveGLimit - st.m_fLoadFactorG) / 0.65, 0.0, 1.0);
				qCmd = qCmd * gSoft;
				st.m_bGLimiting = true;
			}
			else if (st.m_fLoadFactorG < negGLim + 0.5 && qCmd < 0.0)
			{
				float gSoftNeg = Math.Clamp((st.m_fLoadFactorG - negGLim) / 0.5, 0.0, 1.0);
				qCmd = qCmd * gSoftNeg;
			}

			// Carefree 50 deg AoA limiter (soft cushion + hard ceiling)
			float aoaDeg = st.m_fAoARad * Math.RAD2DEG;
			float aoaMaxDeg = fm.GetMaxAoADeg();
			if (aoaDeg > aoaMaxDeg - 4.0 && qCmd > 0.0)
			{
				float soft = Math.Clamp((aoaMaxDeg - aoaDeg) / 4.0, 0.0, 1.0);
				qCmd = qCmd * soft;
				if (st.m_fInPitch > 0.1)
					st.m_bAoALimiting = true;
			}
			if (aoaDeg > aoaMaxDeg && qCmd >= 0.0)
			{
				qCmd = -2.2 * (st.m_fAoARad - aMaxRad);
				st.m_bAoALimiting = true;
			}
			else if (aoaDeg < -16.0 && qCmd < 0.0)
			{
				qCmd = 1.8 * (-16.0 * Math.DEG2RAD - st.m_fAoARad);
			}
		}

		// Active directional sideslip & Dutch-roll damper + pedal beta command
		float betaCmd = st.m_fInYaw * 0.24;
		float yawRateCmd = yawCoordCmd + (betaCmd - st.m_fBetaRad) * 2.2 - st.m_fBetaDot * 0.45;
		if (st.m_fTasMs > 30.0 && Math.AbsFloat(st.m_fInYaw) < 0.05)
			yawRateCmd = yawRateCmd + GRAVITY * Math.Sin(st.m_fBankRad) * Math.Cos(st.m_fPitchRad) / st.m_fTasMs;

		st.m_fPitchCmdRadS = Math.Clamp(qCmd, -1.6, 1.6);
		st.m_fRollCmdRadS = Math.Clamp(rollBodyCmd, -5.0, 5.0);
		st.m_fYawCmdRadS = Math.Clamp(yawRateCmd, -1.4, 1.4);
	}

	//------------------------------------------------------------------------------------------------
	//! CLAW_STOVL: Semi-jetborne transition + Jetborne TRC velocity-command hover + exact 3-post
	//! Rolls-Royce LiftSystem propulsion control allocation (LiftFan, 3BSM, Roll Posts, VAVBN).
	protected static void StepStovlIfpc(IEntity owner, F35R_PhysicsState st, F35R_FlightModelComponent fm, float dt)
	{
		float b = st.m_fStovlBlend;
		float fanAuth = fm.ComputeLiftFanAuthority(b);
		float maxNozDeg = fm.GetNozzleMaxAngleDeg();
		float availTotal = Math.Max(st.m_fMaxHoverAvailN, 1.0);
		float gMass = st.m_fGrossMassKg;

		// Ground-referenced flat heading frame for TRC hover velocity commands
		vector flatFwd = Vector(st.m_vFwd[0], 0.0, st.m_vFwd[2]);
		float ffl = flatFwd.Length();
		if (ffl > 0.001)
			flatFwd = flatFwd * (1.0 / ffl);
		else
			flatFwd = Vector(0.0, 0.0, 1.0);
		vector flatRight = Vector(flatFwd[2], 0.0, -flatFwd[0]);
		if (vector.Dot(flatRight, st.m_vRight) < 0.0)
			flatRight = flatRight * -1.0;

		// Vertical climb / sink command (collective, AutoLand, altitude hold)
		float climbCmd = st.m_fInColl * 7.5;
		if (st.m_fInColl < 0.0)
			climbCmd = st.m_fInColl * 5.0;

		if (st.m_bAutoland && st.m_fInColl <= 0.0)
		{
			float hSpd = Math.Sqrt(st.m_vVelWorld[0] * st.m_vVelWorld[0] + st.m_vVelWorld[2] * st.m_vVelWorld[2]);
			if (hSpd > 12.0 && st.m_fAglM < 30.0)
				climbCmd = 0.0;
			else
				climbCmd = -Math.Clamp(st.m_fAglM * 0.25, 1.2, 8.0);
		}
		if (st.m_bUnflown)
			climbCmd = -6.0;

		if (Math.AbsFloat(st.m_fInColl) < 0.02 && !st.m_bAutoland && !st.m_bWeightOnWheels && b > 0.90 && !st.m_bUnflown)
		{
			if (!st.m_bHoverHoldAltActive && Math.AbsFloat(st.m_vVelWorld[1]) < 0.6)
			{
				st.m_bHoverHoldAltActive = true;
				st.m_fHoverHoldAltM = st.m_vPos[1];
			}
			if (st.m_bHoverHoldAltActive)
				climbCmd = Math.Clamp((st.m_fHoverHoldAltM - st.m_vPos[1]) * fm.GetHoverHoldGain(), -fm.GetHoverHoldMaxClimb(), fm.GetHoverHoldMaxClimb());
		}
		else
		{
			st.m_bHoverHoldAltActive = false;
		}
		if (st.m_fAglM < 4.0 && climbCmd < -2.2 && !st.m_bUnflown)
			climbCmd = -2.2;

		// Horizontal TRC velocity command in jetborne hover (blends out smoothly in semi-jetborne)
		float trcMask = SmoothStep01(0.45, 0.92, b) * (1.0 - SmoothStep01(28.0, 52.0, F35R_Atmosphere.MsToKts(st.m_fCasMs)));
		float vFwdCmd = -st.m_fInPitch * 18.0;
		float vLatCmd = st.m_fInRoll * 10.0;
		float vFwdNow = vector.Dot(st.m_vVelWorld, flatFwd);
		float vLatNow = vector.Dot(st.m_vVelWorld, flatRight);

		float tau = fm.GetHoverResponseTau();
		float axFwd = Math.Clamp((vFwdCmd - vFwdNow) / tau, -4.5, 4.5) * trcMask;
		float ayLat = Math.Clamp((vLatCmd - vLatNow) / tau, -4.2, 4.2) * trcMask;
		float azUp = Math.Clamp((climbCmd - st.m_vVelWorld[1]) / tau, -fm.GetHoverVertAccelDown(), fm.GetHoverVertAccelUp());

		// Vertical thrust requirement (compensates weight minus aerodynamic wing lift in SRVL!)
		float aeroLiftY = st.m_vAeroForceBody[1] * Math.Cos(st.m_fBankRad);
		float fVertReq = Math.Clamp(gMass * (GRAVITY + azUp) - aeroLiftY, 0.0, availTotal);
		if (st.m_bWeightOnWheels && st.m_fInColl <= 0.04 && !st.m_bAutoland)
			fVertReq = 0.0;

		// Attitude targets for hover TRC + heading hold (blends into 8 deg SRVL pitch when overweight)
		float srvlPitch = 0.14 * (1.0 - trcMask) * SmoothStep01(0.82, 1.0, fVertReq / availTotal);
		float pitchTgt = Math.Clamp(-axFwd * fm.GetHoverLeanGain() - st.m_fInPitch * 0.03 * trcMask + srvlPitch, -0.14, 0.18);
		float bankTgt = Math.Clamp(ayLat * fm.GetHoverLeanGain() * 1.15 + st.m_fInRoll * 0.04 * trcMask, -0.16, 0.16);
		float yawRateTgt = st.m_fInYaw * 0.65;
		if (Math.AbsFloat(st.m_fInYaw) < 0.03 && b > 0.85 && !st.m_bWeightOnWheels)
		{
			if (!st.m_bHoverHoldHdgActive)
			{
				st.m_bHoverHoldHdgActive = true;
				st.m_fHoverHoldHdgRad = st.m_fHeadingRad;
			}
			yawRateTgt = Math.Clamp(WrapAnglePi(st.m_fHoverHoldHdgRad - st.m_fHeadingRad) * 1.4, -0.4, 0.4);
		}
		else
		{
			st.m_bHoverHoldHdgActive = false;
		}

		float attGain = fm.GetHoverAttitudeGain();
		st.m_fPitchCmdRadS = Math.Clamp((pitchTgt - st.m_fPitchRad) * attGain, -0.9, 0.9);
		st.m_fRollCmdRadS = Math.Clamp((bankTgt - st.m_fBankRad) * attGain, -1.1, 1.1);
		st.m_fYawCmdRadS = Math.Clamp(yawRateTgt, -0.8, 0.8);

		// Required body control moments for the 3-post propulsion allocator (with roll trim integral
		// to neutralize asymmetric store CG offsets cleanly in hover)
		float pErrH = st.m_fRollCmdRadS - st.m_fP;
		st.m_fRollInt = Math.Clamp(st.m_fRollInt + pErrH * dt, -0.8, 0.8);
		float mPitchReq = st.m_fIyy * (st.m_fPitchCmdRadS - st.m_fQ) * 3.8;
		float lRollReq = st.m_fIxx * (pErrH * 4.5 + st.m_fRollInt * 2.2) - st.m_vCgLocal[0] * fVertReq;
		float nYawReq = st.m_fIzz * (st.m_fYawCmdRadS - st.m_fR) * 3.0;

		// 3-Post Propulsion Control Allocation using exact CG moment arms
		float zFan = Math.Max(4.15 - st.m_vCgLocal[2], 1.5);
		float zBsm = Math.Max(st.m_vCgLocal[2] - (-3.65), 1.5); // positive distance aft of CG
		float xRp = 2.80;

		// Hardware capacities scaled by live atmosphere & LiftFan health
		float capRatio = availTotal / Math.Max(F35R_PropulsionEngine.MAX_LIFT_FAN_SL + F35R_PropulsionEngine.MAX_3BSM_SL + 2.0 * F35R_PropulsionEngine.MAX_ROLL_POST_SL, 1.0);
		float maxFan = F35R_PropulsionEngine.MAX_LIFT_FAN_SL * capRatio;
		float maxBsm = F35R_PropulsionEngine.MAX_3BSM_SL * capRatio;
		float maxRp = F35R_PropulsionEngine.MAX_ROLL_POST_SL * capRatio;

		// Baseline nominal split keeps wings-level hover centered with full roll-post headroom
		float vertNeed = fVertReq * fanAuth;
		float rpBase = Math.Clamp(vertNeed * 0.048, 0.0, maxRp * 0.65);
		// Sign: +lRollReq (right wing down) requires higher LEFT roll post thrust (+tRpL, -tRpR)
		float rpDiff = Math.Clamp(lRollReq / (2.0 * xRp), -maxRp * 0.65, maxRp * 0.65);
		float tRpL = Math.Clamp(rpBase + rpDiff, 0.0, maxRp);
		float tRpR = Math.Clamp(rpBase - rpDiff, 0.0, maxRp);

		// Solve 2x2 vertical + pitch split between forward LiftFan and aft 3BSM
		float fMainVert = Math.Max(0.0, vertNeed - (tRpL + tRpR));
		float denom = zFan + zBsm;
		float tFan = Math.Clamp((fMainVert * zBsm + mPitchReq) / denom, 0.0, maxFan);
		float tBsmVert = Math.Clamp(fMainVert - tFan, 0.0, maxBsm);

		// Forward thrust schedule in semi-jetborne vs fine TRC trim in pure hover
		float fwdDrive = 0.0;
		if (trcMask < 0.85)
		{
			float ctolRaw = fm.ComputeThrustN(st.m_fRpmUnified, st.m_fAltM, st.m_fMach, st.m_fCasMs, b, st.m_fSlTempC, st.m_fSlPressPa);
			fwdDrive = ctolRaw * (1.0 - trcMask);
		}
		else
		{
			fwdDrive = Math.Clamp(axFwd * gMass * 0.45, -18000.0, 24000.0);
		}

		float nozSched = fm.ComputeNozzleAngleDeg(b);
		if (trcMask > 0.5 && fwdDrive < 0.0)
			nozSched = Math.Clamp(90.0 + (-fwdDrive / 18000.0) * 5.0, 90.0, maxNozDeg);
		else if (trcMask > 0.5)
			nozSched = Math.Clamp(90.0 - (fwdDrive / 24000.0) * 14.0, 74.0, maxNozDeg);
		else if (b > 0.85)
		{
			// Real F-35B SRVL nozzle angle: ~72 deg when carrying forward airspeed to counter LiftFan ram drag
			float srvlTilt = 18.0 * (1.0 - trcMask) * SmoothStep01(35.0, 60.0, F35R_Atmosphere.MsToKts(st.m_fCasMs)) * Math.Clamp(st.m_fInThrottle, 0.25, 1.0);
			nozSched = Math.Clamp(90.0 - srvlTilt, 65.0, maxNozDeg);
		}

		st.m_f3BsmPitchCmdDeg = Math.Clamp(nozSched, 0.0, maxNozDeg);
		st.m_fVavbnPitchCmdDeg = Math.Clamp(-axFwd * 3.2, -10.0, 22.0);
		// Sign: +yawRad pushes aft 3BSM thrust toward -X (left), creating +N_yaw (nose right)
		st.m_f3BsmYawCmdDeg = Math.Clamp(nYawReq / Math.Max(tBsmVert * zBsm, 15000.0) * Math.RAD2DEG, -12.0, 12.0);

		st.m_fThrustLiftFanCmdN = tFan;
		st.m_fThrust3BsmCmdN = Math.Clamp(Math.Sqrt(tBsmVert * tBsmVert + Math.Max(0.0, fwdDrive) * Math.Max(0.0, fwdDrive)), 0.0, Math.Max(maxBsm, st.m_fThrustDryMaxN));
		st.m_fThrustRollPostLCmdN = tRpL;
		st.m_fThrustRollPostRCmdN = tRpR;
		st.m_fHoverDemand01 = Math.Clamp((tFan + tBsmVert + tRpL + tRpR) / availTotal, 0.0, 1.0);
	}

	//------------------------------------------------------------------------------------------------
	//! NDI aerodynamic surface mixer & HYD-scaled rate-limited hydraulic actuators.
	protected static void StepAeroMixerAndActuators(F35R_PhysicsState st, F35R_FlightModelComponent fm, float dt)
	{
		float qS = Math.Max(st.m_fQBar * Math.Max(fm.GetWingArea(), 10.0), 1200.0);
		float areaScale = Math.Max(fm.GetWingArea(), 10.0) / 42.7;
		float clAlpha = Math.Clamp(fm.ComputeLiftSlope(st.m_fMach), 2.0, 4.8);
		float etaStab = 0.92 - 0.28 * SmoothStep01(48.0, 68.0, Math.AbsFloat(st.m_fAoARad) * Math.RAD2DEG);
		float vTailEta = 0.92 * (1.0 - 0.42 * SmoothStep01(34.0, 58.0, Math.AbsFloat(st.m_fAoARad) * Math.RAD2DEG));

		// Approximate live control effectiveness derivatives matching F35R_AeroEngine panels
		float zStab = Math.Max(st.m_vCgLocal[2] - (-4.44), 2.5);
		float zFin = Math.Max(st.m_vCgLocal[2] - (-4.23), 2.5);
		float mDe = Math.Max(qS * (11.70 / 42.7) * clAlpha * 0.87 * etaStab * zStab, 2500.0);
		float lDa = Math.Max(qS * (19.1 / 42.7) * clAlpha * 0.50 * 3.65, 2500.0);
		float nDr = Math.Max(qS * (8.70 / 42.7) * clAlpha * 0.45 * vTailEta * zFin, 2500.0);

		// Pitch / Roll / Yaw desired angular accelerations (true incremental NDI)
		float pErr = st.m_fRollCmdRadS - st.m_fP;
		float qErr = st.m_fPitchCmdRadS - st.m_fQ;
		float rErr = st.m_fYawCmdRadS - st.m_fR;

		float kPitch = 7.8;
		float kRoll = 8.4;
		float kYaw = 5.2;
		if (st.m_iClawMode == F35R_PhysicsState.CLAW_PRO)
		{
			kPitch = 5.0;
			kRoll = 5.8;
			kYaw = 3.6;
		}

		// Incremental NDI cancels uncommanded wing/chine/thrust/Mach-tuck/CG moments directly
		float stabCmd = 0.0;
		float flapDiff = 0.0;
		float rudCmd = 0.0;

		if (st.m_iClawMode == F35R_PhysicsState.CLAW_GND && st.m_fSpeed <= 25.0)
		{
			stabCmd = -st.m_fInPitch * 0.25;
			flapDiff = st.m_fInRoll * 0.28;
			rudCmd = st.m_fInYaw * 0.35;
			st.m_fPitchInt = 0.0;
		}
		else
		{
			if (st.m_iClawMode != F35R_PhysicsState.CLAW_STOVL)
				st.m_fPitchInt = Math.Clamp(st.m_fPitchInt * (1.0 - dt * 0.25) + qErr * dt, -0.50, 0.50);

			float stabAvg = 0.5 * (st.m_fStabLRad + st.m_fStabRRad);
			float mUnk = st.m_vAeroMomentBody[1] + st.m_vPropMomentBody[1] + mDe * stabAvg;
			if (st.m_iClawMode == F35R_PhysicsState.CLAW_GND && st.m_fSpeed > 52.0 && st.m_fInPitch > 0.05)
				mUnk = mUnk + st.m_vGearMomentBody[1] * 0.72;
			float mDesired = st.m_fIyy * (kPitch * qErr + 4.5 * st.m_fPitchInt);
			float mReq = mDesired - mUnk * 0.85;
			if (st.m_iClawMode == F35R_PhysicsState.CLAW_PRO)
				mReq = mDesired - st.m_vPropMomentBody[1] * 0.65;

			float lReq = st.m_fIxx * kRoll * pErr;
			float nReq = st.m_fIzz * kYaw * rErr;

			// High-q hinge blowback limit (above 45 kPa) protects actuator loads
			float blowback = 1.0 - 0.35 * SmoothStep01(45000.0, 95000.0, st.m_fQBar);

			// Note sign: +stab = TE down = nose down -> divide by -mDe
			stabCmd = Math.Clamp(-mReq / mDe, -MAX_STAB_RAD * blowback, MAX_STAB_RAD * blowback);
			flapDiff = Math.Clamp(lReq / lDa, -MAX_FLAP_UP_RAD * blowback, MAX_FLAP_UP_RAD * blowback);
			rudCmd = Math.Clamp(nReq / nDr, -MAX_RUD_RAD * blowback, MAX_RUD_RAD * blowback);

			if (st.m_iClawMode == F35R_PhysicsState.CLAW_PRO)
			{
				stabCmd = Math.Clamp(stabCmd * 0.35 - st.m_fInPitch * MAX_STAB_RAD * 0.85, -MAX_STAB_RAD, MAX_STAB_RAD);
				rudCmd = Math.Clamp(rudCmd * 0.45 + st.m_fInYaw * MAX_RUD_RAD * 0.70, -MAX_RUD_RAD, MAX_RUD_RAD);
			}
		}

		// Trailing-edge flaperon droop (gear down / PA / STOVL) + differential roll
		float droop = 0.0;
		if (st.m_fGearAnim < 0.5)
			droop = 0.24 * (1.0 - st.m_fGearAnim);
		droop = Math.Max(droop, 0.34 * st.m_fStovlBlend);

		// Leading-edge flap (LEF) automatic AoA & landing schedule
		float lefTgt = Math.Clamp(st.m_fAoARad * 0.92, 0.0, MAX_LEF_RAD);
		if (st.m_fGearAnim < 0.5 && st.m_fTasMs < 110.0)
			lefTgt = Math.Max(lefTgt, 0.24 * (1.0 - st.m_fGearAnim));
		lefTgt = Math.Max(lefTgt, 0.38 * st.m_fStovlBlend);

		// Taileron mixing (45% differential stabilator assists flaperons in roll)
		float tailDiff = Math.Clamp(flapDiff * 0.45, -0.22, 0.22);
		float stabLTgt = Math.Clamp(stabCmd + tailDiff, -MAX_STAB_RAD, MAX_STAB_RAD);
		float stabRTgt = Math.Clamp(stabCmd - tailDiff, -MAX_STAB_RAD, MAX_STAB_RAD);
		float flapLTgt = Math.Clamp(droop + flapDiff, -MAX_FLAP_UP_RAD, MAX_FLAP_DN_RAD);
		float flapRTgt = Math.Clamp(droop - flapDiff, -MAX_FLAP_UP_RAD, MAX_FLAP_DN_RAD);

		// Symmetric rudder toe-in airbrake
		float toeInTgt = 0.0;
		if (st.m_bAirBrake)
			toeInTgt = MAX_TOEIN_RAD;

		// Hydraulic rate-limited actuators (80 deg/s scaled by HYD A/B pressure)
		float maxRate = (80.0 * Math.DEG2RAD) * Math.Clamp(st.m_fHydFactor, 0.15, 1.0) * dt;
		st.m_fStabLRad = st.m_fStabLRad + Math.Clamp(stabLTgt - st.m_fStabLRad, -maxRate, maxRate);
		st.m_fStabRRad = st.m_fStabRRad + Math.Clamp(stabRTgt - st.m_fStabRRad, -maxRate, maxRate);
		st.m_fFlaperonLRad = st.m_fFlaperonLRad + Math.Clamp(flapLTgt - st.m_fFlaperonLRad, -maxRate, maxRate);
		st.m_fFlaperonRRad = st.m_fFlaperonRRad + Math.Clamp(flapRTgt - st.m_fFlaperonRRad, -maxRate, maxRate);
		st.m_fRudderLRad = st.m_fRudderLRad + Math.Clamp(rudCmd - st.m_fRudderLRad, -maxRate, maxRate);
		st.m_fRudderRRad = st.m_fRudderRRad + Math.Clamp(rudCmd - st.m_fRudderRRad, -maxRate, maxRate);
		st.m_fRudderToeInRad = st.m_fRudderToeInRad + Math.Clamp(toeInTgt - st.m_fRudderToeInRad, -maxRate * 0.7, maxRate * 0.7);
		st.m_fLefLRad = st.m_fLefLRad + Math.Clamp(lefTgt - st.m_fLefLRad, -maxRate * 0.6, maxRate * 0.6);
		st.m_fLefRRad = st.m_fLefRRad + Math.Clamp(lefTgt - st.m_fLefRRad, -maxRate * 0.6, maxRate * 0.6);
	}
}
