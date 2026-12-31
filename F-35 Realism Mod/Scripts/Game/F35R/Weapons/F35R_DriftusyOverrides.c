//------------------------------------------------------------------------------------------------
//! F-35B DCS Realism overrides for Driftusy F-35 (`COC_F35B`).
//!
//! Dispatches `Simulate()` straight into the clean-sheet `F35R_FlightPhysicsEngine` when
//! `F35R_FlightModelComponent` is attached. Vanilla `COC_F35B_CAS.et` jets bypass every override.
//------------------------------------------------------------------------------------------------
modded class COC_F35_FlightComponent
{
	protected F35R_ElectricalBusComponent m_F35RBus;
	protected bool m_bF35RBusChecked;
	protected F35R_FlightModelComponent m_F35RFM;
	protected bool m_bF35RFMChecked;
	protected F35R_SystemsManagerComponent m_F35RSys;
	protected bool m_bF35RSysChecked;
	protected F35R_SensorSuiteComponent m_F35RSensors;
	protected bool m_bF35RSensorsChecked;
	protected F35R_PhysiologyComponent m_F35RPhys;
	protected bool m_bF35RPhysChecked;
	protected F35R_EotsLaserComponent m_F35REots;
	protected bool m_bF35REotsChecked;
	protected F35R_DropTankComponent m_F35RTanks;
	protected bool m_bF35RTanksChecked;

	// Non-FFB HOTAS runtime state
	protected bool m_bF35RHotasActive;
	protected int m_iF35RThrottleStage;
	protected float m_fF35RLastDt = 0.016;

	//------------------------------------------------------------------------------------------------
	int F35R_GetThrottleStage() { return m_iF35RThrottleStage; }
	bool F35R_IsHotasActive() { return m_bF35RHotasActive; }
	IEntity F35R_GetEjectSeat() { return m_EjectSeat; }
	COC_F35_WeaponsComponent F35R_GetWeapons() { return m_Weapons; }
	float F35R_GetHoverHealth() { return HoverHealth(); }
	float F35R_GetStartTimeS() { return m_fStartTime; }
	float F35R_GetConvertTimeS() { return m_fConvertTime; }
	float F35R_GetGearTimeS() { return m_fGearTime; }
	float F35R_GetGustSigma() { return m_fGustSigma; }
	float F35R_GetGcasTimeS() { return m_fGcasTime; }

	//------------------------------------------------------------------------------------------------
	//! Prevent vanilla saved settings from re-enabling arcade coach deck or auto-gear on DCS jets.
	override protected void LocalPrefs(float dt)
	{
		if (F35R_GetFlightModel())
		{
			if (IsAuthority() && ((m_iState & (F_COACH | F_AUTOGEAR)) != 0))
				SetStateServer(m_iState & ~(F_COACH | F_AUTOGEAR));
			return;
		}

		super.LocalPrefs(dt);
	}

	//------------------------------------------------------------------------------------------------
	//! Disable arcade auto-gear on DCS jets (pilot commands gear manually).
	override protected void AutoGear(float speed, float vy)
	{
		if (F35R_GetFlightModel())
			return;

		super.AutoGear(speed, vy);
	}

	//------------------------------------------------------------------------------------------------
	//! Drive Driftusy's animated 3D control surfaces directly from physical FCS hydraulic actuators.
	override protected void UpdateParts(IEntity owner, float dt)
	{
		super.UpdateParts(owner, dt);

		F35R_FlightModelComponent fm = F35R_GetFlightModel();
		if (!fm || !m_PartAnim || !m_PartAnim.m_bReady || !SimulatesPhysics())
			return;

		F35R_PhysicsState st = fm.GetPhysicsState();
		if (!st)
			return;

		m_PartAnim.m_aCh[COC_F35_PartAnimator.CH_SURF_L] = Math.Clamp(st.m_fFlaperonLRad / 0.48, -1.0, 1.0);
		m_PartAnim.m_aCh[COC_F35_PartAnimator.CH_SURF_R] = Math.Clamp(st.m_fFlaperonRRad / 0.48, -1.0, 1.0);
		m_PartAnim.m_aCh[COC_F35_PartAnimator.CH_TAIL_L] = Math.Clamp(st.m_fStabLRad / 0.44, -1.0, 1.0);
		m_PartAnim.m_aCh[COC_F35_PartAnimator.CH_TAIL_R] = Math.Clamp(st.m_fStabRRad / 0.44, -1.0, 1.0);
		m_PartAnim.m_aCh[COC_F35_PartAnimator.CH_RUDDER] = Math.Clamp(st.m_fRudderLRad / 0.52, -1.0, 1.0);
		m_PartAnim.m_aCh[COC_F35_PartAnimator.CH_LEF] = Math.Clamp(st.m_fLefLRad / 0.47, 0.0, 1.0);
		m_PartAnim.m_aCh[COC_F35_PartAnimator.CH_PETALS] = Math.Clamp(st.m_fNozzleArea01, 0.0, 1.0);
		m_PartAnim.m_aCh[COC_F35_PartAnimator.CH_STOVL_NOZZLE] = Math.Clamp(st.m_f3BsmPitchDeg / Math.Max(fm.GetNozzleMaxAngleDeg(), 1.0), 0.0, 1.0);
		m_PartAnim.m_aCh[COC_F35_PartAnimator.CH_STOVL_VANE] = Math.Clamp(0.5 + st.m_fVavbnPitchDeg / 40.0, 0.0, 1.0);
		m_PartAnim.Apply();
	}

	//------------------------------------------------------------------------------------------------
	//! Detect active physical joystick/HOTAS device (PCD mouse clicks do not drop HOTAS mode).
	override protected void ReadInput(float dt)
	{
		F35R_FlightModelComponent fm = F35R_GetFlightModel();
		if (!fm)
		{
			super.ReadInput(dt);
			return;
		}

		InputManager input = GetGame().GetInputManager();
		if (input)
		{
			EInputDeviceType dev = input.GetLastUsedInputDevice();
			if (dev == EInputDeviceType.JOYSTICK)
				m_bF35RHotasActive = true;
			else if (dev == EInputDeviceType.KEYBOARD || dev == EInputDeviceType.GAMEPAD)
				m_bF35RHotasActive = false;
		}

		m_fF35RLastDt = Math.Clamp(dt, 0.002, 0.05);

		// Preserve pilot's actual throttle lever when exiting STOVL in flight (unless assist enabled).
		bool stovlBefore = m_bPrevStovlFlag;
		bool weightBefore = m_bWeightOnWheels;
		float leverBefore = m_fThrottleLever;
		bool waitsBefore = m_bLeverWaits;
		float waitAtBefore = m_fLeverWaitAt;
		super.ReadInput(dt);
		if (!fm.UseAutoMilOnStovlExit() && stovlBefore && !HasFlag(F_STOVL) && !weightBefore)
		{
			if (m_fThrottleLever > leverBefore + 0.01 && m_fThrottleLever >= 0.99)
			{
				m_fThrottleLever = leverBefore;
				m_bLeverWaits = waitsBefore;
				m_fLeverWaitAt = waitAtBefore;
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Bypass Driftusy's software stick spring on physical HOTAS for zero-lag direct response.
	override protected float StickSpring(float x, inout vector vel, int axis, float target, float dt)
	{
		F35R_FlightModelComponent fm = F35R_GetFlightModel();
		if (fm && m_bF35RHotasActive && fm.UseDirectHotasStick())
		{
			float a = Math.Clamp(dt / 0.012, 0.0, 1.0);
			vel[axis] = 0;
			return Math.Clamp(x + (target - x) * a, -1.0, 1.0);
		}

		return super.StickSpring(x, vel, axis, target, dt);
	}

	//------------------------------------------------------------------------------------------------
	//! Smooth rescaled center deadzone (no 6% step cliff).
	override protected float Deadzone(float v)
	{
		F35R_FlightModelComponent fm = F35R_GetFlightModel();
		if (fm)
		{
			float dz = 0.05;
			if (m_bF35RHotasActive)
				dz = fm.GetHotasDeadzone();

			return fm.ApplySmoothDeadzone(v, dz);
		}

		return super.Deadzone(v);
	}

	//------------------------------------------------------------------------------------------------
	//! Apply virtual MIL detent shelf on physical throttle, G-LOC hands-off, and DCS S-curves.
	override protected int PackInput(float throttle, float coll, float pitch, float roll, float yaw, bool brake)
	{
		F35R_FlightModelComponent fm = F35R_GetFlightModel();
		if (fm)
		{
			bool hasPhys = m_bLeverOn && !m_bLeverWaits;
			if (!HasFlag(F_STOVL) && !HasFlag(F_STOVL_PENDING) && hasPhys && Math.AbsFloat(coll) < 0.01)
			{
				float det = fm.MapPhysicalThrottleWithDetent(m_fLeverPlace);
				m_fThrottleLever = det;
				throttle = det;
			}

			m_iF35RThrottleStage = fm.ClassifyThrottleStage(throttle, hasPhys, m_fLeverPlace);
			pitch = fm.ApplyHotasCurve(pitch, fm.GetHotasPitchCurve());
			roll = fm.ApplyHotasCurve(roll, fm.GetHotasRollCurve());
			yaw = fm.ApplyHotasCurve(yaw, fm.GetHotasYawCurve());
			if (HasFlag(F_STOVL))
				coll = fm.ApplyHotasCurve(coll, 0.20);

			// Unconscious pilot goes hands-off so Auto-GCAS can recover the jet
			F35R_PhysiologyComponent phys = F35R_GetPhysiology();
			if (phys && phys.IsGLoc())
			{
				pitch = 0.0;
				roll = 0.0;
				yaw = 0.0;
				coll = 0.0;
			}
		}

		return super.PackInput(throttle, coll, pitch, roll, yaw, brake);
	}

	//------------------------------------------------------------------------------------------------
	override protected void RpcAsk_Ready()
	{
		super.RpcAsk_Ready();
		F35R_SystemsManagerComponent sys = F35R_GetSystems();
		if (sys)
			sys.ServerApplyReadyToFlySystems();
	}

	//------------------------------------------------------------------------------------------------
	override protected void RpcAsk_Shutdown()
	{
		super.RpcAsk_Shutdown();
		F35R_SystemsManagerComponent sys = F35R_GetSystems();
		if (sys)
			sys.ServerApplyShutdownSystems();
	}

	//------------------------------------------------------------------------------------------------
	override protected void RpcAsk_Service()
	{
		bool canRefill = !HasFlag(F_ENGINE) && m_bWeightOnWheels && GetSpeedKmh() <= 3 && !IsDestroyed();
		super.RpcAsk_Service();
		if (canRefill)
		{
			F35R_DropTankComponent tanks = F35R_GetDropTanks();
			if (tanks)
				tanks.ServerRefillExternalFuel();
		}
	}

	//------------------------------------------------------------------------------------------------
	// Cached component getters
	//------------------------------------------------------------------------------------------------
	F35R_ElectricalBusComponent F35R_GetBus()
	{
		if (!m_bF35RBusChecked)
		{
			IEntity owner = GetOwner();
			if (owner)
			{
				m_F35RBus = F35R_ElectricalBusComponent.Cast(owner.FindComponent(F35R_ElectricalBusComponent));
				m_bF35RBusChecked = true;
			}
		}
		return m_F35RBus;
	}

	F35R_FlightModelComponent F35R_GetFlightModel()
	{
		if (!m_bF35RFMChecked)
		{
			IEntity owner = GetOwner();
			if (owner)
			{
				m_F35RFM = F35R_FlightModelComponent.Cast(owner.FindComponent(F35R_FlightModelComponent));
				m_bF35RFMChecked = true;
			}
		}
		return m_F35RFM;
	}

	F35R_SystemsManagerComponent F35R_GetSystems()
	{
		if (!m_bF35RSysChecked)
		{
			IEntity owner = GetOwner();
			if (owner)
			{
				m_F35RSys = F35R_SystemsManagerComponent.Cast(owner.FindComponent(F35R_SystemsManagerComponent));
				m_bF35RSysChecked = true;
			}
		}
		return m_F35RSys;
	}

	F35R_SensorSuiteComponent F35R_GetSensors()
	{
		if (!m_bF35RSensorsChecked)
		{
			IEntity owner = GetOwner();
			if (owner)
			{
				m_F35RSensors = F35R_SensorSuiteComponent.Cast(owner.FindComponent(F35R_SensorSuiteComponent));
				m_bF35RSensorsChecked = true;
			}
		}
		return m_F35RSensors;
	}

	F35R_PhysiologyComponent F35R_GetPhysiology()
	{
		if (!m_bF35RPhysChecked)
		{
			IEntity owner = GetOwner();
			if (owner)
			{
				m_F35RPhys = F35R_PhysiologyComponent.Cast(owner.FindComponent(F35R_PhysiologyComponent));
				m_bF35RPhysChecked = true;
			}
		}
		return m_F35RPhys;
	}

	F35R_EotsLaserComponent F35R_GetEots()
	{
		if (!m_bF35REotsChecked)
		{
			IEntity owner = GetOwner();
			if (owner)
			{
				m_F35REots = F35R_EotsLaserComponent.Cast(owner.FindComponent(F35R_EotsLaserComponent));
				m_bF35REotsChecked = true;
			}
		}
		return m_F35REots;
	}

	F35R_DropTankComponent F35R_GetDropTanks()
	{
		if (!m_bF35RTanksChecked)
		{
			IEntity owner = GetOwner();
			if (owner)
			{
				m_F35RTanks = F35R_DropTankComponent.Cast(owner.FindComponent(F35R_DropTankComponent));
				m_bF35RTanksChecked = true;
			}
		}
		return m_F35RTanks;
	}

	//------------------------------------------------------------------------------------------------
	// Clean-sheet physics engine bridge helpers
	//------------------------------------------------------------------------------------------------
	void F35R_DecodeFrameInputs(int packed, F35R_PhysicsState st)
	{
		st.m_fInThrottle = InThrottle(packed);
		st.m_fInColl = U6(packed, 6);
		st.m_fInPitch = U6(packed, 12);
		st.m_fInRoll = U6(packed, 18);
		st.m_fInYaw = U6(packed, 24);
		st.m_bInBrake = (packed & (1 << 30)) != 0;
		if (packed == 0)
		{
			st.m_fInThrottle = 0.0;
			st.m_fInColl = 0.0;
			st.m_fInPitch = 0.0;
			st.m_fInRoll = 0.0;
			st.m_fInYaw = 0.0;
			st.m_bInBrake = true;
		}

		bool slowing = (m_iState & F_STOVL_PENDING) != 0;
		st.m_bSlowingForStovl = slowing;
		if (slowing)
			st.m_fInThrottle = 0.0;

		st.m_bAirBrake = !st.m_bWeightOnWheels && (slowing || (st.m_bInBrake && HasFlag(F_ENGINE) && packed != 0));
		st.m_bEngineCmd = HasFlag(F_ENGINE) && m_fFuel > 0.0;
		st.m_bStovlCmd = HasFlag(F_STOVL);
		st.m_bGearUpCmd = HasFlag(F_GEARUP);
		st.m_bAutopilot = HasFlag(F_AUTOPILOT);
		st.m_bAutoland = HasFlag(F_AUTOLAND);
		st.m_bProMode = HasFlag(F_PRO);
		st.m_bBaysOpen = HasFlag(F_BAYS);
		st.m_bUnflown = !st.m_bWeightOnWheels && !GetActivePilot();

		// Transition-out assist flag (off by default for DCS realism)
		if (st.m_bWasStovl && !st.m_bStovlCmd && st.m_fStovlBlend > 0.3 && !st.m_bWeightOnWheels)
			st.m_bTransOut = true;
		st.m_bWasStovl = st.m_bStovlCmd;
		if (st.m_bTransOut && (st.m_bStovlCmd || st.m_bWeightOnWheels || st.m_fSpeed > 85.0 || st.m_fAglM < 0.5))
			st.m_bTransOut = false;

		F35R_FlightModelComponent fm = F35R_GetFlightModel();
		if (st.m_bTransOut && fm && fm.UseAutoMilOnStovlExit())
			st.m_fInThrottle = Math.Max(st.m_fInThrottle, 1.0);
	}

	//------------------------------------------------------------------------------------------------
	void F35R_SyncContractFromEngine(F35R_PhysicsState st, float dt)
	{
		// Copy physical state into base fields read by Driftusy audio, plume, HMD, FWS, and systems
		m_fRpm = st.m_fRpmUnified;
		m_fEngineStart = st.m_fEngineStart;
		m_fStovlBlend = st.m_fStovlBlend;
		m_fSupport = st.m_fSupport;
		m_fGearAnim = st.m_fGearAnim;
		m_fAGL = st.m_fAglM;
		m_fGroundY = st.m_fGroundY;
		m_bWeightOnWheels = st.m_bWeightOnWheels;
		m_bOnBelly = st.m_bOnBelly;
		m_fAoA = st.m_fAoARad;
		m_fBeta = st.m_fBetaRad;
		m_fG = st.m_fLoadFactorG;
		m_fNcmd = st.m_fNcmd;
		m_fAirTime = st.m_fAirTimeS;
		m_bAirBrake = st.m_bAirBrake;
		m_bGcasActive = st.m_bGcasActive;
		m_fHoverDemand = st.m_fHoverDemand01;
		m_fNoseSteerCmd = st.m_fNoseSteerRad;
		m_fDe = Math.Clamp(st.m_fStabLRad / 0.44, -1.0, 1.0);
		m_fDa = Math.Clamp((st.m_fFlaperonLRad - st.m_fFlaperonRRad) / 0.88, -1.0, 1.0);
		m_fDr = Math.Clamp(st.m_fRudderLRad / 0.52, -1.0, 1.0);
		m_fLastSpeed = st.m_fSpeed;

		if (!IsAuthority())
			return;

		// Complete pending STOVL conversion once below CAS limit
		if (st.m_bSlowingForStovl)
		{
			if (st.m_bWeightOnWheels || IsDestroyed() || HasFlag(F_STOVL))
				SetStateServer(m_iState & ~F_STOVL_PENDING);
			else if (CanConvertToStovl())
				SetStateServer((m_iState | F_STOVL) & ~F_STOVL_PENDING);
		}

		// Mirror auto-land gear lowering & touchdown clear
		if (HasFlag(F_AUTOLAND) && HasFlag(F_STOVL) && HasFlag(F_GEARUP))
			SetStateServer(m_iState & ~F_GEARUP);
		if (st.m_bWeightOnWheels && HasFlag(F_AUTOLAND))
			SetStateServer(m_iState & ~F_AUTOLAND);
		if (!st.m_bAutopilot && HasFlag(F_AUTOPILOT))
			SetStateServer(m_iState & ~F_AUTOPILOT);

		// Replicate RPM quantized x40 for remote clients' plumes and engine audio
		st.m_fRpmNetTimer = st.m_fRpmNetTimer - dt;
		int rpmQ = Math.Round(m_fRpm * 40.0);
		if (rpmQ != m_iRpmNet && (st.m_fRpmNetTimer <= 0.0 || Math.AbsInt(rpmQ - m_iRpmNet) > 8))
		{
			m_iRpmNet = rpmQ;
			st.m_fRpmNetTimer = 0.2;
			Replication.BumpMe();
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server helper: applies hard-landing, belly-slide, overspeed, or fatal crash hull damage.
	void F35R_ApplyStructuralDamageServer(float healthDelta, bool fatal)
	{
		if (!IsAuthority() || !m_Damage)
			return;

		HitZone hz = m_Damage.GetDefaultHitZone();
		if (!hz)
			return;

		if (fatal)
			hz.SetHealthScaled(0.0);
		else
			hz.SetHealthScaled(Math.Max(0.05, hz.GetHealthScaled() - healthDelta));
	}

	//------------------------------------------------------------------------------------------------
	void F35R_AddFuelServer(float kg)
	{
		if (!IsAuthority() || kg <= 0)
			return;

		float maxFuel = m_fFuelMax;
		F35R_FlightModelComponent fm = F35R_GetFlightModel();
		if (fm)
			maxFuel = fm.GetMaxFuelKg();

		float before = m_fFuel;
		m_fFuel = Math.Min(maxFuel, m_fFuel + kg);
		if (Math.Floor(before / 20) != Math.Floor(m_fFuel / 20))
			Replication.BumpMe();
	}

	float F35R_GetFuelKg() { return m_fFuel; }
	float F35R_GetHoverDemand() { return m_fHoverDemand; }

	void F35R_ConsumeFuelServer(float kg)
	{
		if (!IsAuthority() || kg <= 0)
			return;

		float before = m_fFuel;
		m_fFuel = Math.Max(0, m_fFuel - kg);
		if (Math.Floor(before / 20) != Math.Floor(m_fFuel / 20))
			Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	override Faction COC_Side()
	{
		F35R_ElectricalBusComponent bus = F35R_GetBus();
		if (bus && bus.IsFriendlyFireEnabled())
			return null;

		return super.COC_Side();
	}

	//------------------------------------------------------------------------------------------------
	override bool IsAvionicsPowered()
	{
		F35R_ElectricalBusComponent bus = F35R_GetBus();
		if (bus)
			return bus.IsAvionicsPowered() && !IsDestroyed();

		return super.IsAvionicsPowered();
	}

	//------------------------------------------------------------------------------------------------
	override protected void ServerToggle(int flag)
	{
		F35R_ElectricalBusComponent bus = F35R_GetBus();
		if (bus && flag == F_MASTERARM && (m_iState & F_MASTERARM) == 0 && !bus.CanArmMasterArm())
			return;

		if (F35R_GetFlightModel() && flag == F_STOVL && (m_iState & F_STOVL) == 0)
		{
			if (!IsEngineStable())
				return;
			if (bus && !bus.IsMainGenOnline())
				return;
		}

		super.ServerToggle(flag);
	}

	//------------------------------------------------------------------------------------------------
	override bool CanConvertToStovl()
	{
		F35R_FlightModelComponent fm = F35R_GetFlightModel();
		if (fm)
		{
			if (IsDestroyed())
				return false;

			IEntity owner = GetOwner();
			float altM = 0;
			if (owner)
				altM = Math.Max(owner.GetOrigin()[1], 0);

			Physics phys = null;
			if (owner)
				phys = owner.GetPhysics();

			float speed = 0;
			if (phys)
				speed = phys.GetVelocity().Length();

			float slTempC = 15.0;
			float slPressPa = 101325.0;
			if (owner)
				fm.ResolveEnvironment(owner.GetWorld(), slTempC, slPressPa);

			return fm.CanConvertByCas(speed, altM, slTempC, slPressPa);
		}

		return super.CanConvertToStovl();
	}

	//------------------------------------------------------------------------------------------------
	//! Dispatches straight to the clean-sheet 6-DOF Flight Physics Engine (zero Driftusy physics).
	override protected void Simulate(IEntity owner, Physics physics, int packed, float dt)
	{
		F35R_FlightModelComponent fm = F35R_GetFlightModel();
		if (!fm)
		{
			super.Simulate(owner, physics, packed, dt);
			return;
		}

		fm.StepPhysics(this, owner, physics, packed, dt);
	}

	//------------------------------------------------------------------------------------------------
	void F35R_ApplyColdStartServer()
	{
		if (!IsAuthority())
			return;

		int clearMask = F_MASTERARM | F_COACH | F_AUTOGEAR | F_LIGHTS | F_BATT | F_IPP | F_ENGINE | F_ENGARM | F_GUARD;
		SetStateServer(m_iState & ~clearMask);
	}

	//------------------------------------------------------------------------------------------------
	void F35R_ForceClearMasterArmServer()
	{
		if (!IsAuthority())
			return;

		if (HasFlag(F_MASTERARM))
			SetStateServer(m_iState & ~F_MASTERARM);
	}
}

//------------------------------------------------------------------------------------------------
//! Disable the 2-second double-press friendly-fire hold on bomb releases for DCS F-35B jets
//! and expose exact 3D station mass, CG, inertia tensor, drag, and RCS for the flight engine.
//------------------------------------------------------------------------------------------------
modded class COC_F35_WeaponsComponent
{
	override protected bool QueryFriendly(IEntity e)
	{
		IEntity owner = GetOwner();
		if (owner)
		{
			F35R_ElectricalBusComponent bus = F35R_ElectricalBusComponent.Cast(owner.FindComponent(F35R_ElectricalBusComponent));
			if (bus && bus.IsFriendlyFireEnabled())
				return true;
		}

		return super.QueryFriendly(e);
	}

	//------------------------------------------------------------------------------------------------
	override protected bool KeepTrack(IEntity e, vector origin, vector dir, float range)
	{
		IEntity owner = GetOwner();
		if (owner && !m_bLockGround)
		{
			F35R_SensorSuiteComponent sens = F35R_SensorSuiteComponent.Cast(owner.FindComponent(F35R_SensorSuiteComponent));
			if (sens)
			{
				if (!e || e.IsDeleted())
					return false;

				vector to = e.GetOrigin() - origin;
				float d = to.Length();
				if (d < 100.0 || d > range * 1.1)
					return false;

				return vector.Dot(to * (1.0 / d), dir) > Math.Cos(38.0 * Math.DEG2RAD);
			}
		}

		return super.KeepTrack(e, origin, dir, range);
	}

	//------------------------------------------------------------------------------------------------
	override protected void UpdateSeeker(COC_F35_StoreConfig cfg, vector origin, vector dir)
	{
		IEntity owner = GetOwner();
		if (!owner)
		{
			super.UpdateSeeker(cfg, origin, dir);
			return;
		}

		F35R_SensorSuiteComponent sens = F35R_SensorSuiteComponent.Cast(owner.FindComponent(F35R_SensorSuiteComponent));
		if (!sens)
		{
			super.UpdateSeeker(cfg, origin, dir);
			return;
		}

		IEntity best;
		bool ground;
		bool hasAirSensor = sens.IsRadarActive() || sens.GetMadlTrackCount() > 0;

		if (m_LockTarget && KeepTrack(m_LockTarget, origin, dir, cfg.m_fRange) && (cfg.m_iType != TYPE_RADAR || m_bLockGround || hasAirSensor))
		{
			best = m_LockTarget;
			ground = m_bLockGround;
		}
		else
		{
			vector tPos = vector.Zero;
			bool fromMadl = false;

			if (cfg.m_iType == TYPE_RADAR)
			{
				if (hasAirSensor)
					best = sens.FindBestRdfAirTarget(origin, dir, cfg.m_fRange, 60.0, tPos, fromMadl);
			}
			else if (cfg.m_iType == TYPE_IR)
			{
				if (hasAirSensor)
					best = sens.FindBestRdfAirTarget(origin, dir, cfg.m_fRange, 75.0, tPos, fromMadl);
				if (!best)
					best = FindAirTarget(origin, dir, cfg.m_fRange);
			}

			if (!best && m_AimEntity && vector.Distance(m_AimEntity.GetOrigin(), origin) < cfg.m_fRange)
			{
				best = m_AimEntity;
				ground = true;
			}
		}

		if (best != m_LockTarget)
		{
			m_LockTarget = best;
			m_bLockGround = ground;
			m_fLockTime = 0;
			m_fLockProgress = 0;
			m_fLockRangePrev = -1;
		}

		if (!m_LockTarget)
			return;

		vector own = owner.GetOrigin();
		m_fLockRange = vector.Distance(m_LockTarget.GetOrigin(), own);
		if (m_fLockRangePrev >= 0)
			m_fLockClosure = m_fLockClosure + ((m_fLockRangePrev - m_fLockRange) / 0.25 - m_fLockClosure) * 0.5;
		else
			m_fLockClosure = 0;

		m_fLockRangePrev = m_fLockRange;
		m_fLockNeed = LockSeconds(cfg.m_iType, m_LockTarget, own, ground);
	}

	//------------------------------------------------------------------------------------------------
	protected static vector GetStationLocalPos(string bone)
	{
		if (bone == "v_store_01") return Vector(-4.80, 1.85, -0.95);
		if (bone == "v_store_02") return Vector(-3.50, 1.78, -0.75);
		if (bone == "v_store_03") return Vector(-2.30, 1.72, -0.45);
		if (bone == "v_store_04") return Vector(-0.90, 1.65, 0.85);
		if (bone == "v_store_05") return Vector(-0.60, 1.65, 0.65);
		if (bone == "v_store_07") return Vector(0.60, 1.65, 0.65);
		if (bone == "v_store_08") return Vector(0.90, 1.65, 0.85);
		if (bone == "v_store_09") return Vector(2.30, 1.72, -0.45);
		if (bone == "v_store_10") return Vector(3.50, 1.78, -0.75);
		if (bone == "v_store_11") return Vector(4.80, 1.85, -0.95);
		return Vector(0.0, 1.65, 0.45);
	}

	//------------------------------------------------------------------------------------------------
	//! Exact 3D station accumulation of mass, CG moment, origin-referenced inertia tensor, drag, and
	//! asymmetric moments for all carried weapons and mounted external drop tanks.
	void F35R_ComputeStoresInertiaAndCg(
		out float massKg,
		out float extCD0,
		out float extFuelKg,
		out vector massMoment,
		out float ixxO,
		out float iyyO,
		out float izzO,
		out float ixzO,
		out float asymRollKgM,
		out float asymYawArm)
	{
		massKg = 0.0;
		extCD0 = 0.0;
		extFuelKg = 0.0;
		massMoment = vector.Zero;
		ixxO = 0.0;
		iyyO = 0.0;
		izzO = 0.0;
		ixzO = 0.0;
		asymRollKgM = 0.0;
		asymYawArm = 0.0;

		if (m_aStations)
		{
			bool hasRocketPod = false;
			int count = m_aStations.Count();
			for (int i = 0; i < count; i++)
			{
				if ((m_iStoreMask & (1 << i)) == 0)
					continue;

				COC_F35_StoreConfig cfg = m_aStations[i];
				if (!cfg)
					continue;

				float sm = 0.0;
				float sd = 0.0;
				float sr = 0.0;
				F35R_LoadoutCatalog.EvaluateStore(cfg.m_sName, cfg.m_iType, cfg.m_bInBay, m_iRounds, sm, sd, sr);
				vector sp = GetStationLocalPos(cfg.m_sBone);

				massKg = massKg + sm;
				extCD0 = extCD0 + sd;
				massMoment = massMoment + sp * sm;
				F35R_MassProperties.AddPointInertiaOrigin(sm, sp, ixxO, iyyO, izzO, ixzO);
				asymRollKgM = asymRollKgM + sm * sp[0];
				asymYawArm = asymYawArm + sd * sp[0];

				if (cfg.m_iType == TYPE_ROCKET)
					hasRocketPod = true;
			}

			if (hasRocketPod)
			{
				float rm = Math.Max(m_iRockets, 0) * 6.2;
				vector rp = Vector(0.0, 1.65, 0.45);
				massKg = massKg + rm;
				massMoment = massMoment + rp * rm;
				F35R_MassProperties.AddPointInertiaOrigin(rm, rp, ixxO, iyyO, izzO, ixzO);
			}
		}

		IEntity owner = GetOwner();
		if (owner)
		{
			F35R_DropTankComponent tanks = F35R_DropTankComponent.Cast(owner.FindComponent(F35R_DropTankComponent));
			if (tanks && tanks.HasTanks())
			{
				float tm = tanks.GetTotalTankMassKg();
				float halfM = tm * 0.5;
				vector pL = Vector(-2.30, 1.72, -0.45);
				vector pR = Vector(2.30, 1.72, -0.45);
				massKg = massKg + tm;
				extFuelKg = tanks.GetExternalFuelKg();
				extCD0 = extCD0 + tanks.GetTotalTankDragCD0();
				massMoment = massMoment + pL * halfM + pR * halfM;
				F35R_MassProperties.AddPointInertiaOrigin(halfM, pL, ixxO, iyyO, izzO, ixzO);
				F35R_MassProperties.AddPointInertiaOrigin(halfM, pR, ixxO, iyyO, izzO, ixzO);
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Computes total carried weapons/ordnance/drop-tank mass (kg), external drag (CD0), and X-band RCS (m^2).
	void F35R_GetStoresMassDragAndRcs(out float massKg, out float extCD0, out float extRcsM2)
	{
		massKg = 0.0;
		extCD0 = 0.0;
		extRcsM2 = 0.0;

		if (m_aStations)
		{
			bool hasRocketPod = false;
			int count = m_aStations.Count();
			for (int i = 0; i < count; i++)
			{
				if ((m_iStoreMask & (1 << i)) == 0)
					continue;

				COC_F35_StoreConfig cfg = m_aStations[i];
				if (!cfg)
					continue;

				float sm = 0.0;
				float sd = 0.0;
				float sr = 0.0;
				F35R_LoadoutCatalog.EvaluateStore(cfg.m_sName, cfg.m_iType, cfg.m_bInBay, m_iRounds, sm, sd, sr);
				massKg += sm;
				extCD0 += sd;
				extRcsM2 += sr;

				if (cfg.m_iType == TYPE_ROCKET)
					hasRocketPod = true;
			}

			if (hasRocketPod)
				massKg += Math.Max(m_iRockets, 0) * 6.2;
		}

		IEntity owner = GetOwner();
		if (owner)
		{
			F35R_DropTankComponent tanks = F35R_DropTankComponent.Cast(owner.FindComponent(F35R_DropTankComponent));
			if (tanks && tanks.HasTanks())
			{
				massKg += tanks.GetTotalTankMassKg();
				extCD0 += tanks.GetTotalTankDragCD0();
				extRcsM2 += tanks.GetTotalTankRcsM2();
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	void F35R_GetStoresMassAndDrag(out float massKg, out float extCD0)
	{
		float rcsUnused = 0.0;
		F35R_GetStoresMassDragAndRcs(massKg, extCD0, rcsUnused);
	}

	//------------------------------------------------------------------------------------------------
	void F35R_GetAsymmetricStoreMoment(out float rollMomentKgM, out float yawDragArm)
	{
		rollMomentKgM = 0.0;
		yawDragArm = 0.0;
		if (!m_aStations)
			return;

		int count = m_aStations.Count();
		for (int i = 0; i < count; i++)
		{
			if ((m_iStoreMask & (1 << i)) == 0)
				continue;

			COC_F35_StoreConfig cfg = m_aStations[i];
			if (!cfg)
				continue;

			vector sp = GetStationLocalPos(cfg.m_sBone);
			if (Math.AbsFloat(sp[0]) < 0.01)
				continue;

			float sm = 0.0;
			float sd = 0.0;
			float sr = 0.0;
			F35R_LoadoutCatalog.EvaluateStore(cfg.m_sName, cfg.m_iType, cfg.m_bInBay, m_iRounds, sm, sd, sr);
			rollMomentKgM += sm * sp[0];
			yawDragArm += sd * sp[0];
		}
	}

	//------------------------------------------------------------------------------------------------
	void F35R_RequestNextLoadout()
	{
		if (IsAuthority())
		{
			ServerF35RNextLoadout();
			return;
		}

		Rpc(RpcAsk_F35R_NextLoadout);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_F35R_NextLoadout()
	{
		ServerF35RNextLoadout();
	}

	protected void ServerF35RNextLoadout()
	{
		if (!m_Flight || !m_Flight.m_bWeightOnWheels || m_Flight.GetSpeedKmh() > 5.0)
			return;

		ServerNextLoadout();
	}

	void F35R_CycleWeapon() { CycleWeapon(); }
	string F35R_GetSelectedWeaponName() { return GetSelectedName(); }
	int F35R_GetSelectedAmmoCount() { return GetSelectedCount(); }
}
