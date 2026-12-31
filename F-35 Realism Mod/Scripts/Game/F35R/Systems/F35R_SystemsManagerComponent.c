//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Systems", description: "Server-authoritative DCS backend aircraft systems (270V/28V Elec, Dual Hyd, ECS/PTMS/OBOGS, F135 EGT/Oil/LiftFan, Fuel Dump/Bingo, Avionics/Laser/TACAN, Master Caution ICAS).")]
class F35R_SystemsManagerComponentClass : ScriptComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Replicated, server-authoritative DCS-style backend systems simulation for the F-35B.
//!
//! Network footprint: exactly 2 replicated ints (`m_iSysFlags`, `m_iAvionicsPacked`).
//! Simulation cadence: 10 Hz (`0.1 s` accumulator).
//! Dedicated-server hygiene: 3D right-console panel and PCD references are created only when
//! `!System.IsConsoleApp()`.
//------------------------------------------------------------------------------------------------
class F35R_SystemsManagerComponent : ScriptComponent
{
	//------------------------------------------------------------------------------------------------
	// Replicated system switch bitmasks (`m_iSysFlags`)
	//------------------------------------------------------------------------------------------------
	static const int SYS_GEN_AUTO = 1;
	static const int SYS_HYD_ISOL = 2;
	static const int SYS_ECS_OBOGS = 4;
	static const int SYS_FUEL_DUMP = 8;
	static const int SYS_RADAR_OPR = 16;
	static const int SYS_EOTS_OPR = 32;
	static const int SYS_RWR_OPR = 64;
	static const int SYS_TACAN_BAND_Y = 128;
	static const int SYS_BIT_ACTIVE = 256;
	static const int SYS_CAUT_ACK = 512;
	static const int SYS_EOTS_LASE = 1024;

	//------------------------------------------------------------------------------------------------
	// ICAS active caution bitmasks (`m_iActiveCautions`, computed locally at 10 Hz)
	//------------------------------------------------------------------------------------------------
	static const int CAUT_BINGO = 1;
	static const int CAUT_VL_OVWT = 2;
	static const int CAUT_HYD_LOW = 4;
	static const int CAUT_PAO_HOT = 8;
	static const int CAUT_OBOGS_OFF = 16;
	static const int CAUT_BATT_LOW = 32;
	static const int CAUT_GEN_OFF = 64;
	static const int CAUT_FUEL_DUMP = 128;

	//------------------------------------------------------------------------------------------------
	// `m_iAvionicsPacked` layout:
	//   bits  0..11 (0xFFF) : 4-digit laser code (1111..1888, default 1688)
	//   bits 12..18 (0x7F)  : TACAN channel (1..126, default 44)
	//   bits 19..24 (0x3F)  : Bingo fuel in 100 kg steps (5..60, default 12 = 1200 kg)
	//   bits 25..27 (0x7)   : Steerpoint index (0..7, 0 = HOME)
	//------------------------------------------------------------------------------------------------
	static const int DEFAULT_AVIONICS_PACKED = 1688 | (44 << 12) | (12 << 19);
	static const float SIM_INTERVAL_S = 0.1;

	[RplProp()]
	protected int m_iSysFlags = SYS_GEN_AUTO;

	[RplProp()]
	protected int m_iAvionicsPacked = DEFAULT_AVIONICS_PACKED;

	[Attribute("0", UIWidgets.CheckBox, "Require F-35 Gen III HMDS helmet for full HOBS HMDS cueing.", category: "F35R Avionics")]
	protected bool m_bRequireHmdsHelmet;

	protected COC_F35_FlightComponent m_Flight;
	protected F35R_ElectricalBusComponent m_Bus;
	protected F35R_FlightModelComponent m_FM;
	protected F35R_DropTankComponent m_Tanks;
	protected RplComponent m_Rpl;
	protected bool m_bAutoStartRadarPending;

	protected float m_fSimAccum;

	// Simulated subsystem state
	protected float m_fBattSoc = 100.0;
	protected float m_fBusVolts;
	protected float m_fGenLoadPct;

