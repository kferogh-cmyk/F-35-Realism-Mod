//------------------------------------------------------------------------------------------------
//! Zero-allocation per-aircraft state container for the clean-sheet F-35B 6-DOF Flight Physics
//! & Integrated Flight/Propulsion Control (IFPC) Engine.
//!
//! Coordinate convention (Enfusion entity local frame):
//!  - +X = Right (wingtip +5.35 m)
//!  - +Y = Up (landing gear rest Y = 0.0 m, nominal empty CG Y = 2.15 m)
//!  - +Z = Forward (nose +8.8 m, CTOL nozzle exit -4.58 m)
//!
//! Rotational rates & moments (standard aircraft right-handed sign convention):
//!  - +p / +L_roll  = Right Wing Down (axis aR = Cross(Up, Right))
//!  - +q / +M_pitch = Nose Up         (axis aP = Cross(Fwd, Up))
//!  - +r / +N_yaw   = Nose Right      (axis aY = Cross(Fwd, Right))
//------------------------------------------------------------------------------------------------
class F35R_PhysicsState
{
	static const int CLAW_GND = 0;
	static const int CLAW_UA = 1;
	static const int CLAW_PA = 2;
	static const int CLAW_STOVL = 3;
	static const int CLAW_PRO = 4;

	static const int PRED_RING_SIZE = 48;

	//------------------------------------------------------------------------------------------------
	// World & body kinematics
	//------------------------------------------------------------------------------------------------
	vector m_vRight = "1 0 0";
	vector m_vUp = "0 1 0";
	vector m_vFwd = "0 0 1";
	vector m_vPos;
	vector m_vVelWorld;
	vector m_vVelBody;
	vector m_vAirVelWorld;
	vector m_vAirVelBody;
	vector m_vWindWorld;
	vector m_vGroundNormal = "0 1 0";

	float m_fSpeed;
	float m_fTasMs;
	float m_fCasMs;
	float m_fMach;
	float m_fRho = 1.225;
	float m_fQBar;
	float m_fSlTempC = 15.0;
	float m_fSlPressPa = 101325.0;
	float m_fBaseWindMs;
	float m_fBaseWindDirDeg;
	float m_fAltM;
	float m_fAglM = 100.0;
	float m_fGroundY;
	float m_fAoARad;
	float m_fBetaRad;
	float m_fPrevAoARad;
	float m_fPrevBetaRad;
	float m_fAlphaDot;
	float m_fBetaDot;
	float m_fP;
	float m_fQ;
	float m_fR;
	float m_fPitchRad;
	float m_fBankRad;
	float m_fGammaRad;
	float m_fHeadingRad;
	float m_fLoadFactorG = 1.0;
	float m_fPsMs;
	float m_fRelWindFwdMs;
	float m_fRelWindSideMs;

	//------------------------------------------------------------------------------------------------
	// Dynamic mass, CG & full 3x3 inertia tensor (kg, m, kg*m^2)
	//------------------------------------------------------------------------------------------------
	float m_fGrossMassKg = 14729.0;
	float m_fRigidMassKg = 17450.0;
	float m_fInternalFuelKg = 4500.0;
	float m_fExternalFuelKg;
	float m_fStoresMassKg;
	float m_fExtCD0;
	float m_fAsymRollMomentKgM;
	float m_fAsymYawDragArm;
	vector m_vCgLocal = "0 2.15 0.38";
	float m_fCgMacPct = 23.9;
	float m_fIxx = 37800.0;
	float m_fIyy = 158400.0;
	float m_fIzz = 184200.0;
	float m_fIxz = 4850.0;

	//------------------------------------------------------------------------------------------------
	// Decoded pilot controls & mode flags
	//------------------------------------------------------------------------------------------------
	float m_fInThrottle;
	float m_fInColl;
	float m_fInPitch;
	float m_fInRoll;
	float m_fInYaw;
	bool m_bInBrake;
	bool m_bAirBrake;
	bool m_bEngineCmd;
	bool m_bStovlCmd;
	bool m_bGearUpCmd;
	bool m_bAutopilot;
	bool m_bAutoland;
	bool m_bProMode;
	bool m_bBaysOpen;
	bool m_bUnflown;
	bool m_bTransOut;
	bool m_bWasStovl;
	bool m_bSlowingForStovl;

