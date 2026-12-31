//------------------------------------------------------------------------------------------------
//! Electrical / cold-start bus states for the F-35B DCS Realism Mod.
//! Ordered strictly so comparisons (`>= BATT`, `>= IPP`, `== MAIN_GEN`) remain meaningful.
//------------------------------------------------------------------------------------------------
enum EF35R_PowerState
{
	OFF = 0,
	BATT = 1,
	IPP = 2,
	MAIN_GEN = 3
}

//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Power", description: "Multiplayer-replicated F-35B DCS electrical bus, cold-start gating, Master Arm & WoW interlock.")]
class F35R_ElectricalBusComponentClass : ScriptComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Replicated aircraft electrical bus and realism switches.
//!
//! Bit layout of `m_iBusPacked`:
//!  - Bits 0..1 (`& 3`): `EF35R_PowerState` (`OFF`, `BATT`, `IPP`, `MAIN_GEN`)
//!  - Bit 2 (`4`): Master Arm armed
//!  - Bit 3 (`8`): Weight-on-Wheels (`m_bWeightOnWheels || m_bOnBelly`)
//!  - Bit 4 (`16`): Emergency 28 V bus (airborne MAIN GEN loss; radar/weapons shed, EFI/HMDS/CLAW/FWS kept)
//------------------------------------------------------------------------------------------------
class F35R_ElectricalBusComponent : ScriptComponent
{
	protected static const int BUS_POWER_MASK = 3;
	protected static const int BUS_MASTERARM_BIT = 4;
	protected static const int BUS_WOW_BIT = 8;
	static const int BUS_EMER_PWR_BIT = 16;
	protected static const float EVAL_INTERVAL_S = 0.1; // 10 Hz server-only evaluation

	[Attribute("1", UIWidgets.CheckBox, "Spawn cold & dark with Master Arm SAFE.", category: "F35R Electrical")]
	protected bool m_bColdAndDarkSpawn;

	[Attribute("1", UIWidgets.CheckBox, "Weight-on-Wheels squat switch prevents Master Arm on ground.", category: "F35R Electrical")]
	protected bool m_bWoWPreventsMasterArm;

	[Attribute("1", UIWidgets.CheckBox, "Re-enable realistic friendly fire on all weapons, ordnance, cannon, and blasts.", category: "F35R Realism")]
	protected bool m_bEnableFriendlyFire;

	[RplProp(onRplName: "OnBusPackedChanged")]
	protected int m_iBusPacked;

	protected COC_F35_FlightComponent m_Flight;
	protected RplComponent m_Rpl;
	protected float m_fEvalAccum;

	protected int m_iPrevPower = -1;
	protected bool m_bPrevMasterArm;
	protected bool m_bPrevWoW;
	protected bool m_bMainGenAirborneLatch;

	protected ref ScriptInvokerInt2 m_OnPowerStateChanged;
	protected ref ScriptInvokerBool m_OnMasterArmChanged;
	protected ref ScriptInvokerBool m_OnWoWChanged;

	//------------------------------------------------------------------------------------------------
	//! Invoked with `(int newState, int oldState)` when `EF35R_PowerState` changes.
	ScriptInvokerInt2 GetOnPowerStateChanged()
	{
		if (!m_OnPowerStateChanged)
			m_OnPowerStateChanged = new ScriptInvokerInt2();

		return m_OnPowerStateChanged;
	}

	//------------------------------------------------------------------------------------------------
	//! Invoked with `(bool armed)` when Master Arm changes.
	ScriptInvokerBool GetOnMasterArmChanged()
	{
		if (!m_OnMasterArmChanged)
			m_OnMasterArmChanged = new ScriptInvokerBool();

		return m_OnMasterArmChanged;
	}

	//------------------------------------------------------------------------------------------------
	//! Invoked with `(bool wow)` when Weight-on-Wheels changes.
	ScriptInvokerBool GetOnWoWChanged()
	{
		if (!m_OnWoWChanged)
			m_OnWoWChanged = new ScriptInvokerBool();

		return m_OnWoWChanged;
	}

