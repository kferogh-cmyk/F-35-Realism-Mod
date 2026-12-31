//! Clean-room F-35B EFM Layer 2: Hybrid multi-station aerodynamic panel solver.
//! Combines whole-airframe LUT coefficients with 10 discrete panels evaluated at local
//! flow velocity V_local = V_cm + omega x (r_panel - r_cg), yielding emergent roll/pitch/yaw
//! damping, asymmetric stall, spin autorotation, ground effect, and aeroelastic buffet.

class F35EFM_AeroPanel
{
	int m_iId;
	vector m_vPosBody;      // Local aerodynamic center relative to rigid-body datum (m)
	float m_fAreaFrac;      // Fraction of S_ref
	float m_fLiftScale;     // Panel lift effectiveness
	float m_fStallDeg;      // Local stall onset angle (deg)
	float m_fDihedralRad;   // Panel dihedral (rad)
	float m_fHealth;        // 0..1 structural integrity
	bool m_bVertical;       // True for canted vertical stabilizers

	void Init(int id, vector posBody, float areaFrac, float liftScale, float stallDeg, float dihedralDeg, bool isVertical)
	{
		m_iId = id;
		m_vPosBody = posBody;
		m_fAreaFrac = areaFrac;
		m_fLiftScale = liftScale;
		m_fStallDeg = stallDeg;
		m_fDihedralRad = dihedralDeg * F35EFM_Math.DEG2RAD;
		m_fHealth = 1.0;
		m_bVertical = isVertical;
	}
}

class F35EFM_AeroModel
{
	static const int PANEL_COUNT = 10;
	static const int P_WING_L_IN = 0;
	static const int P_WING_R_IN = 1;
	static const int P_WING_L_OUT = 2;
	static const int P_WING_R_OUT = 3;
	static const int P_TAIL_L = 4;
	static const int P_TAIL_R = 5;
	static const int P_FIN_L = 6;
	static const int P_FIN_R = 7;
	static const int P_LERX = 8;
	static const int P_FUSE = 9;

	ref F35EFM_AeroTables m_Tables;
	protected ref array<ref F35EFM_AeroPanel> m_aPanels;
	protected float m_fBuffetPhase;

	// Last evaluated telemetry outputs
	float m_fLastCL;
	float m_fLastCD;
	float m_fLastCm;
	float m_fLastBuffet01;
	float m_fLastWingFlex01;
	float m_fLastVapor01;
	vector m_vLastCameraShake;

	void F35EFM_AeroModel()
	{
		m_Tables = new F35EFM_AeroTables();
		m_aPanels = new array<ref F35EFM_AeroPanel>();
		m_fBuffetPhase = 0.0;
		m_fLastCL = 0.0;
		m_fLastCD = 0.0;
		m_fLastCm = 0.0;
		m_fLastBuffet01 = 0.0;
		m_fLastWingFlex01 = 0.0;
		m_fLastVapor01 = 0.0;
		m_vLastCameraShake = vector.Zero;

		BuildPanels();
	}

	protected void BuildPanels()
	{
		for (int i = 0; i < PANEL_COUNT; i++)
		{
			m_aPanels.Insert(new F35EFM_AeroPanel());
		}

		// Enfusion body coordinates (+X Right, +Y Up, +Z Forward)
		m_aPanels[P_WING_L_IN].Init(P_WING_L_IN, Vector(-2.05, 0.05, -0.35), 0.22, 1.00, 22.0, 2.0, false);
		m_aPanels[P_WING_R_IN].Init(P_WING_R_IN, Vector(2.05, 0.05, -0.35), 0.22, 1.00, 22.0, 2.0, false);
		m_aPanels[P_WING_L_OUT].Init(P_WING_L_OUT, Vector(-4.25, 0.08, -0.85), 0.14, 1.05, 19.5, 2.0, false);
		m_aPanels[P_WING_R_OUT].Init(P_WING_R_OUT, Vector(4.25, 0.08, -0.85), 0.14, 1.05, 19.5, 2.0, false);
		m_aPanels[P_TAIL_L].Init(P_TAIL_L, Vector(-1.75, 0.10, -4.55), 0.09, 1.00, 28.0, 0.0, false);
		m_aPanels[P_TAIL_R].Init(P_TAIL_R, Vector(1.75, 0.10, -4.55), 0.09, 1.00, 28.0, 0.0, false);
		m_aPanels[P_FIN_L].Init(P_FIN_L, Vector(-1.85, 1.45, -4.35), 0.085, 1.00, 26.0, 32.0, true);
		m_aPanels[P_FIN_R].Init(P_FIN_R, Vector(1.85, 1.45, -4.35), 0.085, 1.00, 26.0, -32.0, true);
		m_aPanels[P_LERX].Init(P_LERX, Vector(0.0, 0.15, 2.15), 0.07, 1.15, 36.0, 0.0, false);
		m_aPanels[P_FUSE].Init(P_FUSE, Vector(0.0, 0.0, 0.25), 0.12, 0.35, 45.0, 0.0, false);
	}

