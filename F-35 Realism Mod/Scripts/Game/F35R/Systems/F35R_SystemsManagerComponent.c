//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Systems", description: "Master F-35B DCS avionics & cockpit orchestrator bound directly to F35_EFM.")]
class F35R_SystemsManagerComponentClass : ScriptComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Master orchestrator connecting F35_EFM physics to:
//!   - F35R_ElectricalBusComponent (28V/270V cold-and-dark boot & starter inhibit)
//!   - F35R_LeftCockpitPanel (8-switch box + separated forward-left gear sub-panel w/ 3-green)
//!   - F35R_RightCockpitPanel (8 right switches + guarded fuel dump)
//!   - F35R_ClickableCockpit (Alt+C cursor toggle, 3D raycast, PCD ray-quad UV hit)
//!   - F35R_HmdsOverlay (layout-backed Gen III vHUD)
//!   - F35R_TouchscreenPCD (layout-backed 20x8 multi-portal touchscreen)
//!   - F35R_TactileFeedback (non-FFB AoA / Mach buffet & MIL/AB shake)
//!   - COC_F35_FlightComponent.F35R_SyncExteriorFromEfm (19 exterior animation channels)
//------------------------------------------------------------------------------------------------
class F35R_SystemsManagerComponent : ScriptComponent
{
	static const int SYS_GEN_AUTO = 1;
	static const int SYS_HYD_B_ISOL = 2;
	static const int SYS_ECS_OBOGS = 4;
	static const int SYS_FUEL_DUMP = 8;
	static const int SYS_RADAR_OPR = 16;
	static const int SYS_EOTS_OPR = 32;
	static const int SYS_RWR_OPR = 64;
	static const int SYS_EOTS_LASE = 128;

	static const int CAUT_CANOPY = 1;
	static const int CAUT_BINGO = 2;
	static const int CAUT_HYD_B = 4;
	static const int CAUT_SURGE = 8;
	static const int CAUT_PARK_BRK = 16;
	static const int CAUT_GEN_OFF = 32;
	static const int CAUT_OVER_G = 64;

	[Attribute("1", UIWidgets.CheckBox, "Spawn aircraft cold & dark.", category: "F35R Systems")]
	protected bool m_bStartColdAndDark;

	[RplProp()]
	protected int m_iSysFlags;

	[RplProp()]
	protected int m_iTacanChannel = 1;

	[RplProp()]
	protected int m_iLaserCode = 1688;

	protected F35EFM_ControllerComponent m_Efm;
	protected F35R_ElectricalBusComponent m_Bus;
	protected COC_F35_FlightComponent m_LegacyBridge;
	protected F35R_DropTankComponent m_Tanks;
	protected F35R_EotsLaserComponent m_Eots;
	protected SoundComponent m_Sound;
	protected RplComponent m_Rpl;
	protected bool m_bPrevDebugKey;
	protected bool m_bPrevCycleTankKey;
	protected bool m_bPrevJettTankKey;
	protected bool m_bPrevEotsPalKey;
	protected bool m_bPrevSelfLaseKey;

	// Cockpit subsystem state
	protected bool m_bIppOn;
	protected float m_fIppSpool01;
	protected bool m_bCanopyOpenCmd;
	protected float m_fCanopyPos01;
	protected bool m_bMasterArmCmd;
	protected bool m_bWeaponBaysOpen;
	protected bool m_bExtLightsOn;
	protected bool m_bEngGuardOpen;
	protected bool m_bArmGuardOpen;
	protected bool m_bEjectArmed;
	protected bool m_bCanopyJettisoned;
	protected float m_fBingoKg = 1000.0;
	protected float m_fPcdBright01 = 1.0;
	protected float m_fPanelBright01 = 0.8;
	protected float m_fVolume01 = 0.8;
	protected int m_iActiveCautions;
	protected int m_iAckedCautions;
	protected string m_sPrimaryAlert = "";
	protected bool m_bHasMasterWarning;

