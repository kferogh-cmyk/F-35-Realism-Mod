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
		if (avail)
			m_fBootProgress01 = Math.Clamp(m_fBootProgress01 + dt / 1.4, 0.0, 1.0);
		else
			m_fBootProgress01 = 0.0;
		m_bPrevAvionics = avail;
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
			return 24.6;
		return 0.0;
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