	void ApplyDamageState(F35EFM_DamageState dmg)
	{
		m_aPanels[P_WING_L_IN].m_fHealth = F35EFM_Math.Clamp01(0.35 + 0.65 * dmg.m_fWingLHealth);
		m_aPanels[P_WING_L_OUT].m_fHealth = F35EFM_Math.Clamp01(dmg.m_fWingLHealth);
		m_aPanels[P_WING_R_IN].m_fHealth = F35EFM_Math.Clamp01(0.35 + 0.65 * dmg.m_fWingRHealth);
		m_aPanels[P_WING_R_OUT].m_fHealth = F35EFM_Math.Clamp01(dmg.m_fWingRHealth);
		m_aPanels[P_TAIL_L].m_fHealth = F35EFM_Math.Clamp01(dmg.m_fTailLHealth);
		m_aPanels[P_TAIL_R].m_fHealth = F35EFM_Math.Clamp01(dmg.m_fTailRHealth);
		m_aPanels[P_FIN_L].m_fHealth = F35EFM_Math.Clamp01(dmg.m_fFinLHealth);
		m_aPanels[P_FIN_R].m_fHealth = F35EFM_Math.Clamp01(dmg.m_fFinRHealth);
	}

	void Evaluate(
		F35EFM_AirdataState air,
		F35EFM_ActuatorState act,
		F35EFM_DamageState dmg,
		vector cgLocal,
		float externalStoreCD,
		float gearAnim01,
		float dt,
		out vector outForceBody,
		out vector outTorqueBody,
		out vector outBuffetTorqueBody
	)
	{
		ApplyDamageState(dmg);
		m_fBuffetPhase += dt;

		float v = F35EFM_Math.Max(air.m_fTAS, 0.0);
		float q = air.m_fQbarPa;
		if (v < 1.0 || q < 0.5)
		{
			outForceBody = vector.Zero;
			outTorqueBody = vector.Zero;
			outBuffetTorqueBody = vector.Zero;
			m_fLastCL = 0.0;
			m_fLastCD = 0.0;
			m_fLastCm = 0.0;
			m_fLastBuffet01 = 0.0;
			m_fLastWingFlex01 = 0.0;
			m_fLastVapor01 = 0.0;
			m_vLastCameraShake = vector.Zero;
			return;
		}

		float aDeg = air.m_fAlphaRad * F35EFM_Math.RAD2DEG;
		float bDeg = air.m_fBetaRad * F35EFM_Math.RAD2DEG;
		float mach = air.m_fMach;
		float qS = q * F35EFM_AeroTables.S_REF;
		float bSpan = F35EFM_AeroTables.B_SPAN;
		float cBar = F35EFM_AeroTables.C_BAR;

		// High-q aeroelastic control effectiveness roll-off
		float ctrlEff = m_Tables.m_CtrlEffQ.Sample(q, mach);

		// Whole-airframe baseline LUTs
		float clBase = m_Tables.m_CLBase.Sample(aDeg, mach);
		float clVortex = m_Tables.m_CLVortex.Sample(aDeg);
		float cdBase = m_Tables.m_CDBase.Sample(aDeg, mach);
		float cmBase = m_Tables.m_CmBase.Sample(aDeg, mach);
		float xacShift = m_Tables.m_XacShiftM.Sample(mach);

		// Ground effect (Wieselsberger induced-drag reduction & lift increase within ~1 wingspan)
		float hRatio = F35EFM_Math.Clamp(air.m_fAltitudeAGL / bSpan, 0.08, 2.5);
		float geFactor = 0.0;
		if (air.m_fAltitudeAGL < bSpan * 1.1)
			geFactor = F35EFM_Math.Clamp01(1.0 - F35EFM_Math.SmoothStep(0.10, 1.05, hRatio));
		float clGE = 1.0 + 0.14 * geFactor;
		float cdGE = 1.0 - 0.28 * geFactor;

		// Control surface averages (radians)
		float tailSym = 0.5 * (act.m_fTaileronLRad + act.m_fTaileronRRad);     // + = trailing edge down (nose down)
		float tailDiff = 0.5 * (act.m_fTaileronRRad - act.m_fTaileronLRad);    // + = right TE down -> rolls left (neg L)
		float flapSym = 0.5 * (act.m_fFlaperonLRad + act.m_fFlaperonRRad);     // + = TE down (+lift)
		float flapDiff = 0.5 * (act.m_fFlaperonRRad - act.m_fFlaperonLRad);    // + = right TE down -> rolls left (neg L)
		float rudSym = 0.5 * (act.m_fRudderLRad + act.m_fRudderRRad);          // + = TE left (nose right)
		float lefAvgDeg = 0.5 * (act.m_fLEFLRad + act.m_fLEFRRad) * F35EFM_Math.RAD2DEG;

		// Wing health asymmetry affects total lift & drag
		float wingL = 0.5 * (m_aPanels[P_WING_L_IN].m_fHealth + m_aPanels[P_WING_L_OUT].m_fHealth);
		float wingR = 0.5 * (m_aPanels[P_WING_R_IN].m_fHealth + m_aPanels[P_WING_R_OUT].m_fHealth);
		float wingSymHealth = 0.5 * (wingL + wingR);
		float tailSymHealth = 0.5 * (m_aPanels[P_TAIL_L].m_fHealth + m_aPanels[P_TAIL_R].m_fHealth);
		float finSymHealth = 0.5 * (m_aPanels[P_FIN_L].m_fHealth + m_aPanels[P_FIN_R].m_fHealth);

		// LEF improves lift slightly and reduces separation drag at high AoA
		float lefBenefit = F35EFM_Math.Clamp01(lefAvgDeg / 28.0);
		float clTotal = (clBase + clVortex + 0.36 * flapSym * ctrlEff + 0.24 * tailSym * ctrlEff + 0.08 * lefBenefit) * clGE * wingSymHealth;

		// Induced + parasitic + speedbrake + gear + external stores + damage drag
		float cdCtrl = 0.018 * (tailSym * tailSym) + 0.025 * F35EFM_Math.Abs(flapSym);
		float cdGear = 0.026 * gearAnim01;
		float cdSb = 0.082 * act.m_fSpeedbrake01;
		float cdDmg = 0.055 * (1.0 - wingSymHealth) + 0.020 * (1.0 - tailSymHealth);
		float cdLefRed = 0.06 * lefBenefit * F35EFM_Math.SmoothStep(10.0, 30.0, F35EFM_Math.Abs(aDeg));
		float cdTotal = (cdBase * cdGE) * (1.0 - cdLefRed) + cdCtrl + cdGear + cdSb + externalStoreCD + cdDmg;
		cdTotal = F35EFM_Math.Max(cdTotal, 0.014);

		// Lateral-directional baseline coefficients
		float cyBeta = m_Tables.m_CYBeta.Sample(bDeg, aDeg) * finSymHealth;
		float clBeta = m_Tables.m_ClBeta.Sample(bDeg, aDeg);
		float cnBeta = m_Tables.m_CnBeta.Sample(bDeg, aDeg) * finSymHealth;

		// Mach tuck + CG shift pitching moment contribution
		float cmCgShift = clTotal * (cgLocal[2] / cBar);
		float cmMachTuck = -0.042 * clBase * (xacShift / 0.66);
		// Pitch control from tailerons: positive tailSym (TE down) gives nose-down (-M)
		float cmTail = -0.92 * tailSym * ctrlEff * tailSymHealth;
		float cmTotal = cmBase + cmMachTuck + cmCgShift + cmTail;

		// Non-dimensional angular rates for classical rotary derivatives
		float pHat = F35EFM_Math.Clamp(air.m_fRollRateP * bSpan / (2.0 * v), -0.8, 0.8);
		float qHat = F35EFM_Math.Clamp(air.m_fPitchRateQ * cBar / (2.0 * v), -0.8, 0.8);
		float rHat = F35EFM_Math.Clamp(air.m_fYawRateR * bSpan / (2.0 * v), -0.8, 0.8);
		float aDotHat = F35EFM_Math.Clamp(air.m_fAlphaDot * cBar / (2.0 * v), -0.5, 0.5);

		// Control moments (aerospace sign convention: L right-wing-down+, M nose-up+, N nose-right+)
		float clAil = -0.145 * flapDiff * ctrlEff * wingSymHealth;
		float clTailDiff = -0.068 * tailDiff * ctrlEff * tailSymHealth;
		float clRud = 0.018 * rudSym * ctrlEff * finSymHealth;
		float clRollDmg = 0.16 * clTotal * (wingL - wingR);
		float clDamp = -0.46 * pHat + (0.095 + 0.12 * F35EFM_Math.Clamp01(aDeg / 35.0)) * rHat;
		float clMomentTotal = clBeta + clAil + clTailDiff + clRud + clRollDmg + clDamp;

		float cmDamp = -8.2 * qHat - 2.4 * aDotHat;
		cmTotal += cmDamp;

		// Adverse yaw scales with AoA (natural wing drag differential) + rudder control
		float cnRud = 0.088 * rudSym * ctrlEff * finSymHealth;
		float cnAdvYaw = (-0.018 - 0.045 * F35EFM_Math.Clamp01(aDeg / 35.0)) * (flapDiff + 0.3 * tailDiff);
		float cnDamp = -0.26 * rHat - 0.032 * pHat;
		float cnTotal = cnBeta + cnRud + cnAdvYaw + cnDamp;

		// Discrete multi-station panel differential contributions (local velocity V_cm + omega x r)
		// Produces authentic asymmetric wing stall, spin autorotation, and local damping at high AoA.
		float panelRollTorque = 0.0;
		float panelYawTorque = 0.0;
		float panelPitchTorque = 0.0;
		for (int pi = 0; pi < PANEL_COUNT; pi++)
		{
			F35EFM_AeroPanel panel = m_aPanels[pi];
			if (panel.m_bVertical || pi == P_LERX || pi == P_FUSE)
				continue;

			vector rRel = panel.m_vPosBody - cgLocal;
			vector vLocal = air.m_vRelVelBody + F35EFM_Math.VectorCross(air.m_vOmegaBody, rRel);
			float aLocRad;
			float bLocRad;
			float vLoc;
			F35EFM_Math.ComputeAlphaBeta(vLocal, aLocRad, bLocRad, vLoc);
			if (vLoc < 2.0)
				continue;

			float dAlpha = aLocRad - air.m_fAlphaRad;
			float aLocDeg = aLocRad * F35EFM_Math.RAD2DEG;
			float stallFactor = 1.0 - F35EFM_Math.SmoothStep(panel.m_fStallDeg, panel.m_fStallDeg + 18.0, F35EFM_Math.Abs(aLocDeg));
			// Post-stall slope inversion drives emergent spin autorotation when one wing stalls deeper
			float dClSlope = F35EFM_Math.Lerp(-1.1, 3.6, stallFactor);
			float dCl = dClSlope * dAlpha * panel.m_fLiftScale * panel.m_fHealth;
			float qPanel = 0.5 * (2.0 * q / (v * v)) * vLoc * vLoc;
			float dLiftN = qPanel * (F35EFM_AeroTables.S_REF * panel.m_fAreaFrac) * dCl * 0.42;
			float dDragN = qPanel * (F35EFM_AeroTables.S_REF * panel.m_fAreaFrac) * F35EFM_Math.Abs(dCl) * 0.22 * (1.2 - stallFactor);

			// Apply incremental force at panel lever arm (Enfusion body frame: +X right, +Y up, +Z fwd)
			float sA = Math.Sin(air.m_fAlphaRad);
			float cA = Math.Cos(air.m_fAlphaRad);
			vector dfBody = Vector(0.0, dLiftN * cA + dDragN * sA, dLiftN * sA - dDragN * cA);
			vector dTau = F35EFM_Math.VectorCross(rRel, dfBody);
			panelPitchTorque += dTau[0];
			panelYawTorque += dTau[1];
			panelRollTorque += dTau[2];
		}

		// Rotate whole-airframe wind-axes Lift/Drag into Enfusion body frame (+Y up, +Z fwd)
		// Wind comes from (-sin(alpha) Y, +cos(alpha) Z); Drag opposes velocity, Lift is perpendicular upward.
		float liftN = qS * clTotal;
		float dragN = qS * cdTotal;
		float sideN = qS * (cyBeta + 0.14 * rudSym * ctrlEff * finSymHealth);

		float sinA = Math.Sin(air.m_fAlphaRad);
		float cosA = Math.Cos(air.m_fAlphaRad);
		float fBodyX = sideN;
		float fBodyY = liftN * cosA + dragN * sinA;
		float fBodyZ = liftN * sinA - dragN * cosA;
		outForceBody = Vector(fBodyX, fBodyY, fBodyZ);

		// Convert aerospace moments (L, M, N) to Enfusion body torque (-M, +N, -L)
		float rollM = qS * bSpan * clMomentTotal;
		float pitchM = qS * cBar * cmTotal;
		float yawM = qS * bSpan * cnTotal;
		vector baseTorque = F35EFM_Math.AeroMomentsToEnfusionTorque(rollM, pitchM, yawM);
		outTorqueBody = Vector(
			baseTorque[0] + panelPitchTorque,
			baseTorque[1] + panelYawTorque,
			baseTorque[2] + panelRollTorque
		);

		// Aeroelastic buffet (separation past ~14 deg AoA + transonic shock M 0.88-1.08)
		float sepBuffet = F35EFM_Math.SmoothStep(14.0, 36.0, F35EFM_Math.Abs(aDeg));
		float transBuffet = 0.0;
		if (mach > 0.86 && mach < 1.12)
			transBuffet = 1.0 - F35EFM_Math.Abs(mach - 0.98) / 0.14;
		transBuffet = F35EFM_Math.Clamp01(transBuffet) * 0.55;
		float qNorm = F35EFM_Math.Clamp01(q / 25000.0);
		float buffet01 = F35EFM_Math.Clamp01((sepBuffet * 0.85 + transBuffet) * (0.25 + 0.75 * qNorm));

		float t = m_fBuffetPhase;
		float bX = (Math.Sin(t * 23.0) * 0.6 + Math.Cos(t * 41.0) * 0.4) * buffet01;
		float bY = (Math.Sin(t * 19.0 + 1.1) * 0.5 + Math.Cos(t * 37.0) * 0.5) * buffet01;
		float bZ = (Math.Sin(t * 29.0 + 2.3) * 0.6 + Math.Cos(t * 47.0) * 0.4) * buffet01;
		float torqueAmp = qS * 0.0085;
		outBuffetTorqueBody = Vector(bX * torqueAmp, bY * torqueAmp * 0.65, bZ * torqueAmp * 1.15);

		// Visual/HUD signals
		m_fLastCL = clTotal;
		m_fLastCD = cdTotal;
		m_fLastCm = cmTotal;
		m_fLastBuffet01 = buffet01;
		m_fLastWingFlex01 = F35EFM_Math.Clamp01(liftN / 1100000.0);
		float transVapor = F35EFM_Math.Clamp01(1.0 - F35EFM_Math.Abs(mach - 0.99) / 0.07) * 0.9;
		float vortexVapor = F35EFM_Math.SmoothStep(16.0, 30.0, aDeg) * qNorm;
		m_fLastVapor01 = F35EFM_Math.Clamp01(F35EFM_Math.Max(transVapor, vortexVapor));
		m_vLastCameraShake = Vector(bX * 0.012, bY * 0.016, bZ * 0.008);
	}
}
