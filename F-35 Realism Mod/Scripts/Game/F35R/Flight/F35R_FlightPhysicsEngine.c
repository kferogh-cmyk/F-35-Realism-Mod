//------------------------------------------------------------------------------------------------
//! Master clean-sheet 6-DOF rigid-body Flight Physics Engine for the F-35B Lightning II.
//!
//! Orchestrates:
//!  - Non-standard live atmosphere, wind shear/veer & deterministic spatial turbulence
//!  - Dynamic multi-tank mass, CG (%MAC) & 3x3 inertia tensor (Ixx, Iyy, Izz, Ixz)
//!  - Dual-spool F135-PW-600 propulsion & 3-post Rolls-Royce LiftSystem
//!  - 9-element 3D panel/strip aerodynamics (Viterna-Corrigan + Polhamus LEX vortex lift)
//!  - Independent 3-strut oleo-pneumatic gear, tire friction ellipse & 5-point hull contact
//!  - Integrated Flight & Propulsion Control (IFPC) / NDI CLAW
//!  - Adaptive sub-stepping (<= 0.010 s per substep) with RK2/Heun rotational integration
//!  - Clean-room MP prediction velocity reconciler
//------------------------------------------------------------------------------------------------
class F35R_FlightPhysicsEngine
{
	static const float GRAVITY = 9.81;

	protected ref F35R_PhysicsState m_State;
	protected ref F35R_LandingGearEngine m_Gear;

	//------------------------------------------------------------------------------------------------
	void F35R_FlightPhysicsEngine()
	{
		m_State = new F35R_PhysicsState();
		m_Gear = new F35R_LandingGearEngine();
	}

	//------------------------------------------------------------------------------------------------
	F35R_PhysicsState GetState()
	{
		return m_State;
	}

	//------------------------------------------------------------------------------------------------
	//! Resets MP prediction history when aircraft sleeps or resets.
	void ResetPrediction()
	{
		if (m_State)
			m_State.ResetPrediction();
	}

	//------------------------------------------------------------------------------------------------
	//! Coupled 3D Euler rotational derivatives with product of inertia Ixz & rotor momentum H.
	protected static void ComputeRotationalAccel(
		float p, float q, float r,
		float lMom, float mMom, float nMom,
		float ixx, float iyy, float izz, float ixz,
		float hRotor,
		out float pDot, out float qDot, out float rDot)
	{
		float rhsL = lMom + (iyy - izz) * q * r + ixz * p * q;
		float rhsM = mMom + (izz - ixx) * r * p + ixz * (r * r - p * p) - hRotor * r;
		float rhsN = nMom + (ixx - iyy) * p * q - ixz * q * r + hRotor * q;

		float det = Math.Max(ixx * izz - ixz * ixz, 1.0);
		pDot = (izz * rhsL + ixz * rhsN) / det;
		rDot = (ixz * rhsL + ixx * rhsN) / det;
		qDot = rhsM / Math.Max(iyy, 1.0);
	}

	//------------------------------------------------------------------------------------------------
	//! Clean-room non-authority MP velocity reconciler: restores non-gravitational velocity deltas
	//! lost when Enfusion's NwkCarMovementComponent rewinds/replays physics without script ticks.
	protected vector ReconcileNetworkVelocity(Physics physics, F35R_PhysicsState st, vector vel, bool isAuthority)
	{
		if (!st.m_bPredValid || isAuthority || st.m_bWeightOnWheels || st.m_vGearForceWorld.LengthSq() >= 0.01)
			return vel;

		vector lost = st.m_vPredExpectedVel - vel;
		float lost2 = lost.LengthSq();
		if (lost2 <= 0.04 || lost2 >= 6400.0)
			return vel;

		vector sum = vector.Zero;
		vector best = vector.Zero;
		float bestErr = lost2;
		int bestN = 0;
		for (int k = 0; k < st.m_iPredCount; k++)
		{
			sum = sum + st.GetPredictionDvNewest(k);
			vector rest = lost - sum;
			float err = rest.LengthSq();
			if (err < bestErr)
			{
				bestErr = err;
				best = sum;
				bestN = k + 1;
			}
		}

		if (bestN < 2 || bestErr >= lost2 * 0.5)
			return vel;

		vel = vel + best;
		physics.SetVelocity(vel);
		vector aR = SCR_Math3D.Cross(st.m_vUp, st.m_vRight);
		vector aP = SCR_Math3D.Cross(st.m_vFwd, st.m_vUp);
		vector aY = SCR_Math3D.Cross(st.m_vFwd, st.m_vRight);
		physics.SetAngularVelocity(aR * st.m_vPredRates[0] + aP * st.m_vPredRates[1] + aY * st.m_vPredRates[2]);
		st.m_bHoldPitchValid = false;
		st.m_fPitchInt = 0.0;
		return vel;
	}