	//------------------------------------------------------------------------------------------------
	// Dual-spool F135-PW-600 propulsion & 3-post Rolls-Royce LiftSystem effectors
	//------------------------------------------------------------------------------------------------
	float m_fEngineStart;
	float m_fN2Core;
	float m_fN1Fan;
	float m_fAbZone;
	float m_fAbLightTimer;
	float m_fNozzleArea01 = 0.4;
	float m_fRpmUnified;
	float m_fStovlBlend;
	float m_fSupport;
	float m_fDoorOpen01;
	float m_fLiftFanClutch01;
	float m_f3BsmPitchDeg;
	float m_f3BsmPitchCmdDeg;
	float m_f3BsmYawDeg;
	float m_f3BsmYawCmdDeg;
	float m_fVavbnPitchDeg;
	float m_fVavbnPitchCmdDeg;
	float m_fThrustCtolN;
	float m_fThrustDryMaxN;
	float m_fThrustLiftFanN;
	float m_fThrustLiftFanCmdN;
	float m_fThrust3BsmN;
	float m_fThrust3BsmCmdN;
	float m_fThrustRollPostLN;
	float m_fThrustRollPostLCmdN;
	float m_fThrustRollPostRN;
	float m_fThrustRollPostRCmdN;
	float m_fRamDragN;
	float m_fMaxHoverAvailN = 180150.0;
	float m_fMaxHoverMilAvailN = 180150.0;
	float m_fHoverDemand01;
	float m_fFuelFlowKgS;
	float m_fRotorMomentumH;
	float m_fStovlGeIntensity;
	float m_fHoverHealth = 1.0;

	//------------------------------------------------------------------------------------------------
	// FCS / CLAW state & physical hydraulic surface actuators (rad)
	//------------------------------------------------------------------------------------------------
	int m_iClawMode = CLAW_GND;
	int m_iPrevClawMode = -1;
	bool m_bGLimiting;
	bool m_bAoALimiting;
	bool m_bGcasActive;
	float m_fGcasInhibitS;
	float m_fActiveGLimit = 7.0;
	float m_fOnSpeedAoADeg = 11.5;
	float m_fNcmd = 1.0;
	float m_fPitchCmdRadS;
	float m_fRollCmdRadS;
	float m_fYawCmdRadS;
	float m_fPitchInt;
	float m_fRollInt;
	float m_fYawInt;
	float m_fHoldPitchRad;
	bool m_bHoldPitchValid;
	float m_fHoldTimeS;
	float m_fHoverHoldAltM;
	bool m_bHoverHoldAltActive;
	float m_fHoverHoldHdgRad;
	bool m_bHoverHoldHdgActive;
	float m_fFlaperonLRad;
	float m_fFlaperonRRad;
	float m_fStabLRad;
	float m_fStabRRad;
	float m_fLefLRad;
	float m_fLefRRad;
	float m_fRudderLRad;
	float m_fRudderRRad;
	float m_fRudderToeInRad;
	float m_fHydFactor = 1.0;
	float m_fWingRockPhase;

	//------------------------------------------------------------------------------------------------
	// Landing gear & structural contact state
	//------------------------------------------------------------------------------------------------
	float m_fGearAnim;
	bool m_bWeightOnWheels;
	bool m_bOnBelly;
	float m_fNoseSteerRad;
	float m_fStrutCompNose;
	float m_fStrutCompLeft;
	float m_fStrutCompRight;
	float m_fWheelSlipNose;
	float m_fWheelSlipLeft;
	float m_fWheelSlipRight;
	vector m_vGearForceBody;
	vector m_vGearMomentBody;
	vector m_vGearForceWorld;
	float m_fTouchdownSinkMs;
	float m_fAirTimeS;
	float m_fPrevSpeedMs;
	float m_fGearOverspeedDmgTimer;