	// Local client-only visual & UI subsystems
	protected ref F35R_LeftCockpitPanel m_LeftPanel;
	protected ref F35R_RightCockpitPanel m_RightPanel;
	protected ref F35R_ClickableCockpit m_Click;
	protected ref F35R_HmdsOverlay m_Hmds;
	protected ref F35R_TouchscreenPCD m_Pcd;
	protected ref F35R_TactileFeedback m_Tactile;

	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		m_Efm = F35EFM_ControllerComponent.Cast(owner.FindComponent(F35EFM_ControllerComponent));
		m_Bus = F35R_ElectricalBusComponent.Cast(owner.FindComponent(F35R_ElectricalBusComponent));
		m_LegacyBridge = COC_F35_FlightComponent.Cast(owner.FindComponent(COC_F35_FlightComponent));
		m_Tanks = F35R_DropTankComponent.Cast(owner.FindComponent(F35R_DropTankComponent));
		m_Eots = F35R_EotsLaserComponent.Cast(owner.FindComponent(F35R_EotsLaserComponent));
		m_Sound = SoundComponent.Cast(owner.FindComponent(SoundComponent));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));

		if (m_bStartColdAndDark)
		{
			m_iSysFlags = SYS_GEN_AUTO | SYS_ECS_OBOGS;
			m_bIppOn = false;
			m_fIppSpool01 = 0.0;
			m_bCanopyOpenCmd = true;
			m_fCanopyPos01 = 1.0;
			m_bExtLightsOn = false;
			m_bMasterArmCmd = false;
			if (m_Efm)
				m_Efm.SetStarterInhibit(true);
		}
		else
		{
			m_iSysFlags = SYS_GEN_AUTO | SYS_ECS_OBOGS | SYS_RADAR_OPR | SYS_EOTS_OPR | SYS_RWR_OPR;
			m_bIppOn = false;
			m_fIppSpool01 = 0.0;
			m_bCanopyOpenCmd = false;
			m_fCanopyPos01 = 0.0;
			m_bExtLightsOn = true;
			m_bMasterArmCmd = false;
			if (m_Efm)
				m_Efm.SetStarterInhibit(false);
		}

		if (!System.IsConsoleApp())
		{
			m_LeftPanel = new F35R_LeftCockpitPanel(owner, m_Efm, this, m_Bus);
			m_RightPanel = new F35R_RightCockpitPanel(owner, m_Efm, this);
			m_Click = new F35R_ClickableCockpit(owner, m_Efm, this);
			m_Hmds = new F35R_HmdsOverlay(owner, m_Efm, this, m_Bus);
			m_Pcd = new F35R_TouchscreenPCD(owner, m_Efm, this, m_Bus);
			m_Tactile = new F35R_TactileFeedback(m_Efm, m_Sound);

			m_Click.SetPCD(m_Pcd);
			m_Hmds.SetClickable(m_Click);
		}

		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (m_Click)
			m_Click.Destroy();
		if (m_Hmds)
			m_Hmds.Destroy();
		if (m_Pcd)
			m_Pcd.Destroy();
		if (m_LeftPanel)
			m_LeftPanel.Destroy();
		if (m_RightPanel)
			m_RightPanel.Destroy();

		m_Click = null;
		m_Hmds = null;
		m_Pcd = null;
		m_LeftPanel = null;
		m_RightPanel = null;
		m_Tactile = null;
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!owner || !m_Efm)
			return;
		float dt = Math.Clamp(timeSlice, 0.0, 0.1);
		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		if (!tel)
			return;

		// 1. Canopy actuator (3.0 s transit)
		float canTgt = 0.0;
		if (m_bCanopyOpenCmd)
			canTgt = 1.0;
		if (m_fCanopyPos01 < canTgt)
			m_fCanopyPos01 = Math.Min(canTgt, m_fCanopyPos01 + dt / 3.0);
		else if (m_fCanopyPos01 > canTgt)
			m_fCanopyPos01 = Math.Max(canTgt, m_fCanopyPos01 - dt / 3.0);

		// 2. IPP spool & electrical coupling
		bool battOn = m_Bus && m_Bus.IsBatteryOn();
		if (battOn && m_bIppOn)
			m_fIppSpool01 = Math.Clamp(m_fIppSpool01 + dt / 5.5, 0.0, 1.0);
		else
			m_fIppSpool01 = Math.Clamp(m_fIppSpool01 - dt / 3.0, 0.0, 1.0);

		if (m_Bus)
		{
			m_Bus.SetIppGenOnlineServer(battOn && m_bIppOn && m_fIppSpool01 >= 0.85);
			bool mainGenReady = tel.m_fN2Pct >= 62.0 && HasSysFlag(SYS_GEN_AUTO);
			m_Bus.SetMainGenOnlineServer(mainGenReady);
			bool starterReady = (m_fIppSpool01 >= 0.85) || !tel.m_bWeightOnWheels || (tel.m_fN2Pct >= 50.0);
			m_Efm.SetStarterInhibit(!starterReady);
		}

		// 3. Real fuel dump (authority)
		if (HasSysFlag(SYS_FUEL_DUMP) && (!m_Rpl || m_Rpl.IsMaster()))
		{
			if (tel.m_fFuelKg > m_fBingoKg)
				m_Efm.DumpFuelKg(11.5 * dt);
		}

		// 3.5. Wire HYD B isolation switch directly into EFM actuators
		m_Efm.SetHydBIsolated(HasSysFlag(SYS_HYD_B_ISOL));

		// 4. Evaluate live ICAWS cautions & warnings
		EvaluateCautions(tel);

		// 5. Bridge non-FM exterior skeletal animations & weapon interlocks
		if (m_LegacyBridge)
		{
			m_LegacyBridge.F35R_SyncExteriorFromEfm(
				owner,
				dt,
				tel,
				battOn,
				m_bIppOn,
				tel.m_bEngineRunning,
				m_fCanopyPos01,
				m_bWeaponBaysOpen,
				m_bMasterArmCmd,
				m_bExtLightsOn,
				m_bExtLightsOn
			);
		}

		// 6. Client-only interactive cockpit, 3D panels, HMDS, PCD & tactile feedback
		if (System.IsConsoleApp())
			return;

		PollPilotHotkeys();

		int hoverId = -1;
		if (m_Click)
		{
			m_Click.Update(dt);
			hoverId = m_Click.GetHoveredHotspot();
		}
		if (m_LeftPanel)
			m_LeftPanel.Update(dt, hoverId);
		if (m_RightPanel)
			m_RightPanel.Update(dt);
		if (m_Pcd)
			m_Pcd.Update(dt);
		if (m_Hmds)
			m_Hmds.Update(dt);
		if (m_Tactile)
			m_Tactile.Update(dt);
	}

	//------------------------------------------------------------------------------------------------
	protected void PollPilotHotkeys()
	{
		if (System.IsConsoleApp() || !m_Efm || !m_Efm.IsLocalPlayerPilot())
			return;
		InputManager im = GetGame().GetInputManager();
		if (!im)
			return;

		im.ActivateContext("F35R_DebugContext");
		im.ActivateContext("F35_PilotCockpitContext");
		bool dbgKey = im.GetActionValue("F35_ToggleDebugTelemetry") > 0.5;
		if (dbgKey && !m_bPrevDebugKey && m_Hmds)
			m_Hmds.ToggleDebugTelemetry();
		m_bPrevDebugKey = dbgKey;

		bool ctKey = im.GetActionValue("F35R_CycleDropTanks") > 0.5;
		if (ctKey && !m_bPrevCycleTankKey && m_Tanks)
			m_Tanks.RequestCycleTankMode();
		m_bPrevCycleTankKey = ctKey;

		bool jtKey = im.GetActionValue("F35R_JettisonDropTanks") > 0.5;
		if (jtKey && !m_bPrevJettTankKey && m_Tanks)
			m_Tanks.RequestJettisonTanks();
		m_bPrevJettTankKey = jtKey;

		bool epKey = im.GetActionValue("F35R_CycleEotsPalette") > 0.5;
		if (epKey && !m_bPrevEotsPalKey && m_Eots)
			m_Eots.CycleThermalPalette();
		m_bPrevEotsPalKey = epKey;

		bool slKey = im.GetActionValue("F35R_ToggleSelfLase") > 0.5;
		if (slKey && !m_bPrevSelfLaseKey)
			RequestToggleSysFlag(SYS_EOTS_LASE);
		m_bPrevSelfLaseKey = slKey;
	}

	//------------------------------------------------------------------------------------------------
	protected void EvaluateCautions(F35EFM_TelemetryState tel)
	{
		int mask = 0;
		bool warn = false;
		string txt = "";

		if (tel.m_bCompressorSurge)
		{
			mask = mask | CAUT_SURGE;
			warn = true;
			txt = "ENGINE SURGE";
		}
		if (m_fCanopyPos01 > 0.1 && (tel.m_fN2Pct > 65.0 || tel.m_fCASMs > 12.0))
		{
			mask = mask | CAUT_CANOPY;
			warn = true;
			if (txt == "") txt = "CANOPY UNLOCKED";
		}
		if (tel.m_fNz > 6.8 || tel.m_fNz < -2.8)
		{
			mask = mask | CAUT_OVER_G;
			warn = true;
			if (txt == "") txt = "OVER G LIMIT";
		}
		if (tel.m_fFuelKg < m_fBingoKg && m_Bus && m_Bus.IsAvionicsPowered())
		{
			mask = mask | CAUT_BINGO;
			if (txt == "") txt = "BINGO FUEL";
		}
		if ((tel.m_fHydBPressure01 * 4000.0 < 1500.0 || HasSysFlag(SYS_HYD_B_ISOL)) && tel.m_bEngineRunning)
		{
			mask = mask | CAUT_HYD_B;
			if (txt == "") txt = "HYD B LOW";
		}
		if (m_Efm.IsParkingBrakeOn() && m_Efm.GetThrottleInput() > 0.45 && tel.m_bWeightOnWheels)
		{
			mask = mask | CAUT_PARK_BRK;
			if (txt == "") txt = "PARK BRAKE SET";
		}
		if (m_Bus && m_Bus.IsBatteryOn() && !m_Bus.IsMainGenOnline() && tel.m_bEngineRunning)
		{
			mask = mask | CAUT_GEN_OFF;
			if (txt == "") txt = "MAIN GEN OFF";
		}

		// Clear acks for conditions that resolved
		m_iAckedCautions = m_iAckedCautions & mask;
		m_iActiveCautions = mask;
		m_bHasMasterWarning = warn;
		m_sPrimaryAlert = txt;
	}

	// Server-authoritative switch command RPC (codes: 1=BATT, 2=IPP, 3=ENG, 4=CANOPY, 5=PARK, 6=LIGHTS, 7=ARM, 8=BAYS, 9=GEAR, 10=STOVL, 11=HYD_B_ISOL, 12=FUEL_DUMP)
	void RequestSwitchCmd(int cmdCode, bool state)
	{
		if (!m_Rpl || m_Rpl.IsMaster())
			ApplySwitchCmdServer(cmdCode, state);
		else
			Rpc(RpcAsk_SwitchCmd, cmdCode, state);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SwitchCmd(int cmdCode, bool state)
	{
		ApplySwitchCmdServer(cmdCode, state);
	}

	protected void ApplySwitchCmdServer(int cmdCode, bool state)
	{
		if (!m_Efm)
			return;
		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		if (cmdCode == 1 && m_Bus)
		{
			m_Bus.SetBatteryOnServer(state);
		}
		else if (cmdCode == 2)
		{
			if (m_Bus && m_Bus.IsBatteryOn())
				m_bIppOn = state;
			else
				m_bIppOn = false;
		}
		else if (cmdCode == 3)
		{
			if (!state || !m_Efm.IsStarterInhibited() || !tel || !tel.m_bWeightOnWheels)
				m_Efm.SetEngineStart(state);
		}
		else if (cmdCode == 4)
		{
			m_bCanopyOpenCmd = state;
		}
		else if (cmdCode == 5)
		{
			m_Efm.SetParkingBrake(state);
		}
		else if (cmdCode == 6)
		{
			m_bExtLightsOn = state;
		}
		else if (cmdCode == 7)
		{
			if (state && tel && tel.m_bWeightOnWheels)
				m_bMasterArmCmd = false;
			else
				m_bMasterArmCmd = state;
		}
		else if (cmdCode == 8)
		{
			m_bWeaponBaysOpen = state;
		}
		else if (cmdCode == 9)
		{
			if (state || !tel || !tel.m_bWeightOnWheels)
				m_Efm.SetGearDown(state);
		}
		else if (cmdCode == 10)
		{
			m_Efm.SetStovlMode(state);
		}
		else if (cmdCode == 11)
		{
			if (state)
				m_iSysFlags = m_iSysFlags | SYS_HYD_B_ISOL;
			else
				m_iSysFlags = m_iSysFlags & ~SYS_HYD_B_ISOL;
		}
		else if (cmdCode == 12)
		{
			if (state)
				m_iSysFlags = m_iSysFlags | SYS_FUEL_DUMP;
			else
				m_iSysFlags = m_iSysFlags & ~SYS_FUEL_DUMP;
		}
		if (m_Rpl && m_Rpl.IsMaster())
			Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	void ActivateHotspot(int id, bool rightClick)
	{
		if (!m_Efm)
			return;
		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();

		if (id == F35R_CockpitHotspots.ID_SW_BATT)
		{
			if (m_Bus)
			{
				bool next = !m_Bus.IsBatteryOn();
				RequestSwitchCmd(1, next);
				PlayEvent(next, "SOUND_COC_F35_VO_BATTON", "SOUND_COC_F35_SW_TOGGLE");
				if (next)
					PlaySoundRaw("SOUND_COC_F35_DISPLAYS_BOOT");
			}
		}
		else if (id == F35R_CockpitHotspots.ID_SW_IPP)
		{
			if (m_Bus && m_Bus.IsBatteryOn())
			{
				bool nextIpp = !m_bIppOn;
				RequestSwitchCmd(2, nextIpp);
				PlayEvent(nextIpp, "SOUND_COC_F35_VO_IPPSTART", "SOUND_COC_F35_IPP_STOP");
			}
		}
		else if (id == F35R_CockpitHotspots.ID_SW_ENG)
		{
			if (rightClick || !m_bEngGuardOpen)
			{
				m_bEngGuardOpen = !m_bEngGuardOpen;
				PlaySoundRaw("SOUND_COC_F35_SW_GUARD");
				return;
			}
			bool nextEng = !m_Efm.IsEngineStartCmd();
			if (nextEng && m_Efm.IsStarterInhibited() && tel && tel.m_bWeightOnWheels)
			{
				PlaySoundRaw("SOUND_COC_F35_MASTERCAUTION");
				return;
			}
			RequestSwitchCmd(3, nextEng);
			PlayEvent(nextEng, "SOUND_COC_F35_VO_ENGSTART", "SOUND_COC_F35_VO_ENGSHUT");
		}
		else if (id == F35R_CockpitHotspots.ID_SW_CANOPY)
		{
			bool nextCan = !m_bCanopyOpenCmd;
			RequestSwitchCmd(4, nextCan);
			PlayEvent(nextCan, "SOUND_COC_F35_CANOPY_OPEN", "SOUND_COC_F35_CANOPY_CLOSE");
		}
		else if (id == F35R_CockpitHotspots.ID_SW_PARKBRAKE)
		{
			RequestSwitchCmd(5, !m_Efm.IsParkingBrakeOn());
			PlaySwitchClickSound();
		}
		else if (id == F35R_CockpitHotspots.ID_SW_LIGHTS)
		{
			RequestSwitchCmd(6, !m_bExtLightsOn);
			PlaySwitchClickSound();
		}
		else if (id == F35R_CockpitHotspots.ID_SW_MASTER_ARM)
		{
			if (rightClick || !m_bArmGuardOpen)
			{
				m_bArmGuardOpen = !m_bArmGuardOpen;
				PlaySoundRaw("SOUND_COC_F35_SW_GUARD");
				return;
			}
			RequestSwitchCmd(7, !m_bMasterArmCmd);
			PlaySwitchClickSound();
		}
		else if (id == F35R_CockpitHotspots.ID_SW_STOVL)
		{
			RequestSwitchCmd(10, !m_Efm.IsStovlModeCmd());
			PlaySwitchClickSound();
		}
		else if (id == F35R_CockpitHotspots.ID_SW_GEAR)
		{
			bool nextDown = !m_Efm.IsGearDownCmd();
			if (!nextDown && tel && tel.m_bWeightOnWheels)
			{
				PlaySoundRaw("SOUND_COC_F35_MASTERCAUTION");
				return;
			}
			RequestSwitchCmd(9, nextDown);
			PlayEvent(nextDown, "SOUND_COC_F35_GEAR_DOWN", "SOUND_COC_F35_GEAR_UP");
		}
		else if (id >= F35R_CockpitHotspots.ID_SW_GEN_AUX && id <= F35R_CockpitHotspots.ID_SW_CAUT_ACK)
		{
			int rIdx = F35R_CockpitHotspots.RightIndex(id);
			HandleRightSwitch(rIdx);
		}
		else if (id == F35R_CockpitHotspots.ID_ROT_PCD_BRT)
		{
			AdjustPcdBrightness(0.2);
		}
		else if (id == F35R_CockpitHotspots.ID_ROT_PANEL_BRT)
		{
			m_fPanelBright01 = Math.Mod(m_fPanelBright01 + 0.25, 1.05);
			PlaySwitchClickSound();
		}
		else if (id == F35R_CockpitHotspots.ID_ROT_VOLUME)
		{
			m_fVolume01 = Math.Mod(m_fVolume01 + 0.25, 1.05);
			PlaySwitchClickSound();
		}
		else if (id == F35R_CockpitHotspots.ID_ROT_TACAN)
		{
			CycleTacan(1);
		}
		else if (id == F35R_CockpitHotspots.ID_ROT_LASER)
		{
			CycleLaserCode(1);
		}
		else if (id == F35R_CockpitHotspots.ID_HANDLE_EJECT)
		{
			if (!m_bEjectArmed)
			{
				m_bEjectArmed = true;
				PlaySoundRaw("SOUND_COC_F35_SW_GUARD");
				return;
			}
			RequestExecuteEjection();
		}
	}

	void RequestExecuteEjection()
	{
		if (!m_Rpl || m_Rpl.IsMaster())
			ExecuteEjectionServer();
		else
			Rpc(RpcAsk_ExecuteEjection);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ExecuteEjection()
	{
		ExecuteEjectionServer();
	}

	protected void ExecuteEjectionServer()
	{
		if (!m_Efm)
			return;
		m_bEjectArmed = false;
		m_bCanopyJettisoned = true;
		m_bCanopyOpenCmd = true;
		m_fCanopyPos01 = 1.0;
		PlaySoundRaw("SOUND_COC_F35_EJECT");

		IEntity pilot = m_Efm.GetPilotEntity();
		IEntity owner = GetOwner();
		if (pilot && owner)
		{
			ChimeraCharacter ch = ChimeraCharacter.Cast(pilot);
			if (ch)
			{
				CompartmentAccessComponent compAcc = ch.GetCompartmentAccessComponent();
				if (compAcc)
					compAcc.GetOutVehicle(EGetOutType.TELEPORT, -1, ECloseDoorAfterActions.LEAVE_OPEN, false);
			}
			vector ejectPos = owner.CoordToParent(Vector(0.0, 3.8, 4.2));
			pilot.SetOrigin(ejectPos);
			Physics pPhys = pilot.GetPhysics();
			if (pPhys && pPhys.IsDynamic())
			{
				vector upImpulse = owner.VectorToParent(Vector(0.0, 22.0, -2.0)) * pPhys.GetMass();
				pPhys.ApplyImpulse(upImpulse);
			}
		}
		if (m_Rpl && m_Rpl.IsMaster())
			Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	void ScrollHotspot(int id, float delta)
	{
		int step = 1;
		if (delta < 0.0)
			step = -1;
		if (id == F35R_CockpitHotspots.ID_ROT_PCD_BRT)
			AdjustPcdBrightness(step * 0.1);
		else if (id == F35R_CockpitHotspots.ID_ROT_TACAN)
			CycleTacan(step);
		else if (id == F35R_CockpitHotspots.ID_ROT_LASER)
			CycleLaserCode(step);
	}

	//------------------------------------------------------------------------------------------------
	void HandleRightSwitch(int rIdx)
	{
		if (rIdx == 0) ToggleSysFlag(SYS_GEN_AUTO);
		else if (rIdx == 1) ToggleSysFlag(SYS_HYD_B_ISOL);
		else if (rIdx == 2) ToggleSysFlag(SYS_ECS_OBOGS);
		else if (rIdx == 3) ToggleSysFlag(SYS_FUEL_DUMP);
		else if (rIdx == 4) ToggleSysFlag(SYS_RADAR_OPR);
		else if (rIdx == 5) ToggleSysFlag(SYS_EOTS_OPR);
		else if (rIdx == 6) ToggleSysFlag(SYS_RWR_OPR);
		else if (rIdx == 7) AcknowledgeMasterCaution();
		PlaySwitchClickSound();
	}

	//------------------------------------------------------------------------------------------------
	string GetHotspotStateText(int id)
	{
		if (id == F35R_CockpitHotspots.ID_SW_BATT)
		{
			if (m_Bus && m_Bus.IsBatteryOn()) return "ON (28V)";
			return "OFF";
		}
		if (id == F35R_CockpitHotspots.ID_SW_IPP)
		{
			if (m_bIppOn) return "ON " + Math.Round(m_fIppSpool01 * 100.0).ToString() + "%%";
			return "OFF";
		}
		if (id == F35R_CockpitHotspots.ID_SW_ENG)
		{
			if (!m_bEngGuardOpen) return "GUARD CLOSED (CLICK)";
			if (m_Efm && m_Efm.IsEngineStartCmd()) return "RUN";
			return "OFF";
		}
		if (id == F35R_CockpitHotspots.ID_SW_CANOPY)
		{
			if (m_bCanopyOpenCmd) return "OPEN";
			return "CLOSED";
		}
		if (id == F35R_CockpitHotspots.ID_SW_PARKBRAKE)
		{
			if (m_Efm && m_Efm.IsParkingBrakeOn()) return "SET";
			return "RELEASED";
		}
		if (id == F35R_CockpitHotspots.ID_SW_LIGHTS)
		{
			if (m_bExtLightsOn) return "ON";
			return "OFF";
		}
		if (id == F35R_CockpitHotspots.ID_SW_MASTER_ARM)
		{
			if (!m_bArmGuardOpen) return "GUARD CLOSED (CLICK)";
			if (m_bMasterArmCmd) return "ARMED";
			return "SAFE";
		}
		if (id == F35R_CockpitHotspots.ID_SW_STOVL)
		{
			if (m_Efm && m_Efm.IsStovlModeCmd()) return "STOVL";
			return "CTOL";
		}
		if (id == F35R_CockpitHotspots.ID_SW_GEAR)
		{
			if (m_Efm && m_Efm.IsGearDownCmd()) return "DOWN";
			return "UP";
		}
		if (id == F35R_CockpitHotspots.ID_ROT_TACAN)
			return "CH " + m_iTacanChannel.ToString() + "X";
		if (id == F35R_CockpitHotspots.ID_ROT_LASER)
			return "CODE " + m_iLaserCode.ToString();
		return "";
	}

	//------------------------------------------------------------------------------------------------
	// Public System Actions & Getters
	//------------------------------------------------------------------------------------------------
	void ToggleStovlMode()
	{
		if (!m_Efm) return;
		F35EFM_TelemetryState tel = m_Efm.GetTelemetry();
		bool next = !m_Efm.IsStovlModeCmd();
		if (next && tel && tel.m_fCASMs * 1.943844 > 250.0)
		{
			PlaySoundRaw("SOUND_COC_F35_MASTERCAUTION");
			return;
		}
		m_Efm.SetStovlMode(next);
		PlayEvent(next, "SOUND_COC_F35_VO_HOVERMODE", "SOUND_COC_F35_VO_JETMODE");
	}

	void ToggleMasterArm()
	{
		m_bMasterArmCmd = !m_bMasterArmCmd;
		PlaySwitchClickSound();
	}

	void ToggleWeaponBays()
	{
		m_bWeaponBaysOpen = !m_bWeaponBaysOpen;
		PlayEvent(m_bWeaponBaysOpen, "SOUND_COC_F35_BAY_OPEN", "SOUND_COC_F35_BAY_CLOSE");
	}

	void ToggleSysFlag(int flag)
	{
		if ((m_iSysFlags & flag) != 0)
			m_iSysFlags = m_iSysFlags & ~flag;
		else
			m_iSysFlags = m_iSysFlags | flag;
		if (m_Rpl && m_Rpl.IsMaster())
			Replication.BumpMe();
	}

	void SetSysFlag(int flag, bool on)
	{
		if (on)
			m_iSysFlags = m_iSysFlags | flag;
		else
			m_iSysFlags = m_iSysFlags & ~flag;
		if (m_Rpl && m_Rpl.IsMaster())
			Replication.BumpMe();
	}

	void RequestToggleSysFlag(int flag) { ToggleSysFlag(flag); }
	void RequestSetSysFlag(int flag, bool on) { SetSysFlag(flag, on); }
	void RequestAckCaution() { AcknowledgeMasterCaution(); }
	void ToggleEotsLase() { ToggleSysFlag(SYS_EOTS_LASE); }
	float GetBusVolts()
	{
		if (m_Bus)
			return m_Bus.GetBusVoltage270V();
		return 0.0;
	}

	bool HasSysFlag(int flag)
	{
		return (m_iSysFlags & flag) != 0;
	}

	void AdjustBingoKg(float deltaKg)
	{
		m_fBingoKg = Math.Clamp(m_fBingoKg + deltaKg, 400.0, 4000.0);
	}

	void AdjustPcdBrightness(float delta)
	{
		m_fPcdBright01 = Math.Clamp(m_fPcdBright01 + delta, 0.2, 1.0);
		PlaySwitchClickSound();
	}

	void CycleTacan(int delta)
	{
		m_iTacanChannel += delta;
		if (m_iTacanChannel > 126) m_iTacanChannel = 1;
		if (m_iTacanChannel < 1) m_iTacanChannel = 126;
		PlaySwitchClickSound();
	}

	void CycleLaserCode(int delta)
	{
		m_iLaserCode += delta;
		if (m_iLaserCode > 1788) m_iLaserCode = 1111;
		if (m_iLaserCode < 1111) m_iLaserCode = 1788;
		PlaySwitchClickSound();
	}

	void AcknowledgeMasterCaution()
	{
		m_iAckedCautions = m_iActiveCautions;
	}

	void PlaySwitchClickSound()
	{
		PlaySoundRaw("SOUND_COC_F35_SW_TOGGLE");
	}

	protected void PlayEvent(bool on, string onEv, string offEv)
	{
		if (on)
			PlaySoundRaw(onEv);
		else
			PlaySoundRaw(offEv);
	}

	protected void PlaySoundRaw(string ev)
	{
		if (System.IsConsoleApp() || !m_Sound || ev == "")
			return;
		if (m_fVolume01 <= 0.01)
			return;
		FWS_Volume.Set(m_fVolume01);
		SignalsManagerComponent sig = SignalsManagerComponent.Cast(GetOwner().FindComponent(SignalsManagerComponent));
		if (sig)
		{
			int volSig = sig.AddOrFindSignal("efm_audio_vol");
			sig.SetSignalValue(volSig, m_fVolume01);
		}
		m_Sound.SoundEvent(ev);
	}

	bool IsIppOn() { return m_bIppOn; }
	float GetIppSpool01() { return m_fIppSpool01; }
	bool IsCanopyOpenCmd() { return m_bCanopyOpenCmd; }
	float GetCanopyPos01() { return m_fCanopyPos01; }
	bool IsMasterArmOn() { return m_bMasterArmCmd; }
	bool IsWeaponBaysOpen() { return m_bWeaponBaysOpen; }
	bool IsExtLightsOn() { return m_bExtLightsOn; }
	bool IsEngGuardOpen() { return m_bEngGuardOpen; }
	bool IsArmGuardOpen() { return m_bArmGuardOpen; }
	float GetBingoKg() { return m_fBingoKg; }
	int GetTacanChannel() { return m_iTacanChannel; }
	int GetLaserCode() { return m_iLaserCode; }
	int GetActiveCautions() { return m_iActiveCautions; }
	bool HasUnackedCaution() { return (m_iActiveCautions & ~m_iAckedCautions) != 0; }
	bool HasMasterWarning() { return m_bHasMasterWarning; }
	string GetPrimaryAlertText() { return m_sPrimaryAlert; }
	float GetObogsPct()
	{
		if (!HasSysFlag(SYS_ECS_OBOGS))
			return 28.0;
		if (m_Efm)
		{
			F35EFM_TelemetryState t = m_Efm.GetTelemetry();
			if (t)
			{
				// ECS bleed air pressure scales with engine N2 core speed
				float bleed = Math.Clamp((t.m_fN2Pct - 35.0) / 35.0, 0.0, 1.0);
				return 35.0 + 61.0 * bleed;
			}
		}
		return 94.0;
	}
	float GetPcdBrightness() { return m_fPcdBright01; }
	F35R_TouchscreenPCD GetLocalPcd() { return m_Pcd; }
	F35R_RightCockpitPanel GetRightPanel() { return m_RightPanel; }
}
