//------------------------------------------------------------------------------------------------
[ComponentEditorProps(category: "F35R/Power", description: "F-35B 270V DC / 28V DC electrical bus & cold-and-dark boot controller bound directly to F35_EFM.")]
class F35R_ElectricalBusComponentClass : ScriptComponentClass
{
}

//------------------------------------------------------------------------------------------------
//! Models the F-35B's 28V DC battery bus, IPP emergency generator, and 270V DC main PMG generator.
//! Drives avionics boot splash, HMDS/PCD power gating, and starter-inhibit interlock on F35_EFM.
//------------------------------------------------------------------------------------------------
class F35R_ElectricalBusComponent : ScriptComponent
{
	[Attribute("1", UIWidgets.CheckBox, "Spawn aircraft cold & dark (Battery OFF).", category: "F35R Power")]
	protected bool m_bStartColdAndDark;

	[RplProp()]
	protected bool m_bBatteryOn;

	[RplProp()]
	protected bool m_bIppGenOnline;

	[RplProp()]
	protected bool m_bMainGenOnline;

	protected F35EFM_ControllerComponent m_Efm;
	protected RplComponent m_Rpl;
	protected float m_fBootProgress01;
	protected bool m_bPrevAvionics;
	protected float m_fBatteryAh = 38.0;       // 38 Ah Li-ion main battery
	protected float m_fTotalLoadAmps;
	protected float m_fGenLoadPct;
	protected int m_iBitStage;                 // 0=OFF, 1=PWR, 2=FLCS, 3=AVIONICS, 4=PASS

	override void OnPostInit(IEntity owner)
	{
		super.OnPostInit(owner);
		m_Efm = F35EFM_ControllerComponent.Cast(owner.FindComponent(F35EFM_ControllerComponent));
		m_Rpl = RplComponent.Cast(owner.FindComponent(RplComponent));

		if (!m_bStartColdAndDark)
		{
			m_bBatteryOn = true;
			m_bIppGenOnline = false;
			m_bMainGenOnline = true;
			m_fBootProgress01 = 1.0;
		}
		else
		{
			m_bBatteryOn = false;
			m_bIppGenOnline = false;
			m_bMainGenOnline = false;
			m_fBootProgress01 = 0.0;
		}
		SetEventMask(owner, EntityEvent.FRAME);
	}

	override void EOnFrame(IEntity owner, float timeSlice)
	{
		float dt = Math.Clamp(timeSlice, 0.0, 0.1);
		bool avail = IsAvionicsPowered();

		// Subsystem amp load model (baseline 28V avionics + radar/EOTS/flight controls)
		float amps = 0.0;
		if (m_bBatteryOn)
			amps = 18.0;
		if (m_bMainGenOnline)
			amps += 145.0;
		else if (m_bIppGenOnline)
			amps += 78.0;
		m_fTotalLoadAmps = amps;

		if (m_bMainGenOnline)
		{
			m_fGenLoadPct = Math.Clamp(amps / 280.0 * 100.0, 0.0, 100.0);
			m_fBatteryAh = Math.Min(38.0, m_fBatteryAh + 0.012 * dt);
		}
		else if (m_bIppGenOnline)
		{
			m_fGenLoadPct = Math.Clamp(amps / 140.0 * 100.0, 0.0, 100.0);
			m_fBatteryAh = Math.Min(38.0, m_fBatteryAh + 0.005 * dt);
		}
		else if (m_bBatteryOn)
		{
			m_fGenLoadPct = 0.0;
			m_fBatteryAh = Math.Max(0.0, m_fBatteryAh - (amps / 3600.0) * dt * 2.0);
			if (m_fBatteryAh <= 0.05)
				m_bBatteryOn = false;
		}
		else
		{
			m_fGenLoadPct = 0.0;
		}

		// Multi-stage FLCS / avionics cold-start BIT
		if (avail)
		{
			m_fBootProgress01 = Math.Clamp(m_fBootProgress01 + dt / 2.4, 0.0, 1.0);
			if (m_fBootProgress01 < 0.30)
				m_iBitStage = 1;
			else if (m_fBootProgress01 < 0.65)
				m_iBitStage = 2;
			else if (m_fBootProgress01 < 0.99)
				m_iBitStage = 3;
			else
				m_iBitStage = 4;
		}
		else
		{
			m_fBootProgress01 = 0.0;
			m_iBitStage = 0;
		}
		m_bPrevAvionics = avail;
	}