	//------------------------------------------------------------------------------------------------
	// Force / moment accumulators per substep (body frame)
	//------------------------------------------------------------------------------------------------
	vector m_vAeroForceBody;
	vector m_vAeroMomentBody;
	vector m_vPropForceBody;
	vector m_vPropMomentBody;
	float m_fTotalDragN;

	//------------------------------------------------------------------------------------------------
	// Ground trace & network timing scratch
	//------------------------------------------------------------------------------------------------
	int m_iTraceTick;
	float m_fRpmNetTimer;
	bool m_bDampingCleared;
	bool m_bHasPrevAtt;

	//------------------------------------------------------------------------------------------------
	// Clean-room MP prediction reconciler ring buffer (fixed size, zero heap churn)
	//------------------------------------------------------------------------------------------------
	vector m_aPredDv[PRED_RING_SIZE];
	int m_iPredHead;
	int m_iPredCount;
	vector m_vPredExpectedVel;
	vector m_vPredRates;
	bool m_bPredValid;

	//------------------------------------------------------------------------------------------------
	//! Resets network prediction history (e.g. after sleep or hard reset).
	void ResetPrediction()
	{
		m_iPredHead = 0;
		m_iPredCount = 0;
		m_bPredValid = false;
	}

	//------------------------------------------------------------------------------------------------
	//! Records one simulation step's non-gravitational velocity delta into the ring buffer.
	void PushPredictionDv(vector dv)
	{
		m_aPredDv[m_iPredHead] = dv;
		m_iPredHead = m_iPredHead + 1;
		if (m_iPredHead >= PRED_RING_SIZE)
			m_iPredHead = 0;

		if (m_iPredCount < PRED_RING_SIZE)
			m_iPredCount = m_iPredCount + 1;
	}

	//------------------------------------------------------------------------------------------------
	//! Reads the k-th newest velocity delta (0 = newest).
	vector GetPredictionDvNewest(int age)
	{
		int idx = m_iPredHead - 1 - age;
		while (idx < 0)
			idx = idx + PRED_RING_SIZE;

		return m_aPredDv[idx];
	}

	//------------------------------------------------------------------------------------------------
	//! Transforms a world-space vector into aircraft body coordinates (Right=X, Up=Y, Fwd=Z).
	vector WorldToBody(vector w)
	{
		return Vector(vector.Dot(w, m_vRight), vector.Dot(w, m_vUp), vector.Dot(w, m_vFwd));
	}

	//------------------------------------------------------------------------------------------------
	//! Transforms a body-space vector (Right=X, Up=Y, Fwd=Z) into world coordinates.
	vector BodyToWorld(vector b)
	{
		return m_vRight * b[0] + m_vUp * b[1] + m_vFwd * b[2];
	}

	//------------------------------------------------------------------------------------------------
	//! Explicit body-frame rotational velocity (omega x d) at offset d = r_station - r_CG.
	vector StationRotVelBody(vector offsetBody)
	{
		float dx = offsetBody[0];
		float dy = offsetBody[1];
		float dz = offsetBody[2];
		return Vector(m_fR * dz + m_fP * dy, m_fQ * dz - m_fP * dx, -m_fQ * dy - m_fR * dx);
	}

	//------------------------------------------------------------------------------------------------
	//! Adds a body-frame force applied at offset d = r_station - r_CG into (momentOut = (L, M, N)).
	static vector ForceToMomentBody(vector offsetBody, vector forceBody)
	{
		float dx = offsetBody[0];
		float dy = offsetBody[1];
		float dz = offsetBody[2];
		float fx = forceBody[0];
		float fy = forceBody[1];
		float fz = forceBody[2];
		float lRoll = -dx * fy + dy * fx;
		float mPitch = dz * fy - dy * fz;
		float nYaw = dz * fx - dx * fz;
		return Vector(lRoll, mPitch, nYaw);
	}
}
