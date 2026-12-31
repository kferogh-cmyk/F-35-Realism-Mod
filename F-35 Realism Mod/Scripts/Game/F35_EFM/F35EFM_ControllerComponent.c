//! Clean-room F-35B EFM Layer 5: Main physics controller component.
//! Runs 100% of flight physics inside EOnSimulate (60 Hz) with 8x internal sub-stepping (480 Hz).
//! Enforces zero default damping, CCD, CG-offset ApplyForceAt + explicit gravity-offset torque,
//! and ZERO heap allocations inside EOnSimulate and all transitively called methods.

[ComponentEditorProps(category: "GameScripted/F35_EFM", description: "Clean-room Heatblur-fidelity F-35B External Flight Model controller")]
class F35EFM_ControllerComponentClass : ScriptComponentClass
{
}

class F35EFM_ControllerComponent : ScriptComponent
{
	static const int SUBSTEPS = 8;

	[Attribute(defvalue: "1", desc: "Start with engine running")]
	protected bool m_bStartEngineRunning;

	[Attribute(defvalue: "4200", desc: "Initial fuel load (kg, max 6123)")]
	protected float m_fInitialFuelKg;

	[Attribute(defvalue: "0.0", desc: "Initial atmospheric turbulence intensity (0..1)")]
	protected float m_fTurbulenceIntensity;

	// Pre-allocated subsystem instances (constructed once in OnPostInit)
	protected ref F35EFM_Atmosphere m_Atmosphere;
	protected ref F35EFM_AtmosphereSample m_AtmSample;
	protected ref F35EFM_AeroModel m_Aero;
	protected ref F35EFM_Propulsion m_Propulsion;
	protected ref F35EFM_MassBalance m_Mass;
	protected ref F35EFM_LandingGear m_Gear;
	protected ref F35EFM_Actuators m_Actuators;
	protected ref F35EFM_FBW m_FBW;

	// Pre-allocated runtime state containers
	protected ref F35EFM_PilotInput m_Input;
	protected ref F35EFM_AirdataState m_Air;
	protected ref F35EFM_ActuatorState m_ActState;
	protected ref F35EFM_DamageState m_Damage;
	protected ref F35EFM_SubstepForces m_Forces;
	protected ref F35EFM_TelemetryState m_Telemetry;

	protected Physics m_Physics;
	protected RplComponent m_RplComp;
	protected float m_fPrevAlphaRad;
	protected float m_fPrevBetaRad;
	protected vector m_vPrevVelWorld;
	protected bool m_bPhysicsConfigured;
	protected bool m_bExternalInputOverride;

	// Pre-allocated scratch buffers used inside EOnSimulate
	protected vector m_MatBuf[4];

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		m_Atmosphere = new F35EFM_Atmosphere();
		m_AtmSample = new F35EFM_AtmosphereSample();
		m_Aero = new F35EFM_AeroModel();
		m_Propulsion = new F35EFM_Propulsion();
		m_Mass = new F35EFM_MassBalance();
		m_Gear = new F35EFM_LandingGear();
		m_Actuators = new F35EFM_Actuators();
		m_FBW = new F35EFM_FBW();

		m_Input = new F35EFM_PilotInput();
		m_Air = new F35EFM_AirdataState();
		m_ActState = new F35EFM_ActuatorState();
		m_Damage = new F35EFM_DamageState();
		m_Forces = new F35EFM_SubstepForces();
		m_Telemetry = new F35EFM_TelemetryState();

		m_Input.Reset();
		m_Input.m_bEngineStart = m_bStartEngineRunning;
		m_Air.Reset();
		m_ActState.Reset();
		m_Damage.Reset();
		m_Forces.Clear();
		m_Telemetry.Reset();

		m_Atmosphere.SetTurbulence(m_fTurbulenceIntensity);
		m_Mass.SetTotalFuelKg(m_fInitialFuelKg);
		m_Propulsion.Reset(m_bStartEngineRunning);
		m_Gear.Reset(true);
		m_Actuators.Reset(0.0, 0.0);
		m_FBW.Reset();

		m_fPrevAlphaRad = 0.0;
		m_fPrevBetaRad = 0.0;
		m_vPrevVelWorld = vector.Zero;
		m_bPhysicsConfigured = false;
		m_bExternalInputOverride = false;

		m_RplComp = RplComponent.Cast(owner.FindComponent(RplComponent));

