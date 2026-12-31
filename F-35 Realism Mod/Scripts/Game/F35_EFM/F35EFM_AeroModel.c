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

	static const float L_TAIL = 4.10;     // Wing-to-tail downwash transport distance (m)

	ref F35EFM_AeroTables m_Tables;
	protected ref array<ref F35EFM_AeroPanel> m_aPanels;
	protected float m_fBuffetPhase;
	protected float m_fAlphaWingLagRad;
	protected bool m_bDownwashInit;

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
		Reset();
		BuildPanels();
	}

	void Reset()
	{
		m_fBuffetPhase = 0.0;
		m_fAlphaWingLagRad = 0.0;
		m_bDownwashInit = false;
		m_fLastCL = 0.0;
		m_fLastCD = 0.0;
		m_fLastCm = 0.0;
		m_fLastBuffet01 = 0.0;
		m_fLastWingFlex01 = 0.0;
		m_fLastVapor01 = 0.0;
		m_vLastCameraShake = vector.Zero;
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
		F35EFM_MassBalance mass,
		float gearAnim01,
		float dt,
		out vector outForceBody,
		out vector outTorqueBody,
		out vector outBuffetTorqueBody
	)
	{
		ApplyDamageState(dmg);
		m_fBuffetPhase += dt;

		vector cgLocal = mass.m_vCgLocal;
		float v = F35EFM_Math.Max(air.m_fTAS, 0.0);
		float q = air.m_fQbarPa;
		if (v < 1.0 || q < 0.5)
		{
			outForceBody = vector.Zero;
			outTorqueBody = vector.Zero;
			outBuffetTorqueBody = vector.Zero;
			m_fAlphaWingLagRad = air.m_fAlphaRad;
			m_bDownwashInit = true;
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

		// 1st-order wing-to-tail downwash transport lag (tau = l_tail / max(V_tas, 15.0))
		float tauDw = L_TAIL / F35EFM_Math.Max(v, 15.0);
		if (!m_bDownwashInit)
		{
			m_fAlphaWingLagRad = air.m_fAlphaRad;
			m_bDownwashInit = true;
		}
		else
		{
			float dwAlpha = F35EFM_Math.Clamp01(dt / (tauDw + dt));
			m_fAlphaWingLagRad = m_fAlphaWingLagRad + (air.m_fAlphaRad - m_fAlphaWingLagRad) * dwAlpha;
		}
		float dEpsDa = 0.38 * (1.0 - 0.55 * F35EFM_Math.SmoothStep(28.0, 55.0, F35EFM_Math.Abs(aDeg)));
		float deltaAlphaDownwash = dEpsDa * (air.m_fAlphaRad - m_fAlphaWingLagRad);

		// High-q aeroelastic control effectiveness roll-off
		float ctrlEff = m_Tables.m_CtrlEffQ.Sample(q, mach);

		// Whole-airframe baseline LUTs
		float clBase = m_Tables.m_CLBase.Sample(aDeg, mach);
		float clVortex = m_Tables.m_CLVortex.Sample(aDeg);
		float cdBase = m_Tables.m_CDBase.Sample(aDeg, mach);
		float cmBase = m_Tables.m_CmBase.Sample(aDeg, mach);
		float xacShift = m_Tables.m_XacShiftM.Sample(mach);

		// Ground effect (Wieselsberger induced-drag reduction & lift increase within ~1 wingspan)
		float geFactor = 0.0;
		if (air.m_fAltitudeAGL < bSpan * 1.1)
			geFactor = F35EFM_Math.Clamp01(1.0 - F35EFM_Math.SmoothStep(0.10, 1.05, F35EFM_Math.Clamp(air.m_fAltitudeAGL / bSpan, 0.08, 2.5)));

		// Control surface averages (radians)
		float tailSym = 0.5 * (act.m_fTaileronLRad + act.m_fTaileronRRad);     // + = trailing edge down (nose down)
		float flapSym = 0.5 * (act.m_fFlaperonLRad + act.m_fFlaperonRRad);     // + = TE down (+lift)
		float rudSym = 0.5 * (act.m_fRudderLRad + act.m_fRudderRRad);          // + = TE left (nose right)

		// Wing health asymmetry affects total lift & drag
		float wingL = 0.5 * (m_aPanels[P_WING_L_IN].m_fHealth + m_aPanels[P_WING_L_OUT].m_fHealth);
		float wingR = 0.5 * (m_aPanels[P_WING_R_IN].m_fHealth + m_aPanels[P_WING_R_OUT].m_fHealth);
		float wingSymHealth = 0.5 * (wingL + wingR);
		float tailSymHealth = 0.5 * (m_aPanels[P_TAIL_L].m_fHealth + m_aPanels[P_TAIL_R].m_fHealth);
		float finSymHealth = 0.5 * (m_aPanels[P_FIN_L].m_fHealth + m_aPanels[P_FIN_R].m_fHealth);

		// LEF improves lift slightly and reduces separation drag at high AoA
		float lefBenefit = F35EFM_Math.Clamp01((0.5 * (act.m_fLEFLRad + act.m_fLEFRRad) * F35EFM_Math.RAD2DEG) / 28.0);
		float clTotal = (clBase + clVortex + 0.36 * flapSym * ctrlEff + 0.24 * tailSym * ctrlEff + 0.08 * lefBenefit) * (1.0 + 0.14 * geFactor) * wingSymHealth;

		// Induced + parasitic + speedbrake + gear + damage drag (external stores applied per pylon station below)
		float cdTotal = (cdBase * (1.0 - 0.28 * geFactor)) * (1.0 - 0.06 * lefBenefit * F35EFM_Math.SmoothStep(10.0, 30.0, F35EFM_Math.Abs(aDeg)))
			+ 0.018 * (tailSym * tailSym) + 0.025 * F35EFM_Math.Abs(flapSym)
			+ 0.026 * gearAnim01 + 0.082 * act.m_fSpeedbrake01 + 0.042 * act.m_fLiftFanDoor01
			+ 0.055 * (1.0 - wingSymHealth) + 0.020 * (1.0 - tailSymHealth);
		cdTotal = F35EFM_Math.Max(cdTotal, 0.014);

		// Lateral-directional baseline coefficient
		float cyBeta = m_Tables.m_CYBeta.Sample(bDeg, aDeg) * finSymHealth;

		// Mach tuck + taileron pitching moment contribution (exact 3D CG-offset aero moment added below)
		float cmTotal = cmBase - 0.042 * clBase * (xacShift / 0.66) - 0.92 * tailSym * ctrlEff * tailSymHealth;

		// Lift Fan dorsal door + jet-plume crossflow pitch-up moment during transition
		float casKtAero = air.m_fCAS * F35EFM_Math.MS_TO_KT;
		float xflowAero = F35EFM_Math.SmoothStep(20.0, 60.0, casKtAero) * (1.0 - F35EFM_Math.SmoothStep(110.0, 175.0, casKtAero));
		float sinNozAero = F35EFM_Math.Clamp01(Math.Sin(F35EFM_Math.Clamp(act.m_fNozzleDeg, 0.0, 95.0) * F35EFM_Math.DEG2RAD));
		cmTotal += (0.025 + 0.022 * sinNozAero * xflowAero) * act.m_fLiftFanDoor01;

		// Non-dimensional angular rates & control/damping moments (aerospace sign convention: L rwd+, M nu+, N nr+)
		float clMomentTotal;
		float cnTotal;
		EvaluateControlAndDampingMoments(air, act, ctrlEff, clTotal, deltaAlphaDownwash, cmTotal, clMomentTotal, cnTotal);

		// Discrete multi-station panel differential contributions (local velocity V_cm + omega x r + tail downwash lag)
		vector panelTorque;
		EvaluatePanelDifferential(air, cgLocal, deltaAlphaDownwash, q, v, panelTorque);

		// Per-station external weapon store drag & interference forces at physical pylon offsets
		vector storeForceBody;
		vector storeTorqueBody;
		EvaluateStoreForces(air, mass, clBase, q, v, storeForceBody, storeTorqueBody);

		// Rotate whole-airframe wind-axes Lift/Drag into Enfusion body frame (+Y up, +Z fwd)
		float liftN = qS * clTotal;
		float dragN = qS * cdTotal;
		float sideN = qS * (cyBeta + 0.14 * rudSym * ctrlEff * finSymHealth);

		float sinA = Math.Sin(air.m_fAlphaRad);
		float cosA = Math.Cos(air.m_fAlphaRad);
		vector wholeAeroForceBody = Vector(sideN, liftN * cosA + dragN * sinA, liftN * sinA - dragN * cosA);
		outForceBody = wholeAeroForceBody + storeForceBody;

		// Exact 3D CG-offset aerodynamic moment around dynamic CG
		vector cgAeroTorque = F35EFM_Math.VectorCross(cgLocal * -1.0, wholeAeroForceBody);

		// Convert aerospace moments (L, M, N) to Enfusion body torque (-M, +N, -L)
		vector baseTorque = F35EFM_Math.AeroMomentsToEnfusionTorque(
			qS * bSpan * clMomentTotal,
			qS * cBar * cmTotal,
			qS * bSpan * cnTotal
		);
		outTorqueBody = baseTorque + panelTorque + cgAeroTorque + storeTorqueBody;

		// Aeroelastic buffet & visual/HUD signals
		EvaluateBuffetAndOutputs(aDeg, mach, q, qS, clTotal, cdTotal + mass.m_fExternalStoreCD, cmTotal, liftN, outBuffetTorqueBody);
	}

	protected void EvaluateControlAndDampingMoments(
		F35EFM_AirdataState air,
		F35EFM_ActuatorState act,
		float ctrlEff,
		float clTotal,
		float deltaAlphaDownwash,
		inout float cmTotal,
		out float clMomentTotal,
		out float cnTotal
	)
	{
		float v = F35EFM_Math.Max(air.m_fTAS, 1.0);
		float aDeg = air.m_fAlphaRad * F35EFM_Math.RAD2DEG;
		float bDeg = air.m_fBetaRad * F35EFM_Math.RAD2DEG;
		float bSpan = F35EFM_AeroTables.B_SPAN;
		float cBar = F35EFM_AeroTables.C_BAR;

		float tailDiff = 0.5 * (act.m_fTaileronRRad - act.m_fTaileronLRad);
		float flapDiff = 0.5 * (act.m_fFlaperonRRad - act.m_fFlaperonLRad);
		float rudSym = 0.5 * (act.m_fRudderLRad + act.m_fRudderRRad);

		float wingL = 0.5 * (m_aPanels[P_WING_L_IN].m_fHealth + m_aPanels[P_WING_L_OUT].m_fHealth);
		float wingR = 0.5 * (m_aPanels[P_WING_R_IN].m_fHealth + m_aPanels[P_WING_R_OUT].m_fHealth);
		float wingSymHealth = 0.5 * (wingL + wingR);
		float tailSymHealth = 0.5 * (m_aPanels[P_TAIL_L].m_fHealth + m_aPanels[P_TAIL_R].m_fHealth);
		float finSymHealth = 0.5 * (m_aPanels[P_FIN_L].m_fHealth + m_aPanels[P_FIN_R].m_fHealth);

		float clBeta = m_Tables.m_ClBeta.Sample(bDeg, aDeg);
		float cnBeta = m_Tables.m_CnBeta.Sample(bDeg, aDeg) * finSymHealth;

		float pHat = F35EFM_Math.Clamp(air.m_fRollRateP * bSpan / (2.0 * v), -0.8, 0.8);
		float qHat = F35EFM_Math.Clamp(air.m_fPitchRateQ * cBar / (2.0 * v), -0.8, 0.8);
		float rHat = F35EFM_Math.Clamp(air.m_fYawRateR * bSpan / (2.0 * v), -0.8, 0.8);
		float aDotHat = F35EFM_Math.Clamp(air.m_fAlphaDot * cBar / (2.0 * v), -0.5, 0.5);

		float clAil = -0.145 * flapDiff * ctrlEff * wingSymHealth;
		float clTailDiff = -0.068 * tailDiff * ctrlEff * tailSymHealth;
		float clRud = 0.018 * rudSym * ctrlEff * finSymHealth;
		float clRollDmg = 0.16 * clTotal * (wingL - wingR);
		float clDamp = -0.46 * pHat + (0.095 + 0.12 * F35EFM_Math.Clamp01(aDeg / 35.0)) * rHat;
		clMomentTotal = clBeta + clAil + clTailDiff + clRud + clRollDmg + clDamp;

		cmTotal += -8.2 * qHat - 1.65 * deltaAlphaDownwash * tailSymHealth - 0.6 * aDotHat;

		// Adverse yaw scales with AoA (natural wing drag differential) + rudder control
		float cnRud = 0.088 * rudSym * ctrlEff * finSymHealth;
		float cnAdvYaw = (-0.018 - 0.045 * F35EFM_Math.Clamp01(aDeg / 35.0)) * (flapDiff + 0.3 * tailDiff);
		float cnDamp = -0.26 * rHat - 0.032 * pHat;
		cnTotal = cnBeta + cnRud + cnAdvYaw + cnDamp;
	}

	protected void EvaluatePanelDifferential(
		F35EFM_AirdataState air,
		vector cgLocal,
		float deltaAlphaDownwash,
		float q,
		float v,
		out vector outPanelTorque
	)
	{
		float panelRollTorque = 0.0;
		float panelYawTorque = 0.0;
		float panelPitchTorque = 0.0;
		float rhoOver2 = q / (v * v);
		float sA = Math.Sin(air.m_fAlphaRad);
		float cA = Math.Cos(air.m_fAlphaRad);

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
			if (pi == P_TAIL_L || pi == P_TAIL_R)
			{
				aLocRad += deltaAlphaDownwash;
				dAlpha += deltaAlphaDownwash;
			}
			float aLocDeg = aLocRad * F35EFM_Math.RAD2DEG;
			float stallFactor = 1.0 - F35EFM_Math.SmoothStep(panel.m_fStallDeg, panel.m_fStallDeg + 18.0, F35EFM_Math.Abs(aLocDeg));
			// Post-stall slope inversion drives emergent spin autorotation when one wing stalls deeper
			float dClSlope = F35EFM_Math.Lerp(-1.1, 3.6, stallFactor);
			float dCl = dClSlope * dAlpha * panel.m_fLiftScale * panel.m_fHealth;
			float qPanelArea = rhoOver2 * vLoc * vLoc * (F35EFM_AeroTables.S_REF * panel.m_fAreaFrac);
			float dLiftN = qPanelArea * dCl * 0.42;
			float dDragN = qPanelArea * F35EFM_Math.Abs(dCl) * 0.22 * (1.2 - stallFactor);

			// Apply incremental force at panel lever arm (Enfusion body frame: +X right, +Y up, +Z fwd)
			vector dfBody = Vector(0.0, dLiftN * cA + dDragN * sA, dLiftN * sA - dDragN * cA);
			vector dTau = F35EFM_Math.VectorCross(rRel, dfBody);
			panelPitchTorque += dTau[0];
			panelYawTorque += dTau[1];
			panelRollTorque += dTau[2];
		}

		outPanelTorque = Vector(panelPitchTorque, panelYawTorque, panelRollTorque);
	}

	//! Applies each external store station's drag and interference forces at its physical pylon offset
	//! so asymmetric loads generate real yaw, roll, and pitch moments.
	protected void EvaluateStoreForces(
		F35EFM_AirdataState air,
		F35EFM_MassBalance mass,
		float clBase,
		float q,
		float v,
		out vector outStoreForceBody,
		out vector outStoreTorqueBody
	)
	{
		outStoreForceBody = vector.Zero;
		outStoreTorqueBody = vector.Zero;

		float rhoOver2 = q / (v * v);
		float sA = Math.Sin(air.m_fAlphaRad);
		float cA = Math.Cos(air.m_fAlphaRad);
		float machWave = 1.0 + 0.85 * F35EFM_Math.SmoothStep(0.85, 1.15, air.m_fMach);
		int count = mass.GetStoreCount();

		for (int s = 0; s < count; s++)
		{
			F35EFM_StoreStation st = mass.GetStore(s);
			if (!st || !st.m_bAttached || st.m_bInBay || st.m_fExternalCD <= 0.0)
				continue;

			vector rRel = st.m_vPosBody - mass.m_vCgLocal;
			vector vLoc = air.m_vRelVelBody + F35EFM_Math.VectorCross(air.m_vOmegaBody, rRel);
			float vLocSq = F35EFM_Math.VectorLenSq(vLoc);
			if (vLocSq < 1.0)
				continue;

			float vLocMag = Math.Sqrt(vLocSq);
			vector vDir = vLoc * (1.0 / vLocMag);
			float qLoc = rhoOver2 * vLocSq;
			float qSStore = qLoc * F35EFM_AeroTables.S_REF * st.m_fExternalCD;

			float dragN = qSStore * machWave;
			float liftInterfN = -qSStore * (0.45 + 0.90 * F35EFM_Math.Clamp(clBase, -1.0, 1.5));
			float sideInterfN = -qSStore * 1.6 * air.m_fBetaRad;

			vector fStore = vDir * (-dragN) + Vector(sideInterfN, liftInterfN * cA, liftInterfN * sA);
			outStoreForceBody = outStoreForceBody + fStore;
			outStoreTorqueBody = outStoreTorqueBody + F35EFM_Math.VectorCross(rRel, fStore);
		}
	}

	protected void EvaluateBuffetAndOutputs(
		float aDeg,
		float mach,
		float q,
		float qS,
		float clTotal,
		float cdTotal,
		float cmTotal,
		float liftN,
		out vector outBuffetTorqueBody
	)
	{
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