	//------------------------------------------------------------------------------------------------
	// Public Query API
	//------------------------------------------------------------------------------------------------
	EF35R_PowerState GetPowerState()
	{
		int p = m_iBusPacked & BUS_POWER_MASK;
		if (p == 1)
			return EF35R_PowerState.BATT;
		if (p == 2)
			return EF35R_PowerState.IPP;
		if (p == 3)
			return EF35R_PowerState.MAIN_GEN;
		return EF35R_PowerState.OFF;
	}

	//------------------------------------------------------------------------------------------------
	bool IsAvionicsPowered()
	{
		return GetPowerState() >= EF35R_PowerState.BATT;
	}

	//------------------------------------------------------------------------------------------------
	bool IsEmergencyPowerActive()
	{
		return (m_iBusPacked & BUS_EMER_PWR_BIT) != 0;
	}

	//------------------------------------------------------------------------------------------------
	string GetPowerStateLabel()
	{
		if (IsEmergencyPowerActive())
			return "EMER 28V";

		EF35R_PowerState p = GetPowerState();
		if (p == EF35R_PowerState.MAIN_GEN)
			return "MAIN GEN";
		if (p == EF35R_PowerState.IPP)
			return "IPP";
		if (p == EF35R_PowerState.BATT)
			return "BATT";
		return "OFF";
	}

	//------------------------------------------------------------------------------------------------
	bool IsIppOnline()
	{
		return GetPowerState() >= EF35R_PowerState.IPP;
	}

	//------------------------------------------------------------------------------------------------
	bool IsMainGenOnline()
	{
		return GetPowerState() == EF35R_PowerState.MAIN_GEN;
	}

	//------------------------------------------------------------------------------------------------
	bool IsMasterArmOn()
	{
		return (m_iBusPacked & BUS_MASTERARM_BIT) != 0;
	}

	//------------------------------------------------------------------------------------------------
	bool IsWeightOnWheels()
	{
		return (m_iBusPacked & BUS_WOW_BIT) != 0;
	}

	//------------------------------------------------------------------------------------------------
	bool IsFriendlyFireEnabled()
	{
		return m_bEnableFriendlyFire;
	}

	//------------------------------------------------------------------------------------------------
	bool CanArmMasterArm()
	{
		if (!m_Flight || m_Flight.IsDestroyed())
			return false;

		if (GetPowerState() < EF35R_PowerState.MAIN_GEN)
			return false;

		if (m_bWoWPreventsMasterArm && IsWeightOnWheels())
			return false;

		return true;
	}

	//------------------------------------------------------------------------------------------------
	void RequestSetMasterArm(bool armed)
	{
		if (!m_Flight)
			return;

		if (m_Flight.HasFlag(COC_F35_FlightComponent.F_MASTERARM) != armed)
			m_Flight.RequestToggle(COC_F35_FlightComponent.F_MASTERARM);
	}