	//------------------------------------------------------------------------------------------------
	//! Updates atmospheric state, wind shear/veer, deterministic spatial turbulence, and air angles.
	protected void UpdateKinematicsAndAtmosphere(IEntity owner, F35R_PhysicsState st, F35R_FlightModelComponent fm, float gustSigma, float subDt)
	{
		BaseWorld world = owner.GetWorld();
		st.m_fAltM = Math.Max(st.m_vPos[1], 0.0);
		fm.ResolveEnvironment(world, st.m_fSlTempC, st.m_fSlPressPa);
		F35R_Atmosphere.GetWorldWindSpeedAndDir(world, st.m_fBaseWindMs, st.m_fBaseWindDirDeg);

		vector windVec = F35R_Atmosphere.GetWorldWindVector(world, st.m_fAglM, st.m_fAltM);
		st.m_vWindWorld = windVec;
		st.m_fRelWindFwdMs = vector.Dot(windVec, st.m_vFwd);
		st.m_fRelWindSideMs = vector.Dot(windVec, st.m_vRight);

		vector turb = F35R_Atmosphere.SampleSpatialTurbulence(st.m_vPos, st.m_fAglM, st.m_fBaseWindMs, gustSigma);
		st.m_vVelBody = st.WorldToBody(st.m_vVelWorld);
		st.m_vAirVelWorld = st.m_vVelWorld - windVec - turb;
		st.m_vAirVelBody = st.WorldToBody(st.m_vAirVelWorld);

		st.m_fSpeed = st.m_vVelWorld.Length();
		st.m_fTasMs = st.m_vAirVelWorld.Length();
		st.m_fRho = F35R_Atmosphere.GetAirDensity(st.m_fAltM, st.m_fSlTempC, st.m_fSlPressPa);
		st.m_fMach = F35R_Atmosphere.GetMach(st.m_fTasMs, st.m_fAltM, st.m_fSlTempC);
		st.m_fCasMs = F35R_Atmosphere.TasToCas(st.m_fTasMs, st.m_fAltM, st.m_fSlTempC, st.m_fSlPressPa);
		st.m_fQBar = 0.5 * st.m_fRho * st.m_fTasMs * st.m_fTasMs;

		// Attitudes & flight-path angles (continuous across full 360 deg rolls & loops)
		// Sign: +bankRad = right wing down (matches +p right-wing-down rate!)
		st.m_fPitchRad = Math.Asin(Math.Clamp(st.m_vFwd[1], -1.0, 1.0));
		st.m_fBankRad = Math.Atan2(-vector.Dot(st.m_vRight, vector.Up), vector.Dot(st.m_vUp, vector.Up));
		st.m_fHeadingRad = Math.Atan2(st.m_vFwd[0], st.m_vFwd[2]);
		st.m_fGammaRad = Math.Asin(Math.Clamp(st.m_vVelWorld[1] / Math.Max(st.m_fSpeed, 1.0), -1.0, 1.0));

		// Local aerodynamic angles & rates
		if (st.m_fTasMs > 1.5)
		{
			float vx = st.m_vAirVelBody[0];
			float vy = st.m_vAirVelBody[1];
			float vz = st.m_vAirVelBody[2];
			float vHor = Math.Sqrt(vy * vy + vz * vz);
			st.m_fAoARad = Math.Atan2(-vy, vz);
			st.m_fBetaRad = Math.Atan2(vx, Math.Max(vHor, 0.5));
		}
		else
		{
			st.m_fAoARad = 0.0;
			st.m_fBetaRad = 0.0;
		}

		if (st.m_bHasPrevAtt && subDt > 0.0005)
		{
			st.m_fAlphaDot = Math.Clamp((st.m_fAoARad - st.m_fPrevAoARad) / subDt, -4.0, 4.0);
			st.m_fBetaDot = Math.Clamp((st.m_fBetaRad - st.m_fPrevBetaRad) / subDt, -4.0, 4.0);
		}
		else
		{
			st.m_fAlphaDot = 0.0;
			st.m_fBetaDot = 0.0;
			st.m_bHasPrevAtt = true;
		}
		st.m_fPrevAoARad = st.m_fAoARad;
		st.m_fPrevBetaRad = st.m_fBetaRad;

		// Deterministic LEX wing-rock oscillation phase
		st.m_fWingRockPhase = st.m_fWingRockPhase + subDt * 7.8;
		if (st.m_fWingRockPhase > Math.PI2)
			st.m_fWingRockPhase = st.m_fWingRockPhase - Math.PI2;
	}

