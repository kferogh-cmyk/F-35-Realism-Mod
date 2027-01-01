//------------------------------------------------------------------------------------------------
//! Non-destructive isolation overrides for Driftusy base-mod non-FM classes.
//!
//! When attached to our custom EFM F-35B (`F35EFM_ControllerComponent` present):
//!   1. `COC_F35_FlightComponent.EOnSimulate` & `EOnFrame` are bypassed 100%.
//!   2. Driftusy's legacy `COC_F35_HMD` (z-order 50), `COC_F35_Cockpit`, and `COC_F35_PilotFx`
//!      are never spawned (and forcibly hidden/destroyed if ever created).
//!   3. All 38 legacy `COC_F35_JetAction` cockpit prompts inherited from `COC_F35B_Base.et`
//!      are hidden & disabled on EFM aircraft.
//!   4. Non-FM exterior skeletal animations (canopy, gear, 3BSM nozzle, lift-fan door, bays,
//!      control surfaces, wheels, nosewheel steering) and weapon state flags stay synchronized
//!      directly from `F35_EFM` telemetry.
//!
//! Vanilla `COC_F35B_CAS.et` (no `F35EFM_ControllerComponent`) runs 100% untouched.
//------------------------------------------------------------------------------------------------
modded class COC_F35_FlightComponent
{
	protected bool m_bF35REfmActive;
	protected bool m_bF35REfmChecked;
	protected float m_fF35RCanopyAnim;
	protected float m_fF35RBaysAnim;
	protected float m_fF35RTyreMain;
	protected float m_fF35RTyreNose;
	protected F35R_SensorSuiteComponent m_F35RSensors;
	protected F35R_SystemsManagerComponent m_F35RSys;
	protected F35R_ElectricalBusComponent m_F35RBus;
	protected F35EFM_ControllerComponent m_F35REfm;
	protected bool m_bF35RPrevFire;

	//------------------------------------------------------------------------------------------------
	protected bool CheckF35REfm(IEntity owner)
	{
		if (!m_bF35REfmChecked && owner)
		{
			m_bF35REfmChecked = true;
			m_F35REfm = F35EFM_ControllerComponent.Cast(owner.FindComponent(F35EFM_ControllerComponent));
			m_bF35REfmActive = m_F35REfm != null;
			m_F35RSensors = F35R_SensorSuiteComponent.Cast(owner.FindComponent(F35R_SensorSuiteComponent));
			m_F35RSys = F35R_SystemsManagerComponent.Cast(owner.FindComponent(F35R_SystemsManagerComponent));
			m_F35RBus = F35R_ElectricalBusComponent.Cast(owner.FindComponent(F35R_ElectricalBusComponent));
		}
		return m_bF35REfmActive;
	}

	//------------------------------------------------------------------------------------------------
	F35R_SensorSuiteComponent F35R_GetSensors()
	{
		return m_F35RSensors;
	}

	//------------------------------------------------------------------------------------------------
	F35R_SystemsManagerComponent F35R_GetSystems()
	{
		return m_F35RSys;
	}

	//------------------------------------------------------------------------------------------------
	F35R_ElectricalBusComponent F35R_GetBus()
	{
		return m_F35RBus;
	}

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		CheckF35REfm(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnInit(IEntity owner)
	{
		if (CheckF35REfm(owner))
		{
			m_bShowHMD = false;
			if (!m_Signals)
				m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
			if (!m_Weapons)
				m_Weapons = COC_F35_WeaponsComponent.Cast(owner.FindComponent(COC_F35_WeaponsComponent));
			if (!s_aJets)
				s_aJets = {};
			if (!s_aJets.Contains(this))
				s_aJets.Insert(this);
			if (!System.IsConsoleApp())
			{
				if (!m_Audio)
					m_Audio = new COC_F35_Audio(this, m_Weapons);
				if (!m_Details)
					m_Details = new COC_F35_Details(owner, m_VapourTipPrefab, m_VapourLexPrefab, m_VapourConePrefab, m_VapourConeParticle, m_VapourTipParticle, m_VapourLexParticle, m_NavRedPrefab, m_NavGreenPrefab, m_NavWhitePrefab, m_DownwashParticle, m_DownwashWaterParticle, m_VapourWingParticle);
			}
			return;
		}
		super.EOnInit(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (m_bF35REfmActive)
		{
			if (s_aJets)
				s_aJets.RemoveItem(this);
			if (m_Audio)
			{
				m_Audio.StopAll();
				m_Audio = null;
			}
			m_Details = null;
		}
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnSimulate(IEntity owner, float timeSlice)
	{
		if (CheckF35REfm(owner))
			return;

		super.EOnSimulate(owner, timeSlice);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (CheckF35REfm(owner))
		{
			if (m_HMD)
			{
				m_HMD.Destroy();
				m_HMD = null;
			}
			if (m_Cockpit)
			{
				m_Cockpit.Destroy();
				m_Cockpit = null;
			}

			// Bridge live weapons/countermeasures, continuous jet audio, and 23 particle VFX from F35_EFM
			if (m_F35REfm)
			{
				float dt = Math.Clamp(timeSlice, 0.0, 0.1);
				F35EFM_TelemetryState tel = m_F35REfm.GetTelemetry();
				if (tel)
				{
					m_fG = tel.m_fNz;
					m_fAGL = tel.m_fAltitudeAGLM;
					if (m_F35RSys)
						m_fIpp = m_F35RSys.GetIppSpool01();

					// Local pilot weapon / countermeasure dispatch respecting Master Arm & bay interlocks
					if (!System.IsConsoleApp() && m_Weapons && m_F35REfm.IsLocalPlayerPilot())
					{
						if (m_F35REfm.ConsumeWeaponCycleEdge())
							m_Weapons.NextWeapon();
						if (m_F35REfm.ConsumeCountermeasureEdge())
							m_Weapons.RequestFlares();

						bool fireNow = m_F35REfm.IsWeaponFireCmd() && HasFlag(F_MASTERARM);
						if (fireNow || m_bF35RPrevFire)
						{
							InputManager im = GetGame().GetInputManager();
							if (im)
								m_Weapons.LocalInput(im, dt);
						}
						m_bF35RPrevFire = fireNow;
					}

					// Continuous F135 spool/AB/lift-fan/wind/canopy-muffling audio
					if (!System.IsConsoleApp())
					{
						if (m_Audio)
							m_Audio.Update(dt, m_F35REfm.IsLocalPlayerPilot());

						// 23 particle VFX: AB/mil glow, LEX/tip/wing vapors, sonic boom, STOVL downwash, lights
						if (m_Details)
						{
							bool lights = HasFlag(F_LIGHTS);
							bool strobes = lights && !HasFlag(F_NOSTROBE);
							m_Details.Update(dt, tel.m_fNz, tel.m_bEngineRunning, false, tel.m_fStovlBlend01, m_fRpm, tel.m_fAltitudeAGLM, m_fGearAnim, lights, strobes, tel.m_bWeightOnWheels);
						}
					}
				}
			}
			return;
		}
		super.EOnFrame(owner, timeSlice);
	}

	//------------------------------------------------------------------------------------------------
	//! Bridges non-FM visual state flags, weapon interlocks, and 19 exterior skeletal animation
	//! channels from F35_EFM telemetry (zero heap allocations after one-time PartAnimator init).
	void F35R_SyncExteriorFromEfm(
		IEntity owner,
		float dt,
		F35EFM_TelemetryState tel,
		bool battOn,
		bool ippOn,
		bool engOn,
		float canopyPos01,
		bool baysOpen,
		bool masterArm,
		bool lightsOn,
		bool strobesOn
	)
	{
		if (!owner || !tel)
			return;

		int s = 0;
		if (battOn)
			s = s | F_BATT;
		if (ippOn)
			s = s | F_IPP;
		if (engOn)
			s = s | F_ENGINE;
		if (tel.m_fGearAnim01 < 0.15)
			s = s | F_GEARUP;
		if (canopyPos01 > 0.5)
			s = s | F_CANOPY;
		if (baysOpen)
			s = s | F_BAYS;
		if (masterArm)
			s = s | F_MASTERARM;
		if (lightsOn)
			s = s | F_LIGHTS;
		if (!strobesOn)
			s = s | F_NOSTROBE;

		m_iState = s;
		m_bWeightOnWheels = tel.m_bWeightOnWheels;
		m_fRpm = tel.m_fN2Pct * 0.01 + tel.m_fAbBlend01 * 0.5;
		m_fStovlBlend = Math.Clamp(tel.m_fStovlBlend01, 0.0, 1.0);
		m_fGearAnim = Math.Clamp(1.0 - tel.m_fGearAnim01, 0.0, 1.0);

		float bayTarget = 0.0;
		if (baysOpen)
			bayTarget = 1.0;
		m_fF35RBaysAnim = m_fF35RBaysAnim + (bayTarget - m_fF35RBaysAnim) * Math.Min(1.0, dt * 3.0);
		m_fF35RCanopyAnim = Math.Clamp(canopyPos01, 0.0, 1.0);

		if (System.IsConsoleApp())
			return;

		if (!m_Signals)
			m_Signals = SignalsManagerComponent.Cast(owner.FindComponent(SignalsManagerComponent));
		if (!m_Signals)
			return;

		if (!m_PartAnim)
			m_PartAnim = new COC_F35_PartAnimator(false);
		if (!m_PartAnim.m_bReady)
		{
			if (m_aPartRows && m_aPartProfiles)
				m_PartAnim.Init(owner, m_aPartRows, m_aPartProfiles, m_Signals);
			if (!m_PartAnim.m_bReady)
				return;
		}

		float g = Math.Clamp(1.0 - tel.m_fGearAnim01, 0.0, 1.0);
		float stovl = m_fStovlBlend;
		float rollDist = 0.0;
		if (tel.m_bWeightOnWheels)
			rollDist = tel.m_fTASMs * dt;
		m_fF35RTyreMain -= rollDist * 2.2;
		m_fF35RTyreNose -= rollDist * 3.1;

		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_CANOPY, m_fF35RCanopyAnim);
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_GEAR_LEG, Math.Clamp(g / 0.85, 0.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_GEAR_DOOR, Math.Clamp((g - 0.82) / 0.18, 0.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_STOVL_DOOR, Math.Clamp(tel.m_fLiftFanDoor01, 0.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_STOVL_NOZZLE, Math.Clamp(tel.m_fNozzleDeg / 95.0, 0.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_STOVL_VANE, Math.Clamp((stovl - 0.35) / 0.55, 0.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_STOVL_SURF, Math.Clamp((stovl - 0.20) / 0.80, 0.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_BAYS, m_fF35RBaysAnim);
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_LADDER, 0.0);
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_PETALS, Math.Clamp(tel.m_fAbBlend01, 0.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_LEF, Math.Clamp(tel.m_fLEFDeg / 25.0, -1.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_SURF_L, Math.Clamp(tel.m_fFlaperonLDeg / 25.0, -1.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_SURF_R, Math.Clamp(tel.m_fFlaperonRDeg / 25.0, -1.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_TAIL_L, Math.Clamp(tel.m_fTaileronLDeg / 25.0, -1.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_TAIL_R, Math.Clamp(tel.m_fTaileronRDeg / 25.0, -1.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_RUDDER, Math.Clamp((tel.m_fRudderLDeg + tel.m_fRudderRDeg) / 50.0, -1.0, 1.0));
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_WHEEL_MAIN, m_fF35RTyreMain);
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_WHEEL_NOSE, m_fF35RTyreNose);
		m_PartAnim.SetChannel(COC_F35_PartAnimator.CH_NOSE_STEER, tel.m_fNoseSteerDeg);
		m_PartAnim.Apply();
	}
}

//------------------------------------------------------------------------------------------------
//! Completely suppress Driftusy's legacy COC_F35_HMD on any aircraft running F35_EFM or F35R systems.
//------------------------------------------------------------------------------------------------
modded class COC_F35_HMD
{
	override void Update(float dt)
	{
		if (m_Flight)
		{
			IEntity owner = m_Flight.GetOwner();
			if (owner && (owner.FindComponent(F35EFM_ControllerComponent) || owner.FindComponent(F35R_SystemsManagerComponent)))
			{
				if (m_wRoot)
					m_wRoot.SetVisible(false);
				return;
			}
		}
		super.Update(dt);
	}
}

//------------------------------------------------------------------------------------------------
//! Completely suppress all 38 legacy COC_F35_JetAction arcade cockpit prompts on EFM aircraft.
//! Vanilla Driftusy COC_F35B_CAS.et continues to show its original actions unchanged.
//------------------------------------------------------------------------------------------------
modded class COC_F35_JetAction
{
	override bool CanBeShownScript(IEntity user)
	{
		IEntity owner = GetOwner();
		if (owner && (owner.FindComponent(F35EFM_ControllerComponent) || owner.FindComponent(F35R_SystemsManagerComponent)))
			return false;
		return super.CanBeShownScript(user);
	}

	override bool CanBePerformedScript(IEntity user)
	{
		IEntity owner = GetOwner();
		if (owner && (owner.FindComponent(F35EFM_ControllerComponent) || owner.FindComponent(F35R_SystemsManagerComponent)))
			return false;
		return super.CanBePerformedScript(user);
	}
}