	//------------------------------------------------------------------------------------------------
	// Lifecycle
	//------------------------------------------------------------------------------------------------
	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);

		m_Flight = COC_F35_FlightComponent.Cast(owner.FindComponent(COC_F35_FlightComponent));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));

		if (IsAuthority())
		{
			SetEventMask(owner, EntityEvent.FRAME);

			if (m_bColdAndDarkSpawn && GetGame() && GetGame().GetCallqueue())
				GetGame().GetCallqueue().CallLater(ApplyColdAndDarkServer, 0, false);
		}

		OnBusPackedChanged();
	}

	//------------------------------------------------------------------------------------------------
	override void OnDelete(IEntity owner)
	{
		if (GetGame() && GetGame().GetCallqueue())
			GetGame().GetCallqueue().Remove(ApplyColdAndDarkServer);

		super.OnDelete(owner);
	}

	//------------------------------------------------------------------------------------------------
	override void EOnFrame(IEntity owner, float timeSlice)
	{
		if (!IsAuthority())
			return;

		m_fEvalAccum += timeSlice;
		if (m_fEvalAccum < EVAL_INTERVAL_S)
			return;

		m_fEvalAccum = 0;
		EvaluateBusServer();
	}

	//------------------------------------------------------------------------------------------------
	protected void ApplyColdAndDarkServer()
	{
		if (!IsAuthority() || !m_Flight)
			return;

		m_Flight.F35R_ApplyColdStartServer();
		EvaluateBusServer();
	}

	//------------------------------------------------------------------------------------------------
	protected void EvaluateBusServer()
	{
		EF35R_PowerState power = EF35R_PowerState.OFF;
		if (m_Flight && !m_Flight.IsDestroyed())
		{
			if (m_Flight.HasFlag(COC_F35_FlightComponent.F_ENGINE) && m_Flight.IsEngineStable())
				power = EF35R_PowerState.MAIN_GEN;
			else if (m_Flight.HasFlag(COC_F35_FlightComponent.F_BATT) && m_Flight.HasFlag(COC_F35_FlightComponent.F_IPP) && m_Flight.m_fIpp >= 0.9)
				power = EF35R_PowerState.IPP;
			else if (m_Flight.HasFlag(COC_F35_FlightComponent.F_BATT))
				power = EF35R_PowerState.BATT;
		}

		bool wow = m_Flight && (m_Flight.m_bWeightOnWheels || m_Flight.m_bOnBelly);

		// Enforce Master Arm safety interlock on server
		if (m_Flight && m_Flight.HasFlag(COC_F35_FlightComponent.F_MASTERARM))
		{
			if (power < EF35R_PowerState.MAIN_GEN || (m_bWoWPreventsMasterArm && wow) || m_Flight.IsDestroyed())
				m_Flight.F35R_ForceClearMasterArmServer();
		}

		bool armed = m_Flight && m_Flight.HasFlag(COC_F35_FlightComponent.F_MASTERARM);

		// Emergency bus: latched once MAIN GEN was online airborne, engaged when it is then lost with BATT on
		bool battOn = m_Flight && m_Flight.HasFlag(COC_F35_FlightComponent.F_BATT);
		if (wow || !battOn)
			m_bMainGenAirborneLatch = false;
		else if (power == EF35R_PowerState.MAIN_GEN)
			m_bMainGenAirborneLatch = true;

		bool emer = m_bMainGenAirborneLatch && battOn && !wow && power < EF35R_PowerState.MAIN_GEN && !m_Flight.IsDestroyed();

		int packed = (int)power;
		if (armed)
			packed = packed | BUS_MASTERARM_BIT;
		if (wow)
			packed = packed | BUS_WOW_BIT;
		if (emer)
			packed = packed | BUS_EMER_PWR_BIT;

		if (packed != m_iBusPacked)
		{
			m_iBusPacked = packed;
			Replication.BumpMe();
			OnBusPackedChanged();
		}
	}

	//------------------------------------------------------------------------------------------------
	protected void OnBusPackedChanged()
	{
		int newPower = m_iBusPacked & BUS_POWER_MASK;
		bool newArmed = (m_iBusPacked & BUS_MASTERARM_BIT) != 0;
		bool newWoW = (m_iBusPacked & BUS_WOW_BIT) != 0;

		if (m_iPrevPower == -1)
		{
			m_iPrevPower = newPower;
			m_bPrevMasterArm = newArmed;
			m_bPrevWoW = newWoW;
			return;
		}

		if (newPower != m_iPrevPower)
		{
			int oldPower = m_iPrevPower;
			m_iPrevPower = newPower;
			if (m_OnPowerStateChanged)
				m_OnPowerStateChanged.Invoke(newPower, oldPower);
		}

		if (newArmed != m_bPrevMasterArm)
		{
			m_bPrevMasterArm = newArmed;
			if (m_OnMasterArmChanged)
				m_OnMasterArmChanged.Invoke(newArmed);
		}

		if (newWoW != m_bPrevWoW)
		{
			m_bPrevWoW = newWoW;
			if (m_OnWoWChanged)
				m_OnWoWChanged.Invoke(newWoW);
		}
	}

	//------------------------------------------------------------------------------------------------
	protected bool IsAuthority()
	{
		return !m_Rpl || m_Rpl.IsMaster();
	}
}