	protected float m_fHydAPsi;
	protected float m_fHydBPsi;

	protected float m_fCabinAltFt;
	protected float m_fObogsPct;
	protected float m_fPaoCoolantC = 28.0;

	protected float m_fEgtC = 15.0;
	protected float m_fOilPsi;
	protected float m_fNozzleDeg;
	protected float m_fLiftFanShp;
	protected float m_fBitProgress;

	protected int m_iActiveCautions;
	protected int m_iPrevCautions;

	// Local-only cockpit UI/panel references (never replicated)
	protected COC_F35_PCD m_LocalPcd;
	protected ref F35R_RightCockpitPanel m_RightPanel;
	protected int m_iPanelBacklightMode = 1;
	protected ref F35R_ClickableCockpit m_ClickableCockpit;

	//------------------------------------------------------------------------------------------------
	// Lifecycle
	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		m_Flight = COC_F35_FlightComponent.Cast(owner.FindComponent(COC_F35_FlightComponent));
		m_Bus = F35R_ElectricalBusComponent.Cast(owner.FindComponent(F35R_ElectricalBusComponent));
		m_FM = F35R_FlightModelComponent.Cast(owner.FindComponent(F35R_FlightModelComponent));
		m_Tanks = F35R_DropTankComponent.Cast(owner.FindComponent(F35R_DropTankComponent));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));

		SetEventMask(owner, EntityEvent.FRAME);
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (m_RightPanel)
		{
			m_RightPanel.Destroy();
			m_RightPanel = null;
		}

		if (m_ClickableCockpit)
		{
			m_ClickableCockpit.Destroy();
			m_ClickableCockpit = null;
		}

		m_LocalPcd = null;
		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		// Right-console 3D switch panel (clients only, distance-culled 40 m / 70 m)
		if (!System.IsConsoleApp() && m_Flight)
		{
			vector camPos = vector.Zero;
			CameraManager cm = GetGame().GetCameraManager();
			bool hasCam = false;
			if (cm && cm.CurrentCamera())
			{
				camPos = cm.CurrentCamera().GetOrigin();
				hasCam = true;
			}

			if (hasCam)
			{
				float d2 = vector.DistanceSq(camPos, owner.GetOrigin());
				if (!m_RightPanel && d2 < 1600.0)
				{
					m_RightPanel = new F35R_RightCockpitPanel(m_Flight, this);
					m_RightPanel.SetBacklightMode(m_iPanelBacklightMode);
				}
				else if (m_RightPanel && d2 > 4900.0)
				{
					m_RightPanel.Destroy();
					m_RightPanel = null;
				}

				// Session 2: DCS mouse-cursor clickable cockpit (local pilot only).
				if (!m_ClickableCockpit && d2 < 1600.0)
					m_ClickableCockpit = new F35R_ClickableCockpit(m_Flight, this);
				else if (m_ClickableCockpit && d2 > 4900.0)
				{
					m_ClickableCockpit.Destroy();
					m_ClickableCockpit = null;
				}
			}

			if (m_RightPanel)
				m_RightPanel.Update(timeSlice);
			if (m_ClickableCockpit)
				m_ClickableCockpit.Update(timeSlice);
		}

		// Backend subsystem simulation at 10 Hz
		float dt = Math.Min(timeSlice, 0.25);
		m_fSimAccum += dt;
		if (m_fSimAccum < SIM_INTERVAL_S)
			return;

		float stepDt = m_fSimAccum;
		m_fSimAccum = 0;
		SimulateSystems(stepDt);
	}

	//------------------------------------------------------------------------------------------------
	// 10 Hz Physical Subsystem Simulation
	//------------------------------------------------------------------------------------------------
	protected void SimulateSystems(float dt)
	{
		bool destroyed = !m_Flight || m_Flight.IsDestroyed();
		EF35R_PowerState pwr = EF35R_PowerState.OFF;
		if (m_Bus)
			pwr = m_Bus.GetPowerState();
		else if (m_Flight && m_Flight.IsAvionicsPowered())
			pwr = EF35R_PowerState.BATT;

		if (destroyed)
			pwr = EF35R_PowerState.OFF;

		bool avionicsOn = pwr >= EF35R_PowerState.BATT;
		bool ippOn = pwr >= EF35R_PowerState.IPP;
		bool mainGenOn = pwr == EF35R_PowerState.MAIN_GEN;
		bool emerPwr = m_Bus && !destroyed && m_Bus.IsEmergencyPowerActive();
		if (emerPwr && IsAuthority() && HasSysFlag(SYS_RADAR_OPR))
			SetSysFlagServer(SYS_RADAR_OPR, false);
		if (m_bAutoStartRadarPending && mainGenOn && IsAuthority())
		{
			m_bAutoStartRadarPending = false;
			SetSysFlagServer(SYS_RADAR_OPR, true);
		}
		bool genAuto = HasSysFlag(SYS_GEN_AUTO);
		bool hydIsol = HasSysFlag(SYS_HYD_ISOL);
		bool ecsOn = HasSysFlag(SYS_ECS_OBOGS) && avionicsOn;
		bool radarOn = HasSysFlag(SYS_RADAR_OPR) && mainGenOn;
		bool eotsOn = HasSysFlag(SYS_EOTS_OPR) && avionicsOn;
		bool rwrOn = HasSysFlag(SYS_RWR_OPR) && avionicsOn;
		bool fuelDump = HasSysFlag(SYS_FUEL_DUMP);

		// Auto-clear self-designator if EOTS or avionics lose power
		if (IsAuthority() && HasSysFlag(SYS_EOTS_LASE) && (!avionicsOn || !HasSysFlag(SYS_EOTS_OPR)))
			SetSysFlagServer(SYS_EOTS_LASE, false);

		// --- Electrical (270V DC / 28V DC bus, battery SoC, generator load) ---
		float loadPct = 0.0;
		if (avionicsOn)
		{
			loadPct = 18.0;
			if (ecsOn)
				loadPct += 14.0;
			if (radarOn)
				loadPct += 26.0;
			if (eotsOn)
				loadPct += 11.0;
			if (rwrOn)
				loadPct += 9.0;
			if (m_Flight && m_Flight.m_fStovlBlend > 0.1)
				loadPct += 12.0;
		}

		if (mainGenOn && genAuto)
		{
			m_fBusVolts = 270.0;
			m_fGenLoadPct = Math.Clamp(loadPct, 0.0, 100.0);
			m_fBattSoc = Math.Min(100.0, m_fBattSoc + 1.8 * dt);
		}
		else if (ippOn)
		{
			m_fBusVolts = 28.0;
			m_fGenLoadPct = Math.Clamp(loadPct * 0.5, 0.0, 100.0);
			m_fBattSoc = Math.Min(100.0, m_fBattSoc + 0.6 * dt);
		}
		else if (emerPwr)
		{
			// 28 V emergency bus: radar/weapons shed, EFI/HMDS/CLAW/FWS stay alive
			m_fBusVolts = 28.0;
			m_fGenLoadPct = 0.0;
			float emerDrain = 0.05 + loadPct * 0.002;
			m_fBattSoc = Math.Max(0.0, m_fBattSoc - emerDrain * dt);
		}
		else if (avionicsOn)
		{
			m_fBusVolts = 27.8 - (100.0 - m_fBattSoc) * 0.05;
			m_fGenLoadPct = 0.0;
			float drain = 0.08 + loadPct * 0.004;
			m_fBattSoc = Math.Max(0.0, m_fBattSoc - drain * dt);
		}
		else
		{
			m_fBusVolts = 0.0;
			m_fGenLoadPct = 0.0;
		}

		// --- Dual Hydraulics (HYD A / HYD B, 4000 PSI nominal, transient sag) ---
		float hydTargetA = 0.0;
		float hydTargetB = 0.0;
		if (mainGenOn)
		{
			hydTargetA = 4000.0;
			hydTargetB = 4000.0;
		}
		else if (ippOn)
		{
			hydTargetA = 2800.0;
			hydTargetB = 2800.0;
		}
		else if (emerPwr)
		{
			hydTargetA = 2600.0;
			hydTargetB = 0.0;
		}

		if (hydIsol)
			hydTargetB = 0.0;

		if (m_Flight && hydTargetA > 0)
		{
			float sag = 0.0;
			if (m_Flight.m_fGearAnim > 0.02 && m_Flight.m_fGearAnim < 0.98)
				sag += 260.0;
			if (m_Flight.m_fStovlBlend > 0.05 && m_Flight.m_fStovlBlend < 0.95)
				sag += 220.0;
			if (Math.AbsFloat(m_Flight.m_fG) > 4.0)
				sag += (Math.AbsFloat(m_Flight.m_fG) - 4.0) * 90.0;
			hydTargetA = Math.Max(0.0, hydTargetA - sag);
			if (!hydIsol)
				hydTargetB = Math.Max(0.0, hydTargetB - sag * 0.8);
		}

		float hydRate = Math.Clamp(dt * 2.5, 0.0, 1.0);
		m_fHydAPsi = m_fHydAPsi + (hydTargetA - m_fHydAPsi) * hydRate;
		m_fHydBPsi = m_fHydBPsi + (hydTargetB - m_fHydBPsi) * hydRate;

		// --- ECS / PTMS / OBOGS ---
		float altM = 0.0;
		if (m_Flight && m_Flight.GetOwner())
			altM = Math.Max(m_Flight.GetOwner().GetOrigin()[1], 0.0);
		float altFt = altM * 3.28084;

		if (ecsOn)
		{
			float cabTarget = 0.0;
			if (altFt > 8000.0)
				cabTarget = Math.Max(8000.0, altFt - 11500.0); // ~5.0 psi differential approx
			m_fCabinAltFt = m_fCabinAltFt + (cabTarget - m_fCabinAltFt) * Math.Clamp(dt * 0.5, 0.0, 1.0);
			m_fObogsPct = m_fObogsPct + (94.0 - m_fObogsPct) * Math.Clamp(dt * 1.5, 0.0, 1.0);
		}
		else
		{
			m_fCabinAltFt = m_fCabinAltFt + (altFt - m_fCabinAltFt) * Math.Clamp(dt * 0.8, 0.0, 1.0);
			m_fObogsPct = Math.Max(0.0, m_fObogsPct - 18.0 * dt);
		}

		// Ambient outside air temperature from live atmosphere
		float oatC = 15.0;
		if (m_FM)
			oatC = Math.Clamp(m_FM.GetOatC(), -30.0, 50.0);

		// PAO liquid-cooling loop (heats up if Radar/EOTS run without ECS)
		float paoTarget = Math.Max(oatC + 10.0, 5.0);
		if (radarOn || eotsOn)
		{
			if (ecsOn)
				paoTarget = Math.Max(oatC + 20.0, 32.0);
			else
				paoTarget = 88.0;
		}
		float paoTau = 0.12;
		if (paoTarget > m_fPaoCoolantC && !ecsOn)
			paoTau = 0.25;
		m_fPaoCoolantC = m_fPaoCoolantC + (paoTarget - m_fPaoCoolantC) * Math.Clamp(dt * paoTau, 0.0, 1.0);

		// --- F135-PW-600 Engine & Rolls-Royce LiftSystem Telemetry ---
		float rpm = 0.0;
		float stovlBlend = 0.0;
		float hoverDem = 0.0;
		if (m_Flight)
		{
			rpm = m_Flight.m_fRpm;
			stovlBlend = m_Flight.m_fStovlBlend;
			hoverDem = m_Flight.F35R_GetHoverDemand();
		}

		float egtTarget = oatC;
		if (rpm > 0.02)
		{
			if (rpm <= 1.0)
				egtTarget = 180.0 + 620.0 * rpm;
			else
				egtTarget = 800.0 + 560.0 * Math.Clamp(rpm - 1.0, 0.0, 0.5);
		}
		m_fEgtC = m_fEgtC + (egtTarget - m_fEgtC) * Math.Clamp(dt * 1.4, 0.0, 1.0);

		float oilTarget = 0.0;
		if (rpm > 0.05)
			oilTarget = Math.Clamp(18.0 + 67.0 * Math.Min(rpm, 1.0), 0.0, 85.0);
		m_fOilPsi = m_fOilPsi + (oilTarget - m_fOilPsi) * Math.Clamp(dt * 2.0, 0.0, 1.0);

		float nozzleTarget = stovlBlend * 95.0;
		m_fNozzleDeg = m_fNozzleDeg + (nozzleTarget - m_fNozzleDeg) * Math.Clamp(dt * 4.0, 0.0, 1.0);

		float shpTarget = 0.0;
		if (stovlBlend > 0.02 && rpm > 0.2)
			shpTarget = 29000.0 * stovlBlend * Math.Clamp(hoverDem, 0.15, 1.0) * Math.Clamp(rpm, 0.0, 1.0);
		m_fLiftFanShp = m_fLiftFanShp + (shpTarget - m_fLiftFanShp) * Math.Clamp(dt * 3.0, 0.0, 1.0);

		// --- BIT Self-Test (4 s cycle) ---
		if (HasSysFlag(SYS_BIT_ACTIVE))
		{
			m_fBitProgress = Math.Min(1.0, m_fBitProgress + dt * 0.25);
			if (m_fBitProgress >= 1.0 && IsAuthority())
				SetSysFlagServer(SYS_BIT_ACTIVE, false);
		}

		// --- Server-Authoritative Fuel Dump (18 kg/s, stops at Bingo total fuel) ---
		float fuelKg = 0.0;
		if (m_Flight)
			fuelKg = m_Flight.F35R_GetFuelKg();

		float extFuelKg = 0.0;
		if (m_Tanks && m_Tanks.HasTanks())
			extFuelKg = m_Tanks.GetExternalFuelKg();

		float totalFuelKg = fuelKg + extFuelKg;
		int bingoKg = GetBingoFuelKg();
		if (IsAuthority() && fuelDump && m_Flight)
		{
			if (totalFuelKg > bingoKg && fuelKg > 100.0 && !destroyed)
				m_Flight.F35R_ConsumeFuelServer(18.0 * dt);
			else
				SetSysFlagServer(SYS_FUEL_DUMP, false);
		}

		// --- ICAS Master Caution Evaluation ---
		int caut = 0;
		if (avionicsOn && !destroyed)
		{
			if (totalFuelKg <= bingoKg && totalFuelKg > 0)
				caut = caut | CAUT_BINGO;

			if (m_FM && m_FM.GetGrossWeightKg() > m_FM.GetMaxVerticalLandingKg())
				caut = caut | CAUT_VL_OVWT;

			if ((mainGenOn || ippOn) && (m_fHydAPsi < 2200.0 || (!hydIsol && m_fHydBPsi < 2200.0)))
				caut = caut | CAUT_HYD_LOW;

			if (m_fPaoCoolantC > 72.0)
				caut = caut | CAUT_PAO_HOT;

			if (altM > 3050.0 && m_fObogsPct < 75.0)
				caut = caut | CAUT_OBOGS_OFF;

			if (m_fBattSoc < 35.0)
				caut = caut | CAUT_BATT_LOW;

			if (mainGenOn && !genAuto)
				caut = caut | CAUT_GEN_OFF;

			if (fuelDump)
				caut = caut | CAUT_FUEL_DUMP;
		}

		// Newly appearing caution bit clears ACK so Master Caution flashes again & chimes locally
		int newlySet = caut & ~m_iPrevCautions;
		m_iPrevCautions = caut;
		m_iActiveCautions = caut;
		if (newlySet != 0)
		{
			if (IsAuthority() && HasSysFlag(SYS_CAUT_ACK))
				SetSysFlagServer(SYS_CAUT_ACK, false);

			if (!System.IsConsoleApp() && m_Flight && m_Flight.IsLocalPilot())
			{
				SoundComponent snd = COC_F35_Audio.FindSound(GetOwner());
				if (snd)
					snd.SoundEvent("SOUND_COC_F35_SW_TOGGLE");
			}
		}
	}

	//------------------------------------------------------------------------------------------------
	//! Server helper: bring online standard combat avionics when auto-start sequence runs.
	void ServerApplyReadyToFlySystems()
	{
		if (!IsAuthority())
			return;

		int enableMask = SYS_GEN_AUTO | SYS_ECS_OBOGS | SYS_RWR_OPR | SYS_EOTS_OPR;
		SetSysFlagServer(enableMask, true);
		m_bAutoStartRadarPending = true;
	}

	//------------------------------------------------------------------------------------------------
	//! Server helper: stow active emitters and dump valves on shutdown (keep GEN in AUTO).
	void ServerApplyShutdownSystems()
	{
		if (!IsAuthority())
			return;

		m_bAutoStartRadarPending = false;
		int clearMask = SYS_RADAR_OPR | SYS_EOTS_OPR | SYS_EOTS_LASE | SYS_FUEL_DUMP | SYS_BIT_ACTIVE;
		SetSysFlagServer(clearMask, false);
	}

	//------------------------------------------------------------------------------------------------
	// Server-Authoritative RPCs
	//------------------------------------------------------------------------------------------------
	void RequestToggleSysFlag(int flag)
	{
		if (IsAuthority())
		{
			ServerToggleSysFlag(flag);
			return;
		}

		Rpc(RpcAsk_ToggleSysFlag, flag);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_ToggleSysFlag(int flag)
	{
		ServerToggleSysFlag(flag);
	}

	//------------------------------------------------------------------------------------------------
	//! Session 2: explicit ON/OFF request for DCS-style left/right mouse switch operation.
	void RequestSetSysFlag(int flag, bool enabled)
	{
		if (IsAuthority())
		{
			ServerSetSysFlag(flag, enabled);
			return;
		}

		Rpc(RpcAsk_SetSysFlag, flag, enabled);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SetSysFlag(int flag, bool enabled)
	{
		ServerSetSysFlag(flag, enabled);
	}

	//! Server-side interlock-checked explicit flag set (same guards as ServerToggleSysFlag).
	protected void ServerSetSysFlag(int flag, bool enabled)
	{
		if (enabled && !HasSysFlag(flag))
			ServerToggleSysFlag(flag);
		else if (!enabled && HasSysFlag(flag))
			ServerToggleSysFlag(flag);
	}

	protected void ServerToggleSysFlag(int flag)
	{
		bool turningOn = !HasSysFlag(flag);
		if (turningOn)
		{
			if (flag == SYS_RADAR_OPR && (!m_Bus || !m_Bus.IsMainGenOnline()))
				return;

			if ((flag == SYS_EOTS_OPR || flag == SYS_RWR_OPR || flag == SYS_ECS_OBOGS) && (!m_Bus || !m_Bus.IsAvionicsPowered()))
				return;

			if (flag == SYS_EOTS_LASE && (!m_Bus || !m_Bus.IsAvionicsPowered() || !HasSysFlag(SYS_EOTS_OPR)))
				return;

			if (flag == SYS_BIT_ACTIVE)
				m_fBitProgress = 0.0;
		}
		else if (flag == SYS_EOTS_OPR && HasSysFlag(SYS_EOTS_LASE))
		{
			SetSysFlagServer(SYS_EOTS_LASE, false);
		}

		SetSysFlagServer(flag, turningOn);
	}

	protected void SetSysFlagServer(int flag, bool enabled)
	{
		int next = m_iSysFlags;
		if (enabled)
			next = next | flag;
		else
			next = next & ~flag;

		if (next != m_iSysFlags)
		{
			m_iSysFlags = next;
			Replication.BumpMe();
		}
	}

	//------------------------------------------------------------------------------------------------
	void RequestSetLaserCode(int code)
	{
		if (IsAuthority())
		{
			ServerSetLaserCode(code);
			return;
		}

		Rpc(RpcAsk_SetLaserCode, code);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SetLaserCode(int code)
	{
		ServerSetLaserCode(code);
	}

	protected void ServerSetLaserCode(int code)
	{
		int d2 = Math.ClampInt((code / 100) % 10, 1, 8);
		int d3 = Math.ClampInt((code / 10) % 10, 1, 8);
		int d4 = Math.ClampInt(code % 10, 1, 8);
		int valid = 1000 + d2 * 100 + d3 * 10 + d4;
		m_iAvionicsPacked = (m_iAvionicsPacked & ~0xFFF) | (valid & 0xFFF);
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	void RequestStepLaserDigit(int digitIdx)
	{
		int code = GetLaserCode();
		int d2 = (code / 100) % 10;
		int d3 = (code / 10) % 10;
		int d4 = code % 10;

		if (digitIdx == 2)
			d2 = (d2 % 8) + 1;
		else if (digitIdx == 3)
			d3 = (d3 % 8) + 1;
		else if (digitIdx == 4)
			d4 = (d4 % 8) + 1;

		RequestSetLaserCode(1000 + d2 * 100 + d3 * 10 + d4);
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdjustTacan(int deltaCh, bool toggleBand)
	{
		if (IsAuthority())
		{
			ServerAdjustTacan(deltaCh, toggleBand);
			return;
		}

		Rpc(RpcAsk_AdjustTacan, deltaCh, toggleBand);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdjustTacan(int deltaCh, bool toggleBand)
	{
		ServerAdjustTacan(deltaCh, toggleBand);
	}

	protected void ServerAdjustTacan(int deltaCh, bool toggleBand)
	{
		int ch = GetTacanChannel() + deltaCh;
		while (ch < 1)
			ch += 126;
		while (ch > 126)
			ch -= 126;

		m_iAvionicsPacked = (m_iAvionicsPacked & ~(0x7F << 12)) | ((ch & 0x7F) << 12);
		if (toggleBand)
			m_iSysFlags = m_iSysFlags ^ SYS_TACAN_BAND_Y;

		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	void RequestAdjustBingo(int delta100Kg)
	{
		if (IsAuthority())
		{
			ServerAdjustBingo(delta100Kg);
			return;
		}

		Rpc(RpcAsk_AdjustBingo, delta100Kg);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AdjustBingo(int delta100Kg)
	{
		ServerAdjustBingo(delta100Kg);
	}

	protected void ServerAdjustBingo(int delta100Kg)
	{
		int b = ((m_iAvionicsPacked >> 19) & 0x3F) + delta100Kg;
		b = Math.ClampInt(b, 5, 60);
		m_iAvionicsPacked = (m_iAvionicsPacked & ~(0x3F << 19)) | ((b & 0x3F) << 19);
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	void RequestCycleSteerpoint(int delta)
	{
		if (IsAuthority())
		{
			ServerCycleSteerpoint(delta);
			return;
		}

		Rpc(RpcAsk_CycleSteerpoint, delta);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_CycleSteerpoint(int delta)
	{
		ServerCycleSteerpoint(delta);
	}

	protected void ServerCycleSteerpoint(int delta)
	{
		int w = (GetSteerpointIndex() + delta) % 8;
		if (w < 0)
			w += 8;

		m_iAvionicsPacked = (m_iAvionicsPacked & ~(0x7 << 25)) | ((w & 0x7) << 25);
		Replication.BumpMe();
	}

	//------------------------------------------------------------------------------------------------
	void RequestAckCaution()
	{
		if (IsAuthority())
		{
			SetSysFlagServer(SYS_CAUT_ACK, true);
			return;
		}

		Rpc(RpcAsk_AckCaution);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_AckCaution()
	{
		SetSysFlagServer(SYS_CAUT_ACK, true);
	}

	//------------------------------------------------------------------------------------------------
	// Local cockpit / PCD bindings
	//------------------------------------------------------------------------------------------------
	void SetLocalPcd(COC_F35_PCD pcd) { m_LocalPcd = pcd; }
	COC_F35_PCD GetLocalPcd() { return m_LocalPcd; }

	//! Panel backlight: 0 = OFF, 1 = NVG, 2 = DAY (local cockpit preference, synced to the right panel)
	void StepPanelBacklight(int step)
	{
		m_iPanelBacklightMode = (m_iPanelBacklightMode + step + 3) % 3;
		if (m_RightPanel)
			m_RightPanel.SetBacklightMode(m_iPanelBacklightMode);
	}

	int GetPanelBacklightMode() { return m_iPanelBacklightMode; }

	string GetPanelBacklightName()
	{
		if (m_iPanelBacklightMode == 0)
			return "OFF";
		if (m_iPanelBacklightMode == 2)
			return "DAY";
		return "NVG";
	}
	F35R_RightCockpitPanel GetRightPanel() { return m_RightPanel; }
	F35R_ClickableCockpit GetClickableCockpit() { return m_ClickableCockpit; }

	//------------------------------------------------------------------------------------------------
	// Public Telemetry Getters
	//------------------------------------------------------------------------------------------------
	bool HasSysFlag(int flag) { return (m_iSysFlags & flag) != 0; }
	int GetActiveCautions() { return m_iActiveCautions; }
	bool HasUnackedCaution() { return m_iActiveCautions != 0 && !HasSysFlag(SYS_CAUT_ACK); }

	string GetPrimaryCautionText()
	{
		if (m_iActiveCautions == 0)
			return "OK";
		if (m_iActiveCautions & CAUT_HYD_LOW)
			return "HYD PRESS";
		if (m_iActiveCautions & CAUT_PAO_HOT)
			return "PAO HOT";
		if (m_iActiveCautions & CAUT_OBOGS_OFF)
			return "OBOGS OFF";
		if (m_iActiveCautions & CAUT_BATT_LOW)
			return "BATT LOW";
		if (m_iActiveCautions & CAUT_GEN_OFF)
			return "GEN OFF";
		if (m_iActiveCautions & CAUT_BINGO)
			return "BINGO FUEL";
		if (m_iActiveCautions & CAUT_VL_OVWT)
			return "VL OVERWT";
		if (m_iActiveCautions & CAUT_FUEL_DUMP)
			return "FUEL DUMP";
		return "CAUTION";
	}

	int GetLaserCode()
	{
		int code = m_iAvionicsPacked & 0xFFF;
		if (code < 1111 || code > 1888)
			return 1688;
		return code;
	}

	int GetTacanChannel()
	{
		int ch = (m_iAvionicsPacked >> 12) & 0x7F;
		if (ch < 1 || ch > 126)
			return 44;
		return ch;
	}

	bool IsTacanBandY() { return HasSysFlag(SYS_TACAN_BAND_Y); }

	string GetTacanString()
	{
		if (IsTacanBandY())
			return string.Format("%1Y", GetTacanChannel());
		return string.Format("%1X", GetTacanChannel());
	}

	int GetBingoFuelKg()
	{
		int b = (m_iAvionicsPacked >> 19) & 0x3F;
		if (b < 5 || b > 60)
			return 1200;
		return b * 100;
	}

	int GetSteerpointIndex() { return (m_iAvionicsPacked >> 25) & 0x7; }

	float GetBattSoc() { return m_fBattSoc; }
	float GetBusVolts() { return m_fBusVolts; }
	float GetGenLoadPct() { return m_fGenLoadPct; }
	float GetHydAPsi() { return m_fHydAPsi; }
	float GetHydBPsi() { return m_fHydBPsi; }
	float GetCabinAltFt() { return m_fCabinAltFt; }
	float GetObogsPct() { return m_fObogsPct; }
	float GetPaoCoolantC() { return m_fPaoCoolantC; }
	float GetEgtC() { return m_fEgtC; }
	float GetOilPsi() { return m_fOilPsi; }
	float GetNozzleDeg() { return m_fNozzleDeg; }
	float GetLiftFanShp() { return m_fLiftFanShp; }
	float GetBitProgress() { return m_fBitProgress; }
	bool RequiresHmdsHelmet() { return m_bRequireHmdsHelmet; }

	protected bool IsAuthority() { return !m_Rpl || m_Rpl.IsMaster(); }
}