		SetEventMask(owner, EntityEvent.INIT | EntityEvent.SIMULATE);
	}

	override void EOnInit(IEntity owner)
	{
		super.EOnInit(owner);
		ConfigurePhysics(owner);
	}

	protected void ConfigurePhysics(IEntity owner)
	{
		if (!owner)
			return;
		m_Physics = owner.GetPhysics();
		if (!m_Physics)
			return;

		// Mandatory Enfusion invariants: zero engine damping + continuous collision detection
		m_Physics.SetDamping(0.0, 0.0);
		m_Physics.EnableCCD(0.5, 0.25);
		m_Physics.SetMass(m_Mass.m_fTotalMassKg);
		m_bPhysicsConfigured = true;
	}

	//! Reads pilot flight inputs from Enfusion InputManager (zero heap allocations).
	protected void PollPilotInput()
	{
		if (m_bExternalInputOverride)
			return;

		InputManager im = GetGame().GetInputManager();
		if (!im)
			return;

		im.ActivateContext("F35EFM_FlightContext");
		m_Input.m_fPitch = F35EFM_Math.Clamp(im.GetActionValue("F35EFM_Pitch"), -1.0, 1.0);
		m_Input.m_fRoll = F35EFM_Math.Clamp(im.GetActionValue("F35EFM_Roll"), -1.0, 1.0);
		m_Input.m_fYaw = F35EFM_Math.Clamp(im.GetActionValue("F35EFM_Yaw"), -1.0, 1.0);
		m_Input.m_fThrottle = F35EFM_Math.Clamp01(im.GetActionValue("F35EFM_Throttle"));
		m_Input.m_fBrake = F35EFM_Math.Clamp01(im.GetActionValue("F35EFM_Brake"));
		m_Input.m_fSpeedbrake = F35EFM_Math.Clamp01(im.GetActionValue("F35EFM_Speedbrake"));
		m_Input.m_fStovlNozzle = F35EFM_Math.Clamp01(im.GetActionValue("F35EFM_StovlNozzle"));
		m_Input.m_bTrimReset = im.GetActionValue("F35EFM_TrimReset") > 0.5;
	}

	override void EOnSimulate(IEntity owner, float timeSlice)
	{
		if (!owner || timeSlice <= 0.0)
			return;

		// Only the simulation owner runs flight physics in multiplayer
		if (m_RplComp && !m_RplComp.IsOwner())
			return;

		if (!m_bPhysicsConfigured || !m_Physics)
			ConfigurePhysics(owner);
		if (!m_Physics || !m_Physics.IsDynamic())
			return;

		float dtTotal = F35EFM_Math.Clamp(timeSlice, 0.0005, 0.05);
		PollPilotInput();

		owner.GetWorldTransform(m_MatBuf);
		vector posWorld = m_MatBuf[3];
		vector velWorld = m_Physics.GetVelocity();
		vector omegaWorld = m_Physics.GetAngularVelocity();
		vector omegaBody = F35EFM_Math.TransformDirToLocal(omegaWorld, m_MatBuf);
		vector velBody = F35EFM_Math.TransformDirToLocal(velWorld, m_MatBuf);

		BaseWorld world = owner.GetWorld();
		float groundY = 0.0;
		if (world)
			groundY = world.GetSurfaceY(posWorld[0], posWorld[2]);
		float altMSL = posWorld[1];
		float altAGL = F35EFM_Math.Max(altMSL - groundY, 0.0);

		// Compute instantaneous attitude angles (radians)
		vector fwd = m_MatBuf[2];
		vector right = m_MatBuf[0];
		float horiz = Math.Sqrt(fwd[0] * fwd[0] + fwd[2] * fwd[2]);
		float pitchRad = Math.Atan2(fwd[1], F35EFM_Math.Max(horiz, 1.0e-4));
		float headingRad = Math.Atan2(fwd[0], fwd[2]);
		float rollRad = Math.Atan2(-right[1], F35EFM_Math.Max(m_MatBuf[1][1], 1.0e-4));

		// Update load factor estimate from world acceleration
		vector accelWorld = (velWorld - m_vPrevVelWorld) * (1.0 / dtTotal);
		m_vPrevVelWorld = velWorld;
		vector accelBody = F35EFM_Math.TransformDirToLocal(accelWorld, m_MatBuf);
		vector gravBody = F35EFM_Math.TransformDirToLocal(Vector(0.0, -F35EFM_Math.GRAVITY, 0.0), m_MatBuf);
		vector specificForce = accelBody - gravBody;
		float nz = F35EFM_Math.Clamp(specificForce[1] / F35EFM_Math.GRAVITY, -6.0, 12.0);
		float ny = F35EFM_Math.Clamp(specificForce[0] / F35EFM_Math.GRAVITY, -5.0, 5.0);
		float nx = F35EFM_Math.Clamp(specificForce[2] / F35EFM_Math.GRAVITY, -5.0, 5.0);

		// Sample atmosphere once per 60 Hz frame
		m_Atmosphere.Sample(altMSL, m_AtmSample);
		vector windWorld = m_Atmosphere.ComputeWindWorld(posWorld, altAGL, dtTotal);
		vector windBody = F35EFM_Math.TransformDirToLocal(windWorld, m_MatBuf);

		// Accumulate forces/torques over N internal sub-steps (semi-implicit 480 Hz effective rate)
		float subDt = dtTotal / SUBSTEPS;
		vector accForceBody = vector.Zero;
		vector accTorqueBody = vector.Zero;

		for (int step = 0; step < SUBSTEPS; step++)
		{
			m_Air.m_fAltitudeMSL = altMSL;
			m_Air.m_fAltitudeAGL = altAGL;
			m_Air.m_vVelWorld = velWorld;
			m_Air.m_vVelBody = velBody;
			m_Air.m_vWindWorld = windWorld;
			m_Air.m_vWindBody = windBody;
			m_Air.m_vRelVelBody = velBody - windBody;
			m_Air.m_vOmegaBody = omegaBody;
			m_Air.m_vGravityBody = gravBody;
			m_Air.m_fRollRad = rollRad;
			m_Air.m_fPitchRad = pitchRad;
			m_Air.m_fHeadingRad = headingRad;
			m_Air.m_fNz = nz;
			m_Air.m_fNy = ny;
			m_Air.m_fNx = nx;

			vector aeroRates = F35EFM_Math.EnfusionOmegaToAeroRates(omegaBody);
			m_Air.m_fRollRateP = aeroRates[0];
			m_Air.m_fPitchRateQ = aeroRates[1];
			m_Air.m_fYawRateR = aeroRates[2];

			float alphaRad;
			float betaRad;
			float tasMs;
			F35EFM_Math.ComputeAlphaBeta(m_Air.m_vRelVelBody, alphaRad, betaRad, tasMs);
			m_Air.m_fAlphaRad = alphaRad;
			m_Air.m_fBetaRad = betaRad;
			m_Air.m_fAlphaDot = F35EFM_Math.Clamp((alphaRad - m_fPrevAlphaRad) / subDt, -6.0, 6.0);
			m_Air.m_fBetaDot = F35EFM_Math.Clamp((betaRad - m_fPrevBetaRad) / subDt, -6.0, 6.0);
			m_fPrevAlphaRad = alphaRad;
			m_fPrevBetaRad = betaRad;
			m_Air.m_fTAS = tasMs;

			float mach;
			float qbarPa;
			float qcPa;
			float easMs;
			float casMs;
			F35EFM_Atmosphere.ComputeAirspeedMetrics(tasMs, m_AtmSample, mach, qbarPa, qcPa, easMs, casMs);
			m_Air.m_fMach = mach;
			m_Air.m_fQbarPa = qbarPa;
			m_Air.m_fQcPa = qcPa;
			m_Air.m_fEAS = easMs;
			m_Air.m_fCAS = casMs;

			// 1. FBW CLAWs
			m_FBW.Step(m_Input, m_Air, m_Aero.m_Tables, m_Damage, m_Gear.m_bWeightOnWheels, subDt);

			// 2. Actuators & dual hydraulics
			m_Actuators.Step(
				m_FBW.m_fTailLCmdRad,
				m_FBW.m_fTailRCmdRad,
				m_FBW.m_fFlapLCmdRad,
				m_FBW.m_fFlapRCmdRad,
				m_FBW.m_fLefCmdRad,
				m_FBW.m_fRudLCmdRad,
				m_FBW.m_fRudRCmdRad,
				m_Input.m_fSpeedbrake,
				m_FBW.m_fNozzleCmdDeg,
				m_FBW.m_fLiftFanDoorCmd01,
				m_FBW.m_fLiftFanVaneCmdRad,
				m_Propulsion.m_State.m_fN2Pct,
				qbarPa,
				m_Damage,
				subDt,
				m_ActState
			);

			// 3. Hybrid multi-station aerodynamics + buffet
			m_Forces.Clear();
			m_Aero.Evaluate(
				m_Air,
				m_ActState,
				m_Damage,
				m_Mass.m_vCgLocal,
				m_Mass.m_fExternalStoreCD,
				m_Gear.m_fGearAnim01,
				subDt,
				m_Forces.m_vAeroForceBody,
				m_Forces.m_vAeroTorqueBody,
				m_Forces.m_vBuffetTorqueBody
			);

			// 4. F135-PW-600 + STOVL propulsion
			m_Propulsion.Step(
				m_Input.m_fThrottle,
				m_Input.m_bEngineStart,
				m_Mass.m_fTotalFuelKg,
				m_ActState.m_fNozzleDeg,
				m_ActState.m_fLiftFanDoor01,
				m_FBW.m_fRollPostCmd,
				m_FBW.m_fYawVaneCmdRad,
				m_FBW.m_fStovlBlend01,
				m_AtmSample,
				m_Air,
				m_Damage,
				m_Mass.m_vCgLocal,
				subDt,
				m_Forces.m_vPropForceBody,
				m_Forces.m_vPropTorqueBody
			);

			// 5. Fuel burn & dynamic mass/CG/inertia update
			m_Mass.BurnFuel(m_Propulsion.m_State.m_fFuelFlowKgS, m_Damage.m_fFuelLeakRateKgS, subDt);
			m_Mass.Recompute(m_Gear.m_fGearAnim01);

			// 6. Explicit CG-offset gravity torque: tau_cg = (r_cg - r_body) x (m * g_body)
			m_Forces.m_vCgGravityTorqueBody = m_Mass.ComputeGravityOffsetTorque(gravBody);

			// 7. Oleo-pneumatic landing gear
			m_Gear.Step(
				owner,
				world,
				m_MatBuf,
				velWorld,
				omegaBody,
				m_Mass.m_vCgLocal,
				m_Input.m_bGearDown,
				m_Input.m_fYaw,
				m_Input.m_fBrake,
				subDt,
				m_Forces.m_vGearForceBody,
				m_Forces.m_vGearTorqueBody
			);

			m_Forces.Combine();
			accForceBody = accForceBody + m_Forces.m_vTotalForceBody;
			accTorqueBody = accTorqueBody + m_Forces.m_vTotalTorqueBody;
		}

		// Average forces/torques over sub-steps and apply once to Enfusion rigid body
		float invSub = 1.0 / SUBSTEPS;
		vector avgForceBody = accForceBody * invSub;
		vector avgTorqueBody = accTorqueBody * invSub;

		if (F35EFM_Math.IsFiniteVec(avgForceBody) && F35EFM_Math.IsFiniteVec(avgTorqueBody))
		{
			vector forceWorld = F35EFM_Math.TransformDirToWorld(avgForceBody, m_MatBuf);
			vector torqueWorld = F35EFM_Math.TransformDirToWorld(avgTorqueBody, m_MatBuf);
			vector cgWorldPos = F35EFM_Math.TransformPointToWorld(m_Mass.m_vCgLocal, m_MatBuf);

			// Apply force at dynamic CG world position (Enfusion signature: force FIRST, world pos SECOND)
			m_Physics.SetMass(m_Mass.m_fTotalMassKg);
			m_Physics.ApplyForceAt(forceWorld, cgWorldPos);
			m_Physics.ApplyTorque(torqueWorld);
		}

		UpdateTelemetry();
	}

	protected void UpdateTelemetry()
	{
		F35EFM_TelemetryState t = m_Telemetry;
		t.m_fTASMs = m_Air.m_fTAS;
		t.m_fCASMs = m_Air.m_fCAS;
		t.m_fMach = m_Air.m_fMach;
		t.m_fAltitudeMSLM = m_Air.m_fAltitudeMSL;
		t.m_fAltitudeAGLM = m_Air.m_fAltitudeAGL;
		t.m_fAlphaDeg = m_Air.m_fAlphaRad * F35EFM_Math.RAD2DEG;
		t.m_fBetaDeg = m_Air.m_fBetaRad * F35EFM_Math.RAD2DEG;
		t.m_fNz = m_Air.m_fNz;
		t.m_fNy = m_Air.m_fNy;
		t.m_fRollDeg = m_Air.m_fRollRad * F35EFM_Math.RAD2DEG;
		t.m_fPitchDeg = m_Air.m_fPitchRad * F35EFM_Math.RAD2DEG;
		t.m_fHeadingDeg = m_Air.m_fHeadingRad * F35EFM_Math.RAD2DEG;
		t.m_fMassKg = m_Mass.m_fTotalMassKg;
		t.m_fFuelKg = m_Mass.m_fTotalFuelKg;
		t.m_vCgLocal = m_Mass.m_vCgLocal;
		t.m_fN1Pct = m_Propulsion.m_State.m_fN1Pct;
		t.m_fN2Pct = m_Propulsion.m_State.m_fN2Pct;
		t.m_fThrustN = m_Propulsion.m_State.m_fMainThrustN;
		t.m_fLiftFanThrustN = m_Propulsion.m_State.m_fLiftFanThrustN;
		t.m_fFuelFlowKgS = m_Propulsion.m_State.m_fFuelFlowKgS;
		t.m_bAfterburner = m_Propulsion.m_State.m_bAfterburner;
		t.m_bCompressorSurge = m_Propulsion.m_State.m_bCompressorSurge;
		t.m_fNozzleDeg = m_ActState.m_fNozzleDeg;
		t.m_fLiftFanDoor01 = m_ActState.m_fLiftFanDoor01;
		t.m_fStovlBlend01 = m_FBW.m_fStovlBlend01;
		t.m_fGearAnim01 = m_Gear.m_fGearAnim01;
		t.m_fGearCompNoseM = m_Gear.m_aStruts[0].m_fCompressionM;
		t.m_fGearCompLeftM = m_Gear.m_aStruts[1].m_fCompressionM;
		t.m_fGearCompRightM = m_Gear.m_aStruts[2].m_fCompressionM;
		t.m_fNoseSteerDeg = m_Gear.m_fNoseSteerRad * F35EFM_Math.RAD2DEG;
		t.m_bWeightOnWheels = m_Gear.m_bWeightOnWheels;
		t.m_fBuffet01 = m_Aero.m_fLastBuffet01;
		t.m_vCameraShake = m_Aero.m_vLastCameraShake;
		t.m_fWingFlex01 = m_Aero.m_fLastWingFlex01;
		t.m_fVapor01 = m_Aero.m_fLastVapor01;
		t.m_fTaileronLDeg = m_ActState.m_fTaileronLRad * F35EFM_Math.RAD2DEG;
		t.m_fTaileronRDeg = m_ActState.m_fTaileronRRad * F35EFM_Math.RAD2DEG;
		t.m_fFlaperonLDeg = m_ActState.m_fFlaperonLRad * F35EFM_Math.RAD2DEG;
		t.m_fFlaperonRDeg = m_ActState.m_fFlaperonRRad * F35EFM_Math.RAD2DEG;
		t.m_fLEFDeg = m_ActState.m_fLEFLRad * F35EFM_Math.RAD2DEG;
		t.m_fRudderLDeg = m_ActState.m_fRudderLRad * F35EFM_Math.RAD2DEG;
		t.m_fRudderRDeg = m_ActState.m_fRudderRRad * F35EFM_Math.RAD2DEG;
		t.m_fSpeedbrake01 = m_ActState.m_fSpeedbrake01;
		t.m_iClawMode = m_FBW.m_iClawMode;
		t.m_fHydAPressure01 = m_ActState.m_fHydAPressure01;
		t.m_fHydBPressure01 = m_ActState.m_fHydBPressure01;
		t.m_fCL = m_Aero.m_fLastCL;
		t.m_fCD = m_Aero.m_fLastCD;
		t.m_fCm = m_Aero.m_fLastCm;
	}

	// ------------------------------------------------------------------
	// Public Integration & Telemetry API
	// ------------------------------------------------------------------
	F35EFM_TelemetryState GetTelemetry()
	{
		return m_Telemetry;
	}

	F35EFM_DamageState GetDamageState()
	{
		return m_Damage;
	}

	void SetGearDown(bool down)
	{
		m_Input.m_bGearDown = down;
	}

	void SetStovlMode(bool enabled)
	{
		m_Input.m_bStovlMode = enabled;
	}

	void SetEngineStart(bool start)
	{
		m_Input.m_bEngineStart = start;
	}

	void SetStoreAttached(int stationIndex, bool attached, float massKg, float externalCD)
	{
		m_Mass.SetStoreAttached(stationIndex, attached, massKg, externalCD);
	}

	void SetWindWorld(vector windMs)
	{
		m_Atmosphere.SetWindWorld(windMs);
	}

	void SetTurbulence(float intensity01)
	{
		m_Atmosphere.SetTurbulence(intensity01);
	}

	void SetExternalInput(bool enabled, float pitch, float roll, float yaw, float throttle)
	{
		m_bExternalInputOverride = enabled;
		if (enabled)
		{
			m_Input.m_fPitch = F35EFM_Math.Clamp(pitch, -1.0, 1.0);
			m_Input.m_fRoll = F35EFM_Math.Clamp(roll, -1.0, 1.0);
			m_Input.m_fYaw = F35EFM_Math.Clamp(yaw, -1.0, 1.0);
			m_Input.m_fThrottle = F35EFM_Math.Clamp01(throttle);
		}
	}
}