	void RequestSetBatteryOn(bool on)
	{
		if (!m_Rpl || m_Rpl.IsMaster())
			SetBatteryOnServer(on);
		else
			Rpc(RpcAsk_SetBatteryOn, on);
	}

	[RplRpc(RplChannel.Reliable, RplRcver.Server)]
	protected void RpcAsk_SetBatteryOn(bool on)
	{
		SetBatteryOnServer(on);
	}

	void SetBatteryOnServer(bool on)
	{
		if (m_bBatteryOn == on)
			return;
		m_bBatteryOn = on;
		if (!on)
		{
			m_bIppGenOnline = false;
			m_bMainGenOnline = false;
			m_fBootProgress01 = 0.0;
		}
		if (m_Rpl && m_Rpl.IsMaster())
			Replication.BumpMe();
	}

	void SetIppGenOnlineServer(bool online)
	{
		if (m_bIppGenOnline == online)
			return;
		m_bIppGenOnline = online;
		if (m_Rpl && m_Rpl.IsMaster())
			Replication.BumpMe();
	}

	void SetMainGenOnlineServer(bool online)
	{
		if (m_bMainGenOnline == online)
			return;
		m_bMainGenOnline = online;
		if (m_Rpl && m_Rpl.IsMaster())
			Replication.BumpMe();
	}

	bool IsBatteryOn()
	{
		return m_bBatteryOn;
	}

	bool IsIppGenOnline()
	{
		return m_bIppGenOnline;
	}

	bool IsMainGenOnline()
	{
		return m_bMainGenOnline;
	}

	bool IsAvionicsPowered()
	{
		return m_bBatteryOn || m_bIppGenOnline || m_bMainGenOnline;
	}

	bool IsBootComplete()
	{
		return IsAvionicsPowered() && m_fBootProgress01 >= 0.99;
	}

	float GetBootProgress01()
	{
		return m_fBootProgress01;
	}

	float GetBusVoltage28V()
	{
		if (m_bMainGenOnline)
			return 28.4;
		if (m_bIppGenOnline)
			return 27.8;
		if (m_bBatteryOn)
			return 22.0 + 3.4 * (m_fBatteryAh / 38.0);
		return 0.0;
	}

	float GetBatteryAh()
	{
		return m_fBatteryAh;
	}

	float GetTotalLoadAmps()
	{
		return m_fTotalLoadAmps;
	}

	float GetGenLoadPct()
	{
		return m_fGenLoadPct;
	}

	int GetBitStage()
	{
		return m_iBitStage;
	}

	string GetBitStatusLabel()
	{
		if (m_iBitStage == 1) return "BIT PWR";
		if (m_iBitStage == 2) return "BIT FLCS";
		if (m_iBitStage == 3) return "BIT AVION";
		if (m_iBitStage == 4) return "BIT PASS";
		return "BIT OFF";
	}

	// Dual-half PCD power & emergency SFD fallback
	bool IsLeftPcdPowered()
	{
		return m_bBatteryOn || m_bIppGenOnline || m_bMainGenOnline;
	}

	bool IsRightPcdPowered()
	{
		return m_bIppGenOnline || m_bMainGenOnline;
	}

	bool IsSfdBackupActive()
	{
		return m_bBatteryOn && !m_bIppGenOnline && !m_bMainGenOnline;
	}

	float GetBusVoltage270V()
	{
		if (m_bMainGenOnline)
			return 270.0;
		if (m_bIppGenOnline)
			return 264.0;
		return 0.0;
	}

	string GetBusLabel()
	{
		if (m_bMainGenOnline)
			return "270V MAIN GEN";
		if (m_bIppGenOnline)
			return "270V IPP GEN";
		if (m_bBatteryOn)
			return "28V BATT";
		return "BUS OFF";
	}
}