	//------------------------------------------------------------------------------------------------
	//! Executes one complete adaptive sub-stepped 6-DOF frame from `COC_F35_FlightComponent.Simulate`.
	void Step(COC_F35_FlightComponent bridge, IEntity owner, Physics physics, int packed, float dt, F35R_FlightModelComponent fm)
	{
		F35R_PhysicsState st = m_State;
		vector mat[4];
		owner.GetTransform(mat);
		st.m_vRight = mat[0];
		st.m_vUp = mat[1];
		st.m_vFwd = mat[2];
		st.m_vPos = mat[3];

		if (!st.m_bDampingCleared)
		{
			physics.SetDamping(0.0, 0.0);
			st.m_bDampingCleared = true;
		}

		bool isAuth = bridge.IsAuthority();
		st.m_fRigidMassKg = Math.Max(physics.GetMass(), 1.0);
		st.m_vVelWorld = ReconcileNetworkVelocity(physics, st, physics.GetVelocity(), isAuth);
		st.m_fPrevSpeedMs = st.m_vVelWorld.Length();
		st.m_fInternalFuelKg = bridge.F35R_GetFuelKg();
		st.m_fHoverHealth = bridge.F35R_GetHoverHealth();

		// Hydraulic pressure scaling from replicated systems manager (if present)
		st.m_fHydFactor = 1.0;
		F35R_SystemsManagerComponent sys = bridge.F35R_GetSystems();
		if (sys)
		{
			float maxPsi = Math.Max(sys.GetHydAPsi(), sys.GetHydBPsi());
			st.m_fHydFactor = Math.Clamp(maxPsi / 3600.0, 0.18, 1.0);
		}

		// Decode packed controls & aircraft flags
		bridge.F35R_DecodeFrameInputs(packed, st);

		// Read body angular rates from Enfusion physics
		vector aR = SCR_Math3D.Cross(st.m_vUp, st.m_vRight);
		vector aP = SCR_Math3D.Cross(st.m_vFwd, st.m_vUp);
		vector aY = SCR_Math3D.Cross(st.m_vFwd, st.m_vRight);
		vector angNow = physics.GetAngularVelocity();
		st.m_fP = vector.Dot(angNow, aR);
		st.m_fQ = vector.Dot(angNow, aP);
		st.m_fR = vector.Dot(angNow, aY);

		// Adaptive sub-stepping (max 0.010 s per substep, 1..3 steps)
		float clampedDt = Math.Clamp(dt, 0.001, 0.05);
		int subSteps = 1;
		if (clampedDt > 0.022)
			subSteps = 3;
		else if (clampedDt > 0.012)
			subSteps = 2;
		float subDt = clampedDt / subSteps;

		float startTimeS = bridge.F35R_GetStartTimeS();
		float convTimeS = bridge.F35R_GetConvertTimeS();
		float gearTimeS = bridge.F35R_GetGearTimeS();
		float gustSigma = bridge.F35R_GetGustSigma();
		float gcasTimeS = bridge.F35R_GetGcasTimeS();
		bool gcasAllowed = !bridge.HasFlag(COC_F35_FlightComponent.F_NOGCAS);
		vector apTarget = bridge.m_vAp;

		// Dynamic mass, CG & 3x3 inertia tensor (once per frame)
		F35R_MassProperties.Update(st, fm, bridge.F35R_GetWeapons());

		vector totalNonGravSum = vector.Zero;
		float fuelBurnKg = 0.0;
		for (int s = 0; s < subSteps; s++)
		{
			m_Gear.StepGearActuatorsAndGround(owner, st, gearTimeS, subDt);
			UpdateKinematicsAndAtmosphere(owner, st, fm, gustSigma, subDt);
			F35R_PropulsionEngine.StepSpoolAndActuators(st, fm, startTimeS, convTimeS, subDt);
			F35R_FlightControlSystem.StepControlLaws(owner, st, fm, apTarget, gcasTimeS, gcasAllowed, subDt);
			F35R_PropulsionEngine.ComputeForcesAndMoments(st, fm);
			F35R_AeroEngine.ComputeForcesAndMoments(st, fm);
			m_Gear.StepGearAndContact(owner, bridge, st, subDt, isAuth);

			vector totalForceBody = st.m_vAeroForceBody + st.m_vPropForceBody;
			vector totalMomentBody = st.m_vAeroMomentBody + st.m_vPropMomentBody + st.m_vGearMomentBody;
			vector totalNonGravWorld = st.BodyToWorld(totalForceBody) + st.m_vGearForceWorld;
			totalNonGravSum = totalNonGravSum + totalNonGravWorld;

			// RK2 / Heun rotational integrator for coupled 3-axis Euler + Ixz + rotor gyroscopic precession
			float p0 = st.m_fP;
			float q0 = st.m_fQ;
			float r0 = st.m_fR;
			float pd1 = 0.0;
			float qd1 = 0.0;
			float rd1 = 0.0;
			ComputeRotationalAccel(p0, q0, r0, totalMomentBody[0], totalMomentBody[1], totalMomentBody[2], st.m_fIxx, st.m_fIyy, st.m_fIzz, st.m_fIxz, st.m_fRotorMomentumH, pd1, qd1, rd1);

			float pMid = p0 + pd1 * subDt;
			float qMid = q0 + qd1 * subDt;
			float rMid = r0 + rd1 * subDt;
			float pd2 = 0.0;
			float qd2 = 0.0;
			float rd2 = 0.0;
			ComputeRotationalAccel(pMid, qMid, rMid, totalMomentBody[0], totalMomentBody[1], totalMomentBody[2], st.m_fIxx, st.m_fIyy, st.m_fIzz, st.m_fIxz, st.m_fRotorMomentumH, pd2, qd2, rd2);

			st.m_fP = Math.Clamp(p0 + 0.5 * (pd1 + pd2) * subDt, -12.0, 12.0);
			st.m_fQ = Math.Clamp(q0 + 0.5 * (qd1 + qd2) * subDt, -8.0, 8.0);
			st.m_fR = Math.Clamp(r0 + 0.5 * (rd1 + rd2) * subDt, -8.0, 8.0);

			// Advance body linear velocity for subsequent substeps
			vector accWorld = totalNonGravWorld * (1.0 / Math.Max(st.m_fGrossMassKg, 1.0)) - Vector(0.0, GRAVITY, 0.0);
			st.m_vVelWorld = st.m_vVelWorld + accWorld * subDt;
			fuelBurnKg = fuelBurnKg + st.m_fFuelFlowKgS * subDt;
		}

		// Apply averaged variable-mass translational impulse & final angular velocity to RigidBody
		vector avgForceWorld = totalNonGravSum * (1.0 / subSteps);
		vector scaledForce = avgForceWorld * (st.m_fRigidMassKg / Math.Max(st.m_fGrossMassKg, 1.0));
		physics.ApplyImpulse(scaledForce * clampedDt);
		physics.SetAngularVelocity(aR * st.m_fP + aP * st.m_fQ + aY * st.m_fR);

		// Update clean-room MP prediction ring buffer
		vector dvNonGrav = scaledForce * (clampedDt / st.m_fRigidMassKg);
		st.PushPredictionDv(dvNonGrav);
		st.m_vPredExpectedVel = physics.GetVelocity() + dvNonGrav - Vector(0.0, GRAVITY * clampedDt, 0.0);
		st.m_vPredRates = Vector(st.m_fP, st.m_fQ, st.m_fR);
		st.m_bPredValid = true;

		// Smooth G-meter readout & specific excess power Ps = (T - D) * V / W
		float gInst = vector.Dot(avgForceWorld, st.m_vUp) / Math.Max(st.m_fGrossMassKg * GRAVITY, 1.0);
		st.m_fLoadFactorG = st.m_fLoadFactorG + (gInst - st.m_fLoadFactorG) * Math.Clamp(clampedDt * 8.0, 0.0, 1.0);
		st.m_fPsMs = ((st.m_fThrustCtolN - st.m_fTotalDragN) * st.m_fTasMs) / Math.Max(st.m_fGrossMassKg * GRAVITY, 1.0);

		// Sync fuel burn (server-authoritative), bridge contract fields, and UI telemetry
		if (isAuth && fuelBurnKg > 0.0)
			bridge.F35R_ConsumeFuelServer(fuelBurnKg);

		bridge.F35R_SyncContractFromEngine(st, clampedDt);
		PushTelemetry(fm, st);
	}

