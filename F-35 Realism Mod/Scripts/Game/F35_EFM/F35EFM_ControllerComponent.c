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

	[Attribute(defvalue: "1", desc: "Start with landing gear down")]
	protected bool m_bSpawnGearDown;

	[Attribute(defvalue: "1", desc: "Start with parking brake engaged")]
	protected bool m_bSpawnParkingBrake;

	[Attribute(defvalue: "2600", desc: "Initial fuel load (kg, max 6123; 2600 kg is hover-capable combat VL load)")]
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

	protected RplComponent m_RplComp;
	protected BaseCompartmentManagerComponent m_CompartmentMgr;
	protected bool m_bHydBIsolated;
	protected int m_iStovlIfpcMode; // 1=Wingborne, 2=Doors/Clutch Pre-pos, 3=Clutch/IGV Spool, 4=Jetborne Lock
	protected SCR_DamageManagerComponent m_DmgMgr;
	protected float m_fOverGTimerS;
	protected float m_fOverSpeedTimerS;
	protected float m_fOverEgtTimerS;
	protected float m_fPrevHealthScaled;
	protected bool m_bAirframeBurning;
	protected bool m_bPrevWoWDmg;
	protected float m_fPrevAlphaRad;
	protected float m_fPrevBetaRad;
	protected float m_fFiltNx;
	protected float m_fFiltNy;
	protected float m_fFiltNz;
	protected bool m_bPhysicsConfigured;
	protected bool m_bExternalInputOverride;
	protected bool m_bParkingBrakeCmd;
	protected bool m_bStarterInhibit;
	protected float m_fManualSpeedbrake01;
	protected bool m_bPrevGearKey;
	protected bool m_bPrevStovlKey;
	protected bool m_bPrevEngineKey;
	protected float m_fKbThrottle01;
	protected bool m_bWeaponFireCmd;
	protected bool m_bWeaponCycleEdge;
	protected bool m_bCountermeasureEdge;
	protected bool m_bStoreJettisonEdge;
	protected bool m_bPrevWeapCycleKey;
	protected bool m_bPrevCmKey;
	protected bool m_bPrevJettKey;

	// Pre-allocated scratch buffers used inside EOnSimulate & GetPilotEntity
	protected vector m_MatBuf[4];
	protected vector m_ShadowMat[4];
	protected ref array<BaseCompartmentSlot> m_aCompartments = {};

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
		m_Input.m_bGearDown = m_bSpawnGearDown;
		m_Input.m_bParkingBrake = m_bSpawnParkingBrake;
		m_bParkingBrakeCmd = m_bSpawnParkingBrake;
		m_bStarterInhibit = false;
		m_fManualSpeedbrake01 = 0.0;
		m_bPrevGearKey = false;
		m_bPrevStovlKey = false;
		m_bPrevEngineKey = false;
		m_fKbThrottle01 = 0.0;
		m_bWeaponFireCmd = false;
		m_bWeaponCycleEdge = false;
		m_bCountermeasureEdge = false;
		m_bStoreJettisonEdge = false;
		m_bPrevWeapCycleKey = false;
		m_bPrevCmKey = false;
		m_bPrevJettKey = false;
		m_Air.Reset();
		m_ActState.Reset();
		m_Damage.Reset();
		m_Forces.Clear();
		m_Telemetry.Reset();

		m_Atmosphere.SetTurbulence(m_fTurbulenceIntensity);
		m_Mass.SetTotalFuelKg(m_fInitialFuelKg);
		m_Propulsion.Reset(m_bStartEngineRunning);
		m_Gear.Reset(m_bSpawnGearDown);
		m_Actuators.Reset(0.0, 0.0);
		m_FBW.Reset();

		m_fPrevAlphaRad = 0.0;
		m_fPrevBetaRad = 0.0;
		m_fFiltNx = 0.0;
		m_fFiltNy = 0.0;
		m_fFiltNz = 1.0;
		m_bPhysicsConfigured = false;
		m_bExternalInputOverride = false;
		m_bHydBIsolated = false;
		m_iStovlIfpcMode = 1;
		m_fOverGTimerS = 0.0;
		m_fOverSpeedTimerS = 0.0;
		m_fOverEgtTimerS = 0.0;
		m_fPrevHealthScaled = 1.0;
		m_bAirframeBurning = false;
		m_bPrevWoWDmg = false;
		m_DmgMgr = SCR_DamageManagerComponent.Cast(owner.FindComponent(SCR_DamageManagerComponent));

		m_RplComp = RplComponent.Cast(owner.FindComponent(RplComponent));
		m_CompartmentMgr = BaseCompartmentManagerComponent.Cast(owner.FindComponent(BaseCompartmentManagerComponent));

		SetEventMask(owner, EntityEvent.INIT | EntityEvent.FRAME | EntityEvent.SIMULATE);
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
		Physics physics = owner.GetPhysics();
		if (!physics)
			return;

		// Mandatory Enfusion invariants: zero engine damping + continuous collision detection + dynamic inertia
		physics.SetDamping(0.0, 0.0);
		physics.EnableCCD(0.5, 0.25);
		physics.SetMass(m_Mass.m_fTotalMassKg);
		physics.SetInertiaTensorV(Vector(m_Mass.m_fIxx, m_Mass.m_fIyy, m_Mass.m_fIzz));
		m_bPhysicsConfigured = true;
	}

	//! Reads pilot flight inputs from Enfusion InputManager (zero heap allocations).
	protected void PollPilotInput(float dt)
	{
		if (m_bExternalInputOverride || System.IsConsoleApp())
			return;
		if (!IsLocalPlayerPilot())
			return;

		InputManager im = GetGame().GetInputManager();
		if (!im)
			return;

		im.ActivateContext("F35EFM_FlightContext");
		m_Input.m_fPitch = F35EFM_Math.Clamp(im.GetActionValue("F35EFM_Pitch"), -1.0, 1.0);
		m_Input.m_fRoll = F35EFM_Math.Clamp(im.GetActionValue("F35EFM_Roll"), -1.0, 1.0);
		m_Input.m_fYaw = F35EFM_Math.Clamp(im.GetActionValue("F35EFM_Yaw"), -1.0, 1.0);

		float analogThr = F35EFM_Math.Clamp01(im.GetActionValue("F35EFM_Throttle"));
		float thrInc = im.GetActionValue("F35EFM_ThrottleInc");
		float thrDec = im.GetActionValue("F35EFM_ThrottleDec");
		if (thrInc > 0.5 || thrDec > 0.5)
		{
			m_fKbThrottle01 = F35EFM_Math.Clamp01(m_fKbThrottle01 + (thrInc - thrDec) * 0.55 * dt);
			m_Input.m_fThrottle = m_fKbThrottle01;
		}
		else if (analogThr > 0.01)
		{
			m_fKbThrottle01 = analogThr;
			m_Input.m_fThrottle = analogThr;
		}
		else
		{
			m_Input.m_fThrottle = m_fKbThrottle01;
		}

		float rawBrake = F35EFM_Math.Clamp01(im.GetActionValue("F35EFM_Brake"));
		if (m_bParkingBrakeCmd)
		{
			m_Input.m_fBrake = 1.0;
			m_Input.m_bParkingBrake = true;
		}
		else
		{
			m_Input.m_fBrake = rawBrake;
			m_Input.m_bParkingBrake = false;
		}

		float rawSpdBrk = F35EFM_Math.Clamp01(im.GetActionValue("F35EFM_Speedbrake"));
		m_Input.m_fSpeedbrake = F35EFM_Math.Max(rawSpdBrk, m_fManualSpeedbrake01);
		m_Input.m_fStovlNozzle = F35EFM_Math.Clamp01(im.GetActionValue("F35EFM_StovlNozzle"));
		m_Input.m_bTrimReset = im.GetActionValue("F35EFM_TrimReset") > 0.5;

		bool gearKey = im.GetActionValue("F35EFM_GearToggle") > 0.5;
		if (gearKey && !m_bPrevGearKey)
		{
			if (!m_Gear.m_bWeightOnWheels || !m_Input.m_bGearDown)
				m_Input.m_bGearDown = !m_Input.m_bGearDown;
		}
		m_bPrevGearKey = gearKey;

		bool stovlKey = im.GetActionValue("F35EFM_StovlToggle") > 0.5;
		if (stovlKey && !m_bPrevStovlKey)
		{
			if (m_Input.m_bStovlMode || m_Air.m_fCAS * F35EFM_Math.MS_TO_KT <= 250.0)
				m_Input.m_bStovlMode = !m_Input.m_bStovlMode;
		}
		m_bPrevStovlKey = stovlKey;

		bool engKey = im.GetActionValue("F35EFM_EngineToggle") > 0.5;
		if (engKey && !m_bPrevEngineKey)
		{
			if (m_Input.m_bEngineStart)
				m_Input.m_bEngineStart = false;
			else if (!m_bStarterInhibit || !m_Gear.m_bWeightOnWheels)
				m_Input.m_bEngineStart = true;
		}
		m_bPrevEngineKey = engKey;

		m_bWeaponFireCmd = im.GetActionValue("F35EFM_WeaponFire") > 0.5;
		bool wcKey = im.GetActionValue("F35EFM_WeaponCycle") > 0.5;
		m_bWeaponCycleEdge = wcKey && !m_bPrevWeapCycleKey;
		m_bPrevWeapCycleKey = wcKey;

		bool cmKey = im.GetActionValue("F35EFM_Countermeasure") > 0.5;
		m_bCountermeasureEdge = cmKey && !m_bPrevCmKey;
		m_bPrevCmKey = cmKey;

		bool jettKey = im.GetActionValue("F35EFM_StoreJettison") > 0.5;
		m_bStoreJettisonEdge = jettKey && !m_bPrevJettKey;
		m_bPrevJettKey = jettKey;
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!owner)
			return;
		float dt = F35EFM_Math.Clamp(timeSlice, 0.0, 0.1);
		PollPilotInput(dt);
	}

	override void EOnSimulate(IEntity owner, float timeSlice)
	{
		if (!owner || timeSlice <= 0.0)
			return;

		// Only the simulation owner runs flight physics in multiplayer
		if (m_RplComp && !m_RplComp.IsOwner())
			return;

		Physics physics = owner.GetPhysics();
		if (!m_bPhysicsConfigured)
			ConfigurePhysics(owner);
		if (!physics || !physics.IsDynamic())
			return;

		float dtTotal = F35EFM_Math.Clamp(timeSlice, 0.0005, 0.05);

		owner.GetWorldTransform(m_MatBuf);
		F35EFM_Math.CopyTransform(m_MatBuf, m_ShadowMat);
		vector velWorld0 = physics.GetVelocity();
		vector omegaWorld0 = physics.GetAngularVelocity();
		vector shadowVelWorld = velWorld0;
		vector shadowOmegaBody = F35EFM_Math.TransformDirToLocal(omegaWorld0, m_ShadowMat);
		vector gravWorld = Vector(0.0, -F35EFM_Math.GRAVITY, 0.0);

		BaseWorld world = owner.GetWorld();
		float groundY = 0.0;
		if (world)
			groundY = world.GetSurfaceY(m_ShadowMat[3][0], m_ShadowMat[3][2]);
		float altMSL0 = m_ShadowMat[3][1];
		float altAGL0 = F35EFM_Math.Max(altMSL0 - groundY, 0.0);

		// Sample atmosphere & wind once per 60 Hz frame
		m_Atmosphere.Sample(altMSL0, m_AtmSample);
		vector windWorld = m_Atmosphere.ComputeWindWorld(m_ShadowMat[3], altAGL0, dtTotal);

		// Query landing gear ground contacts ONCE per 60 Hz frame (3 raycasts total instead of 24)
		m_Gear.QueryGroundContacts(owner, world, m_ShadowMat, dtTotal, m_Input.m_bGearDown);

		// True 480 Hz shadow-kinematic sub-stepping loop (semi-implicit Euler with full 3x3 inertia coupling)
		float subDt = dtTotal / SUBSTEPS;
		float filtAlpha = F35EFM_Math.Clamp01(subDt / (0.006 + subDt));

		for (int step = 0; step < SUBSTEPS; step++)
		{
			vector posWorld = m_ShadowMat[3];
			float altMSL = posWorld[1];
			float altAGL = F35EFM_Math.Max(altMSL - groundY, 0.0);

			vector velBody = F35EFM_Math.TransformDirToLocal(shadowVelWorld, m_ShadowMat);
			vector windBody = F35EFM_Math.TransformDirToLocal(windWorld, m_ShadowMat);
			vector gravBody = F35EFM_Math.TransformDirToLocal(gravWorld, m_ShadowMat);

			// Attitude angles from updated shadow orthonormal basis (full [-pi, +pi] roll)
			vector fwd = m_ShadowMat[2];
			vector right = m_ShadowMat[0];
			float horiz = Math.Sqrt(fwd[0] * fwd[0] + fwd[2] * fwd[2]);
			float pitchRad = Math.Atan2(fwd[1], F35EFM_Math.Max(horiz, 1.0e-4));
			float headingRad = Math.Atan2(fwd[0], fwd[2]);
			float rollRad = Math.Atan2(-right[1], m_ShadowMat[1][1]);

			m_Air.m_fAltitudeMSL = altMSL;
			m_Air.m_fAltitudeAGL = altAGL;
			m_Air.m_vVelWorld = shadowVelWorld;
			m_Air.m_vVelBody = velBody;
			m_Air.m_vWindWorld = windWorld;
			m_Air.m_vWindBody = windBody;
			m_Air.m_vRelVelBody = velBody - windBody;
			m_Air.m_vOmegaBody = shadowOmegaBody;
			m_Air.m_vGravityBody = gravBody;
			m_Air.m_fRollRad = rollRad;
			m_Air.m_fPitchRad = pitchRad;
			m_Air.m_fHeadingRad = headingRad;
			m_Air.m_fNx = m_fFiltNx;
			m_Air.m_fNy = m_fFiltNy;
			m_Air.m_fNz = m_fFiltNz;

			vector aeroRates = F35EFM_Math.EnfusionOmegaToAeroRates(shadowOmegaBody);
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

			// 1. Gain-scheduled inner-loop FBW CLAWs
			m_FBW.Step(m_Input, m_Air, m_Aero.m_Tables, m_ActState, m_Damage, m_Gear.m_bWeightOnWheels, m_Mass.m_fTotalMassKg, subDt);

			// 2. Actuators & dual hydraulics (wires cockpit SYS_HYD_B_ISOL directly into pressure/rate limits)
			m_Actuators.SetHydBIsolated(m_bHydBIsolated);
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

			// 4-Mode STOVL IFPC state machine
			if (!m_Input.m_bStovlMode && m_ActState.m_fNozzleDeg < 2.0)
				m_iStovlIfpcMode = 1;
			else if (m_ActState.m_fLiftFanDoor01 < 0.90)
				m_iStovlIfpcMode = 2;
			else if (m_ActState.m_fNozzleDeg < 80.0 || m_FBW.m_fStovlBlend01 < 0.85)
				m_iStovlIfpcMode = 3;
			else
				m_iStovlIfpcMode = 4;

			// 3. Hybrid multi-station aerodynamics + downwash lag + per-station stores + buffet
			m_Forces.Clear();
			m_Aero.Evaluate(
				m_Air,
				m_ActState,
				m_Damage,
				m_Mass,
				m_Gear.m_fGearAnim01,
				subDt,
				m_Forces.m_vAeroForceBody,
				m_Forces.m_vAeroTorqueBody,
				m_Forces.m_vBuffetTorqueBody
			);

			// 4. F135-PW-600 + balanced STOVL propulsion
			bool allowEngineRun = m_Input.m_bEngineStart && m_Mass.m_fTotalFuelKg > 0.5 && (!m_bStarterInhibit || !m_Gear.m_bWeightOnWheels || m_Propulsion.m_State.m_fN2Pct >= 50.0);
			m_Propulsion.Step(
				m_Input.m_fThrottle,
				allowEngineRun,
				m_ActState.m_fNozzleDeg,
				m_ActState.m_fLiftFanDoor01,
				m_FBW.m_fRollPostCmd,
				m_FBW.m_fYawVaneCmdRad,
				m_FBW.m_fStovlPitchCmd,
				m_ActState.m_fLiftFanVaneRad,
				m_FBW.m_fStovlBlend01,
				m_AtmSample,
				m_Air,
				m_Damage,
				m_Mass.m_vCgLocal,
				subDt,
				m_Forces.m_vPropForceBody,
				m_Forces.m_vPropTorqueBody
			);

			// 5. Fuel burn & dynamic mass/CG/3x3 inertia update
			m_Mass.BurnFuel(m_Propulsion.m_State.m_fFuelFlowKgS, m_Damage.m_fFuelLeakRateKgS, subDt);
			m_Mass.Recompute(m_Gear.m_fGearAnim01);

			// 6. Oleo-pneumatic landing gear using cached ground plane (ZERO raycasts)
			m_Gear.StepSubstep(
				m_ShadowMat,
				shadowVelWorld,
				shadowOmegaBody,
				m_Mass.m_vCgLocal,
				m_Input.m_fYaw,
				m_Input.m_fBrake,
				subDt,
				m_Forces.m_vGearForceBody,
				m_Forces.m_vGearTorqueBody
			);

			// Aero, Propulsion & Gear moments are all summed directly about dynamic CG
			m_Forces.m_vCgGravityTorqueBody = vector.Zero;
			m_Forces.Combine();

			// 7. Instantaneous force-based body load factor (anti-aliased for FBW G-limiter)
			float invWeight = 1.0 / F35EFM_Math.Max(m_Mass.m_fTotalMassKg * F35EFM_Math.GRAVITY, 1.0);
			vector nInst = m_Forces.m_vTotalForceBody * invWeight;
			m_fFiltNy = m_fFiltNy + (F35EFM_Math.Clamp(nInst[0], -5.0, 5.0) - m_fFiltNy) * filtAlpha;
			m_fFiltNz = m_fFiltNz + (F35EFM_Math.Clamp(nInst[1], -6.0, 12.0) - m_fFiltNz) * filtAlpha;
			m_fFiltNx = m_fFiltNx + (F35EFM_Math.Clamp(nInst[2], -5.0, 5.0) - m_fFiltNx) * filtAlpha;
			m_Air.m_fNy = m_fFiltNy;
			m_Air.m_fNz = m_fFiltNz;
			m_Air.m_fNx = m_fFiltNx;

			// 8. Shadow linear semi-implicit Euler integration
			vector fNonGravWorld = F35EFM_Math.TransformDirToWorld(m_Forces.m_vTotalForceBody, m_ShadowMat);
			vector accelWorld = fNonGravWorld * (1.0 / F35EFM_Math.Max(m_Mass.m_fTotalMassKg, 1.0)) + gravWorld;
			shadowVelWorld = shadowVelWorld + accelWorld * subDt;
			m_ShadowMat[3] = m_ShadowMat[3] + shadowVelWorld * subDt;

			// 9. Shadow rotational semi-implicit Euler: I * omega_dot = tau - omega x (I * omega) - omega x H_rotor
			vector iOmega = m_Mass.MulInertia(shadowOmegaBody);
			vector gyroTerm = F35EFM_Math.VectorCross(shadowOmegaBody, iOmega);
			vector hRotor = m_Propulsion.GetRotorAngularMomentumBody();
			vector rotorTerm = F35EFM_Math.VectorCross(shadowOmegaBody, hRotor);
			vector rhsTorque = m_Forces.m_vTotalTorqueBody - gyroTerm - rotorTerm;
			vector alphaBody = m_Mass.SolveInvInertia(rhsTorque);
			alphaBody = Vector(
				F35EFM_Math.Clamp(alphaBody[0], -45.0, 45.0),
				F35EFM_Math.Clamp(alphaBody[1], -45.0, 45.0),
				F35EFM_Math.Clamp(alphaBody[2], -45.0, 45.0)
			);
			shadowOmegaBody = shadowOmegaBody + alphaBody * subDt;
			vector shadowOmegaWorld = F35EFM_Math.TransformDirToWorld(shadowOmegaBody, m_ShadowMat);
			F35EFM_Math.IntegrateBasisMatrix(m_ShadowMat, shadowOmegaWorld, subDt);
		}

		// Commit net non-gravitational impulse & equivalent torque to Enfusion ONCE per 60 Hz frame
		physics.SetMass(m_Mass.m_fTotalMassKg);
		physics.SetInertiaTensorV(Vector(m_Mass.m_fIxx, m_Mass.m_fIyy, m_Mass.m_fIzz));

		vector deltaVNonGrav = (shadowVelWorld - velWorld0) - gravWorld * dtTotal;
		vector netImpulseWorld = deltaVNonGrav * m_Mass.m_fTotalMassKg;

		vector finalOmegaWorld = F35EFM_Math.TransformDirToWorld(shadowOmegaBody, m_ShadowMat);
		vector dOmegaBody0 = F35EFM_Math.TransformDirToLocal(finalOmegaWorld - omegaWorld0, m_MatBuf);
		vector eqTorqueBody0 = Vector(
			m_Mass.m_fIxx * dOmegaBody0[0],
			m_Mass.m_fIyy * dOmegaBody0[1],
			m_Mass.m_fIzz * dOmegaBody0[2]
		) * (1.0 / dtTotal);
		vector netTorqueWorld = F35EFM_Math.TransformDirToWorld(eqTorqueBody0, m_MatBuf);

		if (F35EFM_Math.IsFiniteVec(netImpulseWorld) && F35EFM_Math.IsFiniteVec(netTorqueWorld))
		{
			physics.ApplyImpulse(netImpulseWorld);
			physics.ApplyTorque(netTorqueWorld);
		}

		EvaluateDamageAndExceedances(dtTotal);
		UpdateTelemetry();
	}

	//! Mutates all 12 F35EFM_DamageState fields from real Enfusion damage events + flight-envelope exceedances.
	protected void EvaluateDamageAndExceedances(float dt)
	{
		if (m_DmgMgr)
		{
			float hs = F35EFM_Math.Clamp01(m_DmgMgr.GetHealthScaled());
			if (hs < m_fPrevHealthScaled - 0.005)
			{
				float loss = m_fPrevHealthScaled - hs;
				m_Damage.m_fWingLHealth = F35EFM_Math.Max(0.05, m_Damage.m_fWingLHealth - loss * 0.85);
				m_Damage.m_fWingRHealth = F35EFM_Math.Max(0.05, m_Damage.m_fWingRHealth - loss * 0.85);
				m_Damage.m_fTailLHealth = F35EFM_Math.Max(0.05, m_Damage.m_fTailLHealth - loss * 0.70);
				m_Damage.m_fTailRHealth = F35EFM_Math.Max(0.05, m_Damage.m_fTailRHealth - loss * 0.70);
				m_Damage.m_fFinLHealth = F35EFM_Math.Max(0.05, m_Damage.m_fFinLHealth - loss * 0.65);
				m_Damage.m_fFinRHealth = F35EFM_Math.Max(0.05, m_Damage.m_fFinRHealth - loss * 0.65);
				m_Damage.m_fEngineHealth = F35EFM_Math.Max(0.0, m_Damage.m_fEngineHealth - loss * 1.15);
				m_Damage.m_fLiftFanHealth = F35EFM_Math.Max(0.0, m_Damage.m_fLiftFanHealth - loss * 0.90);
				m_Damage.m_fHydAHealth = F35EFM_Math.Max(0.0, m_Damage.m_fHydAHealth - loss * 0.95);
				m_Damage.m_fHydBHealth = F35EFM_Math.Max(0.0, m_Damage.m_fHydBHealth - loss * 1.10);
				m_Damage.m_fFcsHealth = F35EFM_Math.Max(0.10, m_Damage.m_fFcsHealth - loss * 1.05);
				m_Damage.m_fFuelLeakRateKgS = F35EFM_Math.Min(12.0, m_Damage.m_fFuelLeakRateKgS + loss * 10.0);
				if (hs < 0.35 || m_Damage.m_fEngineHealth < 0.25)
					m_bAirframeBurning = true;
			}
			m_fPrevHealthScaled = hs;
		}

		// Sustained G-limit exceedance (+7.0G / -3.0G)
		if (m_Air.m_fNz > 7.2 || m_Air.m_fNz < -3.2)
		{
			m_fOverGTimerS += dt;
			if (m_fOverGTimerS > 0.8)
			{
				float gRate = 0.08 * dt;
				m_Damage.m_fWingLHealth = F35EFM_Math.Max(0.10, m_Damage.m_fWingLHealth - gRate);
				m_Damage.m_fWingRHealth = F35EFM_Math.Max(0.10, m_Damage.m_fWingRHealth - gRate);
				m_Damage.m_fTailLHealth = F35EFM_Math.Max(0.15, m_Damage.m_fTailLHealth - gRate * 0.6);
				m_Damage.m_fTailRHealth = F35EFM_Math.Max(0.15, m_Damage.m_fTailRHealth - gRate * 0.6);
			}
		}
		else
		{
			m_fOverGTimerS = F35EFM_Math.Max(0.0, m_fOverGTimerS - dt * 0.5);
		}

		// Structural overspeed exceedance (qbar > 68 kPa)
		if (m_Air.m_fQbarPa > 68000.0)
		{
			m_fOverSpeedTimerS += dt;
			if (m_fOverSpeedTimerS > 1.2)
			{
				float qRate = 0.06 * dt;
				m_Damage.m_fFinLHealth = F35EFM_Math.Max(0.10, m_Damage.m_fFinLHealth - qRate);
				m_Damage.m_fFinRHealth = F35EFM_Math.Max(0.10, m_Damage.m_fFinRHealth - qRate);
				m_Damage.m_fHydBHealth = F35EFM_Math.Max(0.0, m_Damage.m_fHydBHealth - qRate * 0.7);
			}
		}
		else
		{
			m_fOverSpeedTimerS = F35EFM_Math.Max(0.0, m_fOverSpeedTimerS - dt * 0.5);
		}

		// Engine EGT overtemp (> 950 C sustained)
		if (m_Propulsion.m_State.m_fEgtC > 950.0)
		{
			m_fOverEgtTimerS += dt;
			if (m_fOverEgtTimerS > 6.0)
			{
				m_Damage.m_fEngineHealth = F35EFM_Math.Max(0.0, m_Damage.m_fEngineHealth - 0.05 * dt);
				if (m_Damage.m_fEngineHealth < 0.35)
					m_bAirframeBurning = true;
			}
		}
		else
		{
			m_fOverEgtTimerS = F35EFM_Math.Max(0.0, m_fOverEgtTimerS - dt * 0.4);
		}

		// Hard-landing sink-rate damage (> 5.5 m/s touchdown)
		if (m_Gear.m_bWeightOnWheels && !m_bPrevWoWDmg)
		{
			float sinkMs = -m_Air.m_vVelWorld[1];
			if (sinkMs > 5.5)
			{
				float impact = F35EFM_Math.Clamp((sinkMs - 5.5) * 0.14, 0.05, 0.75);
				m_Damage.m_fHydAHealth = F35EFM_Math.Max(0.0, m_Damage.m_fHydAHealth - impact * 0.5);
				m_Damage.m_fHydBHealth = F35EFM_Math.Max(0.0, m_Damage.m_fHydBHealth - impact * 0.5);
				m_Damage.m_fFuelLeakRateKgS = F35EFM_Math.Min(12.0, m_Damage.m_fFuelLeakRateKgS + impact * 2.5);
				m_Damage.m_fFcsHealth = F35EFM_Math.Max(0.15, m_Damage.m_fFcsHealth - impact * 0.3);
			}
		}
		m_bPrevWoWDmg = m_Gear.m_bWeightOnWheels;
	}

	bool IsAirframeBurning()
	{
		return m_bAirframeBurning;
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
		t.m_fEgtC = m_Propulsion.m_State.m_fEgtC;
		t.m_fAbBlend01 = m_Propulsion.m_State.m_fAbBlend01;
		t.m_fRollPostLeftN = m_Propulsion.m_State.m_fRollPostLeftN;
		t.m_fRollPostRightN = m_Propulsion.m_State.m_fRollPostRightN;
		t.m_fRamDragN = m_Propulsion.m_State.m_fRamDragN;
		t.m_fQbarPa = m_Air.m_fQbarPa;
		t.m_fAirTempK = m_AtmSample.m_fTemperatureK;
		t.m_fAirPressurePa = m_AtmSample.m_fPressurePa;
		t.m_fAirDensityKgM3 = m_AtmSample.m_fDensityKgM3;
		t.m_fTankFuel0Kg = m_Mass.GetTankFuelKg(0);
		t.m_fTankFuel1Kg = m_Mass.GetTankFuelKg(1);
		t.m_fTankFuel2Kg = m_Mass.GetTankFuelKg(2);
		t.m_fTankFuel3Kg = m_Mass.GetTankFuelKg(3);
		t.m_fTankFuel4Kg = m_Mass.GetTankFuelKg(4);
		t.m_fVelWorldX = m_Air.m_vVelWorld[0];
		t.m_fVelWorldY = m_Air.m_vVelWorld[1];
		t.m_fVelWorldZ = m_Air.m_vVelWorld[2];
		t.m_fVelBodyX = m_Air.m_vVelBody[0];
		t.m_fVelBodyY = m_Air.m_vVelBody[1];
		t.m_fVelBodyZ = m_Air.m_vVelBody[2];
		t.m_bNoseWoW = m_Gear.m_aStruts[0].m_bInContact;
		t.m_bLeftWoW = m_Gear.m_aStruts[1].m_bInContact;
		t.m_bRightWoW = m_Gear.m_aStruts[2].m_bInContact;
		t.m_bParkingBrake = m_bParkingBrakeCmd;
		t.m_bGearDownCmd = m_Input.m_bGearDown;
		t.m_bStovlModeCmd = m_Input.m_bStovlMode;
		t.m_bEngineStartCmd = m_Input.m_bEngineStart;
		t.m_bEngineRunning = m_Propulsion.m_State.m_bRunning;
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

	bool IsGearDownCmd()
	{
		return m_Input.m_bGearDown;
	}

	void SetStovlMode(bool enabled)
	{
		m_Input.m_bStovlMode = enabled;
	}

	bool IsStovlModeCmd()
	{
		return m_Input.m_bStovlMode;
	}

	void SetEngineStart(bool start)
	{
		m_Input.m_bEngineStart = start;
	}

	bool IsEngineStartCmd()
	{
		return m_Input.m_bEngineStart;
	}

	void SetParkingBrake(bool on)
	{
		m_bParkingBrakeCmd = on;
		m_Input.m_bParkingBrake = on;
		if (on)
			m_Input.m_fBrake = 1.0;
	}

	bool IsParkingBrakeOn()
	{
		return m_bParkingBrakeCmd;
	}

	void SetStarterInhibit(bool inhibit)
	{
		m_bStarterInhibit = inhibit;
	}

	bool IsStarterInhibited()
	{
		return m_bStarterInhibit;
	}

	void SetManualSpeedbrake(float val01)
	{
		m_fManualSpeedbrake01 = F35EFM_Math.Clamp01(val01);
	}

	float GetManualSpeedbrake()
	{
		return m_fManualSpeedbrake01;
	}

	void RequestTrimReset()
	{
		m_FBW.ResetTrim();
	}

	float GetThrottleInput()
	{
		return m_Input.m_fThrottle;
	}

	bool IsWeaponFireCmd()
	{
		return m_bWeaponFireCmd;
	}

	bool ConsumeWeaponCycleEdge()
	{
		bool v = m_bWeaponCycleEdge;
		m_bWeaponCycleEdge = false;
		return v;
	}

	bool ConsumeCountermeasureEdge()
	{
		bool v = m_bCountermeasureEdge;
		m_bCountermeasureEdge = false;
		return v;
	}

	bool ConsumeStoreJettisonEdge()
	{
		bool v = m_bStoreJettisonEdge;
		m_bStoreJettisonEdge = false;
		return v;
	}

	float GetTankFuelKg(int idx)
	{
		return m_Mass.GetTankFuelKg(idx);
	}

	float GetTankCapacityKg(int idx)
	{
		return m_Mass.GetTankCapacityKg(idx);
	}

	float GetMaxInternalFuelKg()
	{
		return F35EFM_MassBalance.FUEL_MAX_KG;
	}

	float TransferExternalFuelKg(float addKg)
	{
		return m_Mass.AddFuelReverse(addKg);
	}

	void DumpFuelKg(float dumpKg)
	{
		m_Mass.DrainFuelDump(dumpKg);
	}

	int GetStoreCount()
	{
		return m_Mass.GetStoreCount();
	}

	F35EFM_StoreStation GetStoreStation(int idx)
	{
		return m_Mass.GetStore(idx);
	}

	void SetStoreAttached(int stationIndex, bool attached, float massKg, float externalCD)
	{
		m_Mass.SetStoreAttached(stationIndex, attached, massKg, externalCD);
	}

	IEntity GetPilotEntity()
	{
		if (!m_CompartmentMgr)
		{
			IEntity owner = GetOwner();
			if (owner)
				m_CompartmentMgr = BaseCompartmentManagerComponent.Cast(owner.FindComponent(BaseCompartmentManagerComponent));
		}
		if (!m_CompartmentMgr)
			return null;

		m_aCompartments.Clear();
		m_CompartmentMgr.GetCompartments(m_aCompartments);

		IEntity fallbackOccupant = null;
		int count = m_aCompartments.Count();
		for (int i = 0; i < count; i++)
		{
			BaseCompartmentSlot slot = m_aCompartments[i];
			if (!slot)
				continue;
			IEntity occ = slot.GetOccupant();
			if (!occ)
				continue;
			if (slot.GetType() == ECompartmentType.PILOT || PilotCompartmentSlot.Cast(slot))
				return occ;
			if (!fallbackOccupant)
				fallbackOccupant = occ;
		}
		return fallbackOccupant;
	}

	bool IsLocalPlayerPilot()
	{
		IEntity pilot = GetPilotEntity();
		if (!pilot)
			return false;
		IEntity localEnt = SCR_PlayerController.GetLocalControlledEntity();
		if (!localEnt)
		{
			PlayerController pc = GetGame().GetPlayerController();
			if (pc)
				localEnt = pc.GetControlledEntity();
		}
		return localEnt != null && localEnt == pilot;
	}

	void SetHydBIsolated(bool isolated)
	{
		m_bHydBIsolated = isolated;
	}

	bool IsHydBIsolated()
	{
		return m_bHydBIsolated;
	}

	int GetStovlIfpcMode()
	{
		return m_iStovlIfpcMode;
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