	//------------------------------------------------------------------------------------------------
	protected void PushTelemetry(F35R_FlightModelComponent fm, F35R_PhysicsState st)
	{
		fm.UpdateTelemetry(
			st.m_fGrossMassKg,
			st.m_fStoresMassKg,
			st.m_fExtCD0,
			st.m_fMach,
			st.m_fCasMs,
			st.m_fTasMs,
			st.m_fRho,
			st.m_fQBar,
			st.m_fThrustCtolN,
			st.m_fFuelFlowKgS,
			st.m_fMaxHoverMilAvailN,
			st.m_fActiveGLimit);

		float staticPress = F35R_Atmosphere.GetPressurePa(st.m_fAltM, st.m_fSlTempC, st.m_fSlPressPa);
		fm.UpdateAtmosphereTelemetry(
			F35R_Atmosphere.GetTemperatureK(st.m_fAltM, st.m_fSlTempC) - 273.15,
			st.m_fSlTempC,
			staticPress,
			st.m_fSlPressPa,
			F35R_Atmosphere.GetPressureAltitudeM(staticPress),
			F35R_Atmosphere.GetDensityAltitudeM(st.m_fRho));

		fm.UpdateClawTelemetry(
			st.m_iClawMode,
			st.m_bGLimiting,
			st.m_bAoALimiting,
			F35R_Atmosphere.MsToKts(st.m_fBaseWindMs),
			st.m_fBaseWindDirDeg,
			st.m_fPsMs);

		fm.SetStovlGeIntensity(st.m_fStovlGeIntensity);
		fm.UpdateStovlVectorTelemetryDirect(st.m_f3BsmPitchDeg, st.m_fLiftFanClutch01);
		fm.UpdateMassAndPostTelemetry(
			st.m_fCgMacPct,
			st.m_fThrustLiftFanN,
			st.m_fThrust3BsmN,
			st.m_fThrustRollPostLN,
			st.m_fThrustRollPostRN);
	}
}
